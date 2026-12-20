// Essais du logiciel autonome : lecture voix + prod, alignement, export WAV 24 bits, analyse IA (voix/prod, BPM, tonalité, niveaux)
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>
#include "../Source/PluginProcessor.h"
#include "../Source/AiMixAnalysis.h"

namespace
{
    int fails = 0;
    void check (bool ok, const juce::String& what) { std::printf ("%s %s\n", ok ? "[OK]  " : "[FAIL]", what.toRawUTF8()); if (! ok) ++fails; }

    // prod synthétique : kick à chaque temps, basse et accords de La mineur (Am - F - C - G), charleston en croches
    juce::AudioBuffer<float> makeProd (double sr, double sec, double bpm)
    {
        const int n = (int) (sr * sec);
        juce::AudioBuffer<float> b (2, n); b.clear();
        juce::Random r (11);
        const double beat = 60.0 / bpm;
        const double chords[4][3] = { { 220.0, 261.63, 329.63 }, { 174.61, 220.0, 261.63 }, { 261.63, 329.63, 392.0 }, { 196.0, 246.94, 293.66 } };
        const double bass[4] = { 55.0, 43.65, 65.41, 49.0 };
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            const double inBeat = std::fmod (t, beat);
            const int bar = (int) (t / (4 * beat)) % 4;
            float s = 0.0f;
            s += (float) (0.8 * std::exp (-inBeat * 25.0) * std::sin (2 * juce::MathConstants<double>::pi * (50.0 + 80.0 * std::exp (-inBeat * 40.0)) * inBeat));
            s += (float) (0.25 * std::sin (2 * juce::MathConstants<double>::pi * bass[bar] * t));
            for (double f : chords[bar]) s += (float) (0.06 * std::sin (2 * juce::MathConstants<double>::pi * f * t) + 0.03 * std::sin (2 * juce::MathConstants<double>::pi * 2 * f * t));
            const double inEighth = std::fmod (t, beat * 0.5);
            s += (float) ((r.nextFloat() * 2 - 1) * 0.08 * std::exp (-inEighth * 60.0));
            b.setSample (0, i, s * 0.7f); b.setSample (1, i, s * 0.7f);
        }
        return b;
    }

    // voix synthétique : phrases chantées (formants) sur les notes de La mineur, avec des silences
    juce::AudioBuffer<float> makeVoice (double sr, double sec)
    {
        const int n = (int) (sr * sec);
        juce::AudioBuffer<float> b (2, n);
        juce::dsp::IIR::Filter<float> f1, f2, f3;
        f1.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 700, 4);
        f2.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 1200, 5);
        f3.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 2600, 6);
        const double notes[5] = { 220.0, 246.94, 261.63, 293.66, 329.63 };
        double ph = 0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            const bool on = std::fmod (t, 2.0) < 1.4;
            const double f0 = notes[(int) (t / 0.35) % 5] * 0.5;
            ph += f0 / sr; float s = 0;
            if (ph >= 1.0) { ph -= 1.0; s = on ? 1.0f : 0.0f; }
            const float v = 0.6f * (f1.processSample (s) + 0.6f * f2.processSample (s) + 0.3f * f3.processSample (s));
            b.setSample (0, i, v); b.setSample (1, i, v);
        }
        // niveau réaliste : environ -18 dBFS RMS pendant les phrases
        double e = 0; const int a0 = (int) (0.2 * sr), a1 = (int) (1.2 * sr);
        for (int i = a0; i < a1; ++i) e += (double) b.getSample (0, i) * b.getSample (0, i);
        b.applyGain ((float) (std::pow (10.0, -18.0 / 20.0) / std::sqrt (e / (a1 - a0) + 1e-20)));
        return b;
    }

    int peakIndex (const juce::AudioBuffer<float>& b, int from, int to)
    {
        int at = from; float m = 0;
        for (int i = from; i < std::min (to, b.getNumSamples()); ++i) { const float v = std::abs (b.getSample (0, i)); if (v > m) { m = v; at = i; } }
        return at;
    }

    void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
    {
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
        os.release();
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
}

