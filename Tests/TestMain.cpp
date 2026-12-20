// Banc d'essai hors-ligne : stabilité, latence, niveaux, CPU, changements de mode
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <cstdio>
#include <cstdlib>
#include "../Source/License.h"


namespace
{
    int failures = 0;
    void check (bool ok, const juce::String& what) { std::printf ("%s %s\n", ok ? "[OK]  " : "[FAIL]", what.toRawUTF8()); if (! ok) ++failures; }

    // voix synthétique : impulsions glottiques + formants + souffle + bruit de pièce
    juce::AudioBuffer<float> makeVoice (double sr, double seconds, float noiseLevel)
    {
        const int n = (int) (sr * seconds);
        juce::AudioBuffer<float> b (2, n);
        juce::Random r (42);
        juce::dsp::IIR::Filter<float> f1, f2, f3;
        f1.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 700, 4);
        f2.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 1200, 5);
        f3.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 2600, 6);
        double ph = 0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            const double f0 = 140.0 + 25.0 * std::sin (2 * juce::MathConstants<double>::pi * 0.7 * t);
            const bool on = std::fmod (t, 1.2) < 0.85;                 // syllabes et silences
            ph += f0 / sr; float pulse = 0;
            if (ph >= 1.0) { ph -= 1.0; pulse = 1.0f; }
            float s = on ? pulse : 0.0f;
            float v = f1.processSample (s) * 1.0f + f2.processSample (s) * 0.6f + f3.processSample (s) * 0.3f;
            if (on && std::fmod (t, 1.2) > 0.7) v += (r.nextFloat() * 2 - 1) * 0.08f;   // « s » final
            v = v * 0.5f + (r.nextFloat() * 2 - 1) * noiseLevel;
            b.setSample (0, i, v);
            b.setSample (1, i, v * 0.98f + (r.nextFloat() * 2 - 1) * noiseLevel * 0.3f);
        }
        return b;
    }

    struct Result { bool finite = true; float peak = 0; double seconds = 0; float maxJump = 0; };

    Result run (juce::AudioProcessor& p, juce::AudioBuffer<float>& audio, int block, std::function<void (int)> atBlock = {})
    {
        Result res;
        juce::MidiBuffer midi;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        int k = 0;
        for (int off = 0; off < audio.getNumSamples(); off += block, ++k)
        {
            if (atBlock) atBlock (k);
            const int len = std::min (block, audio.getNumSamples() - off);
            juce::AudioBuffer<float> sub (audio.getArrayOfWritePointers(), 2, off, len);
            p.processBlock (sub, midi);
        }
        res.seconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < audio.getNumSamples(); ++i)
            {
                const float v = audio.getSample (c, i);
                if (! std::isfinite (v)) res.finite = false;
                res.peak = std::max (res.peak, std::abs (v));
                if (i > 0) res.maxJump = std::max (res.maxJump, std::abs (v - audio.getSample (c, i - 1)));
            }
        return res;
    }

    void setParam (juce::AudioProcessor& p, const juce::String& id, float v)
    {
        for (auto* prm : p.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                if (r->getParameterID() == id) r->setValueNotifyingHost (r->convertTo0to1 (v));
    }
}