int engineTests()
{
    std::printf ("\n=== Logiciel autonome : lecture, export, analyse IA\n");
    const double sr = 48000.0; const int block = 512;

    // 1) lecture : la voix importée passe dans T2F, la prod arrive alignée dessus (clics à la même seconde)
    {
        std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
        auto* p = dynamic_cast<T2FMasterMixProcessor*> (base.get());
        p->engine.setEnabled (true);
        p->setRateAndBufferSizeDetails (sr, block);
        p->prepareToPlay (sr, block);
        auto run = [&] (bool voiceClick)
        {
            juce::AudioBuffer<float> v (2, (int) (sr * 3)), q (2, (int) (sr * 3)); v.clear(); q.clear();
            auto& b = voiceClick ? v : q;
            for (int i = 0; i < 48; ++i) { const float x = 0.5f * std::sin (i * 0.4f); b.setSample (0, (int) sr + i, x); b.setSample (1, (int) sr + i, x); }
            p->engine.setMediaForTest (v, q, sr);
            p->engine.prodGainDb = 0.0f; p->engine.carve = 0.0f;
            p->engine.stop(); p->engine.play();
            juce::AudioBuffer<float> out (2, (int) (sr * 3));
            juce::MidiBuffer midi;
            for (int at = 0; at < out.getNumSamples(); at += block)
            {
                juce::AudioBuffer<float> io (2, block); io.clear();
                p->processBlock (io, midi);
                for (int c = 0; c < 2; ++c) out.copyFrom (c, at, io, c, 0, std::min (block, out.getNumSamples() - at));
            }
            return peakIndex (out, (int) (sr * 0.5), out.getNumSamples());
        };
        const int pv = run (true), pp = run (false);
        check (std::abs (pv - pp) < (int) (sr * 0.003),
               juce::String::formatted ("Lecture : voix traitée et prod alignées (écart %.1f ms)", (pv - pp) * 1000.0 / sr));
        p->engine.stop();
    }

    // 2) analyse IA : prod et voix données à l'envers → remises dans l'ordre ; BPM ; tonalité ; niveaux
    const auto prod = makeProd (sr, 30.0, 92.0);
    const auto voice = makeVoice (sr, 30.0);
    {
        std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
        auto* p = dynamic_cast<T2FMasterMixProcessor*> (base.get());
        p->engine.setEnabled (true);
        p->setRateAndBufferSizeDetails (sr, block);
        p->prepareToPlay (sr, block);
        p->engine.setMediaForTest (prod, voice, sr);   // volontairement inversés
        juce::MemoryBlock st; p->getStateInformation (st);
        const auto r = p->engine.autoMixNow (st);
        const bool keyOk = (r.keyRoot == 9 && r.minor) || (r.keyRoot == 0 && ! r.minor);   // La mineur ou sa relative Do majeur
        check (r.ok && r.swapped, juce::String::formatted ("IA : voix et prod reconnues (inversion corrigée : %s)", r.swapped ? "oui" : "non"));
        check (std::abs (r.bpm - 92.0) < 1.0 || std::abs (r.bpm - 184.0) < 2.0 || std::abs (r.bpm - 46.0) < 1.0,
               juce::String::formatted ("IA : BPM trouvé %.1f (réel 92)", r.bpm));
        check (keyOk, juce::String::formatted ("IA : tonalité %d %s (confiance %.2f) ; réel : La mineur / Do majeur", r.keyRoot, r.minor ? "mineur" : "majeur", r.keyConfidence));
        check (r.prodGainDb > -12.0f && r.prodGainDb <= 3.0f && r.voiceOutLufs > -30.0f && r.riderTargetDb > -30.0f,
               juce::String::formatted ("IA : prod %.1f LUFS, voix traitée %.1f LUFS → prod %+.1f dB, cible Rider %.1f dB", r.prodLufs, r.voiceOutLufs, r.prodGainDb, r.riderTargetDb));
        check (p->engine.hasVoice() && p->engine.voiceName() == "prod", "IA : après correction, la voix est bien le fichier chanté");

        // 3) export WAV 24 bits : mix complet, durée = morceau + 4 s, crête ≤ -1 dBTP, la voix commence à l'heure
        p->engine.prodGainDb = r.prodGainDb; p->engine.carve = 1.0f; p->engine.bpmA = r.bpm; p->engine.beatOffset = r.beatOffset;
        const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("t2f_export_test.wav");
        juce::String err;
        const bool ok = p->engine.exportNow (tmp, true, st, err);
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (tmp));
        bool good = ok && rd != nullptr;
        double dur = 0; int bits = 0; float pk = 0;
        if (good)
        {
            dur = rd->lengthInSamples / rd->sampleRate; bits = (int) rd->bitsPerSample;
            juce::AudioBuffer<float> f (2, (int) rd->lengthInSamples);
            rd->read (&f, 0, (int) rd->lengthInSamples, 0, true, true);
            pk = f.getMagnitude (0, f.getNumSamples());
        }
        check (good && bits == 24 && std::abs (dur - 34.0) < 0.1 && pk <= t2f::dsp::dbToGain (-0.9f),
               (ok ? juce::String ("Export : ok, ") : "Export : " + err + ", ") + juce::String::formatted ("%d bits, %.2f s (attendu 34,00), crete %.2f dBFS", bits, dur, t2f::dsp::gainToDb (pk)));
        rd.reset(); tmp.deleteFile();

        // 4) export de la voix seule : la première phrase commence à 0 s comme dans le fichier d'origine
        const auto tmp2 = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("t2f_export_voix.wav");
        p->engine.exportNow (tmp2, false, st, err);
        std::unique_ptr<juce::AudioFormatReader> rd2 (fm.createReaderFor (tmp2));
        if (rd2 != nullptr)
        {
            juce::AudioBuffer<float> f (2, (int) rd2->lengthInSamples);
            rd2->read (&f, 0, (int) rd2->lengthInSamples, 0, true, true);
            // calage : l'enveloppe de la voix exportée doit tomber pile sur celle du fichier d'origine
            auto envOf = [&] (const juce::AudioBuffer<float>& x)
            {
                const int h = (int) (sr * 0.005); std::vector<float> e2;
                for (int i = 0; i + h < std::min (x.getNumSamples(), (int) (sr * 20)); i += h)
                { double s2 = 0; for (int k = 0; k < h; ++k) s2 += (double) x.getSample (0, i + k) * x.getSample (0, i + k); e2.push_back ((float) std::sqrt (s2 / h)); }
                return e2;
            };
            const auto ea = envOf (voice), eb = envOf (f);
            int bestLag = 0; double best = -1;
            for (int lag = -40; lag <= 40; ++lag)
            {
                double s2 = 0;
                for (size_t i = 40; i + 40 < std::min (ea.size(), eb.size()); ++i) s2 += (double) ea[i] * eb[(size_t) ((long) i + lag)];
                if (s2 > best) { best = s2; bestLag = lag; }
            }
            check (std::abs (bestLag) <= 2, juce::String::formatted ("Export voix seule : calée sur le fichier d'origine (décalage %d ms)", bestLag * 5));
        }
        else check (false, "Export voix seule : fichier illisible");
        rd2.reset(); tmp2.deleteFile();
    }

    // 5) import de vrais fichiers (WAV) déposés ensemble : l'IA range voix et prod
    {
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory);
        const auto a = dir.getChildFile ("t2f_a.wav"), b = dir.getChildFile ("t2f_b.wav");
        writeWav (a, prod, sr); writeWav (b, voice, sr);
        std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
        auto* p = dynamic_cast<T2FMasterMixProcessor*> (base.get());
        p->engine.setEnabled (true);
        p->prepareToPlay (44100.0, block);   // carte son à 44,1 kHz : les fichiers à 48 kHz sont convertis
        const auto msg = p->engine.loadNow ({ a.getFullPathName(), b.getFullPathName() }, t2f::StandaloneEngine::Slot::autoDetect);
        check (p->engine.voiceName() == "t2f_b.wav" && p->engine.prodName() == "t2f_a.wav" && std::abs (p->engine.lengthSec() - 30.0) < 0.05,
               "Import de 2 fichiers : " + msg + juce::String::formatted (" (%.2f s à 44,1 kHz)", p->engine.lengthSec()));
        a.deleteFile(); b.deleteFile();
    }
    return fails;
}