int snapshotMain (const char* path, float scale);
int promoMain (const char* voicePath, const char* outDir);
int renderMain (int argc, char** argv);
int sweepMain (const char* path);
int v2cTests();
int engineTests();
int automixMain (const char*, const char*);

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc > 3 && juce::String (argv[1]) == "--render") return renderMain (argc, argv);
    if (argc > 2 && juce::String (argv[1]) == "--sweep") return sweepMain (argv[2]);
    if (argc > 3 && juce::String (argv[1]) == "--promo") return promoMain (argv[2], argv[3]);
    if (argc > 3 && juce::String (argv[1]) == "--automix") return automixMain (argv[2], argv[3]);
    if (argc > 1 && juce::String (argv[1]) == "--engine") { const int f = engineTests(); std::printf ("\n%s : %d échec(s)\n", f == 0 ? "TOUT EST BON" : "PROBLÈMES", f); return f == 0 ? 0 : 1; }
    if (argc > 1 && juce::String (argv[1]) == "--v2c") { const int f = v2cTests(); std::printf ("\n%s : %d échec(s)\n", f == 0 ? "TOUT EST BON" : "PROBLÈMES", f); return f == 0 ? 0 : 1; }
    if (argc > 2 && juce::String (argv[1]) == "--snapshot") return snapshotMain (argv[2], argc > 3 ? (float) std::atof (argv[3]) : 1.0f);

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        p->setPlayConfigDetails (2, 2, sr, 512);
        p->prepareToPlay (sr, 512);
        const int lat = p->getLatencySamples();
        std::printf ("\n=== %.0f Hz : latence %d échantillons (%.1f ms)\n", sr, lat, lat * 1000.0 / sr);

        // 1) Tous les préréglages, voix bruitée, 6 s
        for (int pr = 0; pr < p->getNumPrograms(); ++pr)
        {
            p->setCurrentProgram (pr);
            auto audio = makeVoice (sr, 6.0, 0.01f);
            auto r = run (*p, audio, 512);
            check (r.finite && r.peak <= 1.0f, juce::String::formatted ("%-42s crête %.3f  CPU x%.0f temps réel",
                   p->getProgramName (pr).toRawUTF8(), r.peak, 6.0 / r.seconds));
        }

        // 2) Blocs de tailles variables + changements de mode en cours de lecture
        {
            p->setCurrentProgram (0);
            auto audio = makeVoice (sr, 8.0, 0.02f);
            juce::Random rnd (7);
            int k = 0;
            juce::MidiBuffer midi;
            bool finite = true; float peak = 0;
            for (int off = 0; off < audio.getNumSamples(); ++k)
            {
                const int len = std::min (1 + rnd.nextInt (512), audio.getNumSamples() - off);
                if (k == 200) setParam (*p, "liveMonitor", 1.0f);
                if (k == 400) setParam (*p, "liveMonitor", 0.0f);
                if (k == 500) setParam (*p, "oversampling", 3.0f);
                if (k == 650) setParam (*p, "oversampling", 0.0f);
                if (k == 700) setParam (*p, "bypass", 1.0f);
                if (k == 760) setParam (*p, "bypass", 0.0f);
                if (k == 800) setParam (*p, "tuneScale", 1.0f);
                if (k == 820) setParam (*p, "dblVoices", 4.0f);
                juce::AudioBuffer<float> sub (audio.getArrayOfWritePointers(), 2, off, len);
                p->processBlock (sub, midi);
                off += len;
            }
            for (int c = 0; c < 2; ++c) for (int i = 0; i < audio.getNumSamples(); ++i)
            { const float v = audio.getSample (c, i); finite &= std::isfinite (v); peak = std::max (peak, std::abs (v)); }
            check (finite && peak <= 1.0f, juce::String::formatted ("Blocs variables + bascules Live/OS/Bypass/Tune  crête %.3f", peak));
            setParam (*p, "oversampling", 2.0f);
        }

        // 2b) AI FX : tous les effets, toutes les fréquences, blocs variables, bascule on/off/live
        {
            std::unique_ptr<juce::AudioProcessor> q (createPluginFilter());
            q->setPlayConfigDetails (2, 2, sr, 512);
            for (auto id : { "aiFxOn", "backverbOn", "reverseOn", "echoOn", "stutterOn" }) setParam (*q, id, 1.0f);
            setParam (*q, "aiFxRate", 1.0f); setParam (*q, "stutterTarget", 2.0f); setParam (*q, "aiFxAmount", 100.0f);
            setParam (*q, "echoFeedback", 95.0f); setParam (*q, "stutterFx", 1.0f); setParam (*q, "backverbMode", 2.0f);
            q->prepareToPlay (sr, 512);
            const int lat = q->getLatencySamples();
            auto audio = makeVoice (sr, 12.0, 0.01f);
            juce::Random rnd (3);
            juce::MidiBuffer midi;
            int k = 0;
            for (int off = 0; off < audio.getNumSamples(); ++k)
            {
                const int len = std::min (1 + rnd.nextInt (512), audio.getNumSamples() - off);
                if (k == 300) { setParam (*q, "reverseMode", 1.0f); setParam (*q, "echoStyle", 3.0f); setParam (*q, "stutterFx", 6.0f); }
                if (k == 500) setParam (*q, "liveMonitor", 1.0f);
                if (k == 560) setParam (*q, "liveMonitor", 0.0f);
                juce::AudioBuffer<float> sub (audio.getArrayOfWritePointers(), 2, off, len);
                q->processBlock (sub, midi);
                off += len;
            }
            bool finite = true; float peak = 0; double energy = 0;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < audio.getNumSamples(); ++i)
            { const float v = audio.getSample (c, i); finite &= std::isfinite (v); peak = std::max (peak, std::abs (v)); energy += v * v; }
            check (finite && peak <= 1.0f && energy > 1.0 && lat > (int) (sr * 1.9),
                   juce::String::formatted ("AI FX (tous les effets, feedback 95 %%)  crête %.3f  latence %.2f s", peak, lat / sr));
        }

        // 3) Alignement du bypass : une impulsion doit sortir au même endroit avec et sans traitement
        {
            std::unique_ptr<juce::AudioProcessor> q (createPluginFilter());
            q->setPlayConfigDetails (2, 2, sr, 256);
            q->prepareToPlay (sr, 256);
            setParam (*q, "bypass", 1.0f);
            const int L = q->getLatencySamples();
            const int n = L + 8192;
            juce::AudioBuffer<float> a (2, n); a.clear();
            for (int i = 0; i < (int) sr; ) { i += 1; }
            // laisser le fondu du bypass se terminer
            juce::AudioBuffer<float> warm (2, (int) sr); warm.clear(); run (*q, warm, 256);
            a.setSample (0, 1000, 0.5f); a.setSample (1, 1000, 0.5f);
            run (*q, a, 256);
            int idx = 0; float best = 0;
            for (int i = 0; i < n; ++i) if (std::abs (a.getSample (0, i)) > best) { best = std::abs (a.getSample (0, i)); idx = i; }
            check (idx - 1000 == L, juce::String::formatted ("Bypass aligné sur la latence annoncée (%d / %d)", idx - 1000, L));
        }

        // 3b) v2.0 : Live Monitor = zéro latence ; tous les modules en bypass = entrée exacte, alignée
        {
            std::unique_ptr<juce::AudioProcessor> q (createPluginFilter());
            q->setPlayConfigDetails (2, 2, sr, 256);
            setParam (*q, "liveMonitor", 1.0f);
            q->prepareToPlay (sr, 256);
            check (q->getLatencySamples() == 0, juce::String::formatted ("Live Monitor : latence %d échantillon(s)", q->getLatencySamples()));
            juce::AudioBuffer<float> v (2, (int) sr * 2);
            for (int i = 0; i < v.getNumSamples(); ++i) { const float x = 0.5f * std::sin (0.05f * i) * (i % 9000 < 6000 ? 1.0f : 0.0f); v.setSample (0, i, x); v.setSample (1, i, x); }
            auto r = run (*q, v, 64);
            check (r.finite && r.peak <= 1.0f, juce::String::formatted ("Live Monitor : blocs de 64, crête %.3f", r.peak));

            std::unique_ptr<juce::AudioProcessor> b (createPluginFilter());
            b->setPlayConfigDetails (2, 2, sr, 256);
            for (auto id : { "bypassClean", "bypassPitch", "bypassCharacter", "bypassSpace", "bypassFinal" }) setParam (*b, id, 1.0f);
            b->prepareToPlay (sr, 256);
            const int L = b->getLatencySamples();
            juce::AudioBuffer<float> warm (2, (int) sr); warm.clear(); run (*b, warm, 256);
            juce::AudioBuffer<float> a (2, L + 8192); a.clear();
            a.setSample (0, 1000, 0.5f); a.setSample (1, 1000, 0.5f);
            run (*b, a, 256);
            int idx = 0; float best = 0;
            for (int i = 0; i < a.getNumSamples(); ++i) if (std::abs (a.getSample (0, i)) > best) { best = std::abs (a.getSample (0, i)); idx = i; }
            check (idx - 1000 == L && std::abs (best - 0.5f) < 0.01f,
                   juce::String::formatted ("Bypass de tous les modules : impulsion intacte (%.3f) et alignée (%d / %d)", best, idx - 1000, L));
        }

        // 4) Silence en entrée -> silence en sortie (pas de bruit propre)
        {
            p->setCurrentProgram (0);
            juce::AudioBuffer<float> z (2, (int) (sr * 3)); z.clear();
            auto r = run (*p, z, 512);
            float tail = 0; for (int i = (int) (sr * 2); i < z.getNumSamples(); ++i) tail = std::max (tail, std::abs (z.getSample (0, i)));
            check (r.finite && tail < 1.0e-3f, juce::String::formatted ("Silence -> sortie %.1f dBFS", 20 * std::log10 (tail + 1e-12f)));
        }

        // 4b) Efficacité du nettoyage : bruit dans les silences avant / après
        for (int pr : { 2, 8 })
        {
            p->setCurrentProgram (pr);
            setParam (*p, "autoGain", 0.0f);
            for (auto id : { "reverbMix", "spaceDelay", "compAmount", "dblVoices", "limDrive", "air", "satDrive" }) setParam (*p, id, 0.0f);
            auto in = makeVoice (sr, 8.0, 0.0025f);
            auto out = in;
            run (*p, out, 512);
            const int L = p->getLatencySamples();
            double ni = 0, no = 0, vi = 0, vo = 0; int cn = 0, cv = 0;
            for (int i = (int) (sr * 2.4); i < in.getNumSamples() - L; ++i)
            {
                const double t = std::fmod (i / sr, 1.2);
                const float a = in.getSample (0, i), b = out.getSample (0, i + L);
                if (t > 0.95 && t < 1.15) { ni += a * a; no += b * b; ++cn; }
                else if (t > 0.1 && t < 0.6) { vi += a * a; vo += b * b; ++cv; }
            }
            const double snrIn = 10 * std::log10 ((vi / cv) / (ni / cn)), snrOut = 10 * std::log10 ((vo / cv) / (no / cn));
            check (snrOut > snrIn + 6, juce::String::formatted ("%s : rapport voix/bruit %.1f dB -> %.1f dB",
                   p->getProgramName (pr).toRawUTF8(), snrIn, snrOut));
            setParam (*p, "autoGain", 1.0f);
        }

        // 5) Sauvegarde / rappel de l'état
        {
            setParam (*p, "clarity", 77.0f);
            juce::MemoryBlock mb; p->getStateInformation (mb);
            std::unique_ptr<juce::AudioProcessor> q (createPluginFilter());
            q->setStateInformation (mb.getData(), (int) mb.getSize());
            float v = -1;
            for (auto* prm : q->getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                if (r->getParameterID() == "clarity") v = r->convertFrom0to1 (r->getValue());
            check (std::abs (v - 77.0f) < 0.2f, juce::String::formatted ("Rappel de l'état (clarity = %.1f)", v));
        }
    }

    // 6) Licence : essai actif, mauvaise clé refusée, accès VIP accepté (version payante seulement)
    if (t2f::License::freeEdition)
        check (t2f::License::get().canProcess(), "Version gratuite : tout est débloqué");
    else
    {
        auto& lic = t2f::License::get();
        lic.refresh();
        check (lic.state() != t2f::License::State::expired, "Licence : essai disponible au premier lancement");
        bool okBad = true; lic.activate ("FAUSSE-CLE-1234", [&] (bool ok, juce::String) { okBad = ok; });
        check (! okBad, "Licence : une fausse clé est refusée");
        if (auto* vip = std::getenv ("T2F_VIP_TEST"))   // la clé VIP n'est jamais écrite dans le dépôt
        {
            bool okVip = false; lic.activate (juce::String (vip).toLowerCase(), [&] (bool ok, juce::String) { okVip = ok; });
            check (okVip && lic.state() == t2f::License::State::licensed, "Licence : l'accès VIP active le plugin");
        }
        lic.deactivateHere();
        check (lic.state() != t2f::License::State::licensed, "Licence : désactivation");
    }

    failures += v2cTests();
    failures += engineTests();
    std::printf ("\n%s : %d échec(s)\n", failures == 0 ? "TOUT EST BON" : "PROBLÈMES", failures);
    return failures == 0 ? 0 : 1;
}