// --automix fichier1 fichier2 : analyse IA de vrais fichiers (sans ordre imposé)
int automixMain (const char* a, const char* b)
{
    std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
    auto* p = dynamic_cast<T2FMasterMixProcessor*> (base.get());
    p->engine.setEnabled (true);
    p->prepareToPlay (48000.0, 512);
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const auto msg = p->engine.loadNow ({ juce::String::fromUTF8 (a), juce::String::fromUTF8 (b) }, t2f::StandaloneEngine::Slot::autoDetect);
    std::printf ("Import : %s (%.1f s)\n", msg.toRawUTF8(), (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0);
    juce::MemoryBlock st; p->getStateInformation (st);
    const auto t1 = juce::Time::getMillisecondCounterHiRes();
    const auto r = p->engine.autoMixNow (st);
    static const char* notes[12] = { "Do", "Do#", "Re", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" };
    std::printf ("IA (%.1f s) : ok=%d inversion=%d BPM=%.1f 1er temps=%.3f s tonalite=%s %s (confiance %.2f)\n",
                 (juce::Time::getMillisecondCounterHiRes() - t1) / 1000.0, r.ok, r.swapped, r.bpm, r.beatOffset,
                 r.keyRoot >= 0 ? notes[r.keyRoot] : "?", r.minor ? "mineur" : "majeur", r.keyConfidence);
    std::printf ("Niveaux : prod %.1f LUFS, voix traitee %.1f LUFS -> prod %+.1f dB ; cible Rider %.1f dB\n", r.prodLufs, r.voiceOutLufs, r.prodGainDb, r.riderTargetDb);
    return 0;
}
