// Essais v2.0c : sidechain UNMASK, MIX par module, ordre de chaîne, AD-LIB, presets d'usine
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <cstdio>
#include <set>
#include "../Source/PluginProcessor.h"
#include "../Source/dsp/Dynamics.h"

namespace
{
    int fails = 0;
    void check (bool ok, const juce::String& what) { std::printf ("%s %s\n", ok ? "[OK]  " : "[FAIL]", what.toRawUTF8()); if (! ok) ++fails; }

    void setP (juce::AudioProcessor& p, const juce::String& id, float v)
    {
        for (auto* prm : p.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                if (r->getParameterID() == id) r->setValueNotifyingHost (r->convertTo0to1 (v));
    }

    // voix : impulsions glottiques filtrées (formants), syllabes de 0,85 s toutes les 1,2 s
    juce::AudioBuffer<float> voice (double sr, double sec, double period = 1.2, double onLen = 0.85)
    {
        const int n = (int) (sr * sec);
        juce::AudioBuffer<float> b (2, n);
        juce::dsp::IIR::Filter<float> f1, f2, f3;
        f1.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 700, 4);
        f2.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 1200, 5);
        f3.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 2600, 6);
        double ph = 0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            const bool on = std::fmod (t, period) < onLen;
            ph += 150.0 / sr; float s = 0;
            if (ph >= 1.0) { ph -= 1.0; s = on ? 1.0f : 0.0f; }
            const float v = 0.5f * (f1.processSample (s) + 0.6f * f2.processSample (s) + 0.3f * f3.processSample (s));
            b.setSample (0, i, v); b.setSample (1, i, v);
        }
        return b;
    }

    // instru dense dans 1–4 kHz (bruit filtré)
    juce::AudioBuffer<float> beat (double sr, double sec, float level)
    {
        const int n = (int) (sr * sec);
        juce::AudioBuffer<float> b (2, n);
        juce::Random r (7);
        juce::dsp::IIR::Filter<float> hp, lp;
        hp.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (sr, 1000);
        lp.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowPass (sr, 4000);
        for (int i = 0; i < n; ++i)
        {
            const float v = lp.processSample (hp.processSample (r.nextFloat() * 2 - 1)) * level;
            b.setSample (0, i, v); b.setSample (1, i, v);
        }
        return b;
    }

    struct Head : juce::AudioPlayHead
    {
        double bpm = 120, ppq = 0; bool play = false;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo i; i.setBpm (bpm);
            if (play) { i.setIsPlaying (true); i.setPpqPosition (ppq); }
            return i;
        }
    };

    // traite la voix (+ instru sur le sidechain si sc != nullptr) ; renvoie la sortie stéréo
    juce::AudioBuffer<float> process (juce::AudioProcessor& p, const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>* sc,
                                      int block, Head* head = nullptr, std::function<void (int)> atBlock = {})
    {
        const int n = in.getNumSamples();
        const int ch = sc != nullptr ? 4 : 2;
        juce::AudioBuffer<float> io (ch, n);
        for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, in, c, 0, n);
        if (sc != nullptr) for (int c = 0; c < 2; ++c) io.copyFrom (2 + c, 0, *sc, c, 0, n);
        juce::MidiBuffer midi;
        int k = 0;
        for (int off = 0; off < n; off += block, ++k)
        {
            if (atBlock) atBlock (k);
            if (head != nullptr) head->ppq = off / p.getSampleRate() * head->bpm / 60.0;
            const int len = std::min (block, n - off);
            juce::AudioBuffer<float> sub (io.getArrayOfWritePointers(), ch, off, len);
            p.processBlock (sub, midi);
        }
        juce::AudioBuffer<float> out (2, n);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, io, c, 0, n);
        return out;
    }

    std::unique_ptr<juce::AudioProcessor> make (double sr, int block, bool sidechain)
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        if (sidechain)
        {
            auto layout = p->getBusesLayout();
            layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
            const bool ok = p->setBusesLayout (layout);
            if (! ok) std::printf ("(sidechain refusé)\n");
        }
        p->setRateAndBufferSizeDetails (sr, block);
        setP (*p, pid::autoGain, 0.0f);
        p->prepareToPlay (sr, block);
        return p;
    }

    // énergie (dB) d'une bande [lo, hi] sur une portion
    float bandDb (const juce::AudioBuffer<float>& b, double sr, int from, int to, float lo, float hi)
    {
        juce::dsp::IIR::Filter<float> h, l;
        h.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (sr, lo);
        l.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowPass (sr, hi);
        double e = 0;
        for (int i = 0; i < to; ++i)
        {
            const float y = l.processSample (h.processSample (0.5f * (b.getSample (0, i) + b.getSample (1, i))));
            if (i >= from) e += (double) y * y;
        }
        return (float) (10.0 * std::log10 (e / std::max (1, to - from) + 1e-20));
    }
    float maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        float m = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) m = std::max (m, std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return m;
    }
}

int v2cTests()
{
    std::printf ("\n=== v2.0c : sidechain, MIX par module, ordre de chaîne, AD-LIB\n");
    const double sr = 48000.0; const int block = 256;

    // 1) ordre de chaîne : 120 ordres différents, codage réversible
    {
        bool ok = true; std::set<std::array<int, 5>> seen;
        for (int i = 0; i < 120; ++i) { const auto o = t2f::chainFromIndex (i); ok &= t2f::chainToIndex (o) == i; seen.insert (o); }
        ok &= t2f::chainFromIndex (0) == std::array<int, 5> { 0, 1, 2, 3, 4 };
        check (ok && seen.size() == 120, "Ordre de chaîne : 120 ordres possibles, codage exact");
    }

    const auto v = voice (sr, 6.0);
    const auto bt = beat (sr, 6.0, 0.25f);
    const int from = (int) (sr * 3.0), to = (int) (sr * 6.0);

    // 2) UNMASK : rien ne change sans instru, sans sidechain ou à 0 %
    {
        auto p0 = make (sr, block, false);
        const auto ref = process (*p0, v, nullptr, block);
        auto p1 = make (sr, block, true);  setP (*p1, pid::unmask, 0.0f);
        const auto a = process (*p1, v, &bt, block);
        auto p2 = make (sr, block, false); setP (*p2, pid::unmask, 100.0f);
        const auto b = process (*p2, v, nullptr, block);
        check (maxDiff (ref, a) < 1.0e-6f && maxDiff (ref, b) < 1.0e-6f,
               juce::String::formatted ("UNMASK 0 %% ou sans sidechain : son identique (écarts %.1e / %.1e)", maxDiff (ref, a), maxDiff (ref, b)));
    }
    // 3) UNMASK : instru dense dans 1–4 kHz → la présence de la voix monte, sans toucher aux graves
    {
        auto pOff = make (sr, block, true); setP (*pOff, pid::unmask, 0.0f);
        auto pOn  = make (sr, block, true); setP (*pOn,  pid::unmask, 100.0f);
        const auto a = process (*pOff, v, &bt, block), b = process (*pOn, v, &bt, block);
        const float pres = bandDb (b, sr, from, to, 2000, 3400) - bandDb (a, sr, from, to, 2000, 3400);
        const float low  = bandDb (b, sr, from, to, 100, 500) - bandDb (a, sr, from, to, 100, 500);
        bool finite = true; float pk = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) { finite &= std::isfinite (b.getSample (c, i)); pk = std::max (pk, std::abs (b.getSample (c, i))); }
        check (finite && pk <= 1.0f && pres > 1.5f && pres < 6.0f && std::abs (low) < 0.5f,
               juce::String::formatted ("UNMASK 100 %% + instru dense : présence %+.1f dB, graves %+.1f dB", pres, low));
        // instru silencieuse → pas de boost
        juce::AudioBuffer<float> quiet (2, v.getNumSamples()); quiet.clear();
        auto pQ = make (sr, block, true); setP (*pQ, pid::unmask, 100.0f);
        const auto q = process (*pQ, v, &quiet, block);
        const float presQ = bandDb (q, sr, from, to, 2000, 3400) - bandDb (a, sr, from, to, 2000, 3400);
        check (std::abs (presQ) < 0.3f, juce::String::formatted ("UNMASK + instru muette : présence %+.2f dB (aucun boost)", presQ));
    }
    // 4) MIX par module : 100 % = identique à avant ; 0 % change le son
    {
        auto base = make (sr, block, false);
        setP (*base, pid::dblVoices, 2.0f); setP (*base, pid::satDrive, 60.0f); setP (*base, pid::reverbMix, 40.0f);
        base->prepareToPlay (sr, block);
        const auto ref = process (*base, v, nullptr, block);
        for (auto id : { pid::satMix, pid::dblMix, pid::spaceMix })
        {
            auto p = make (sr, block, false);
            setP (*p, pid::dblVoices, 2.0f); setP (*p, pid::satDrive, 60.0f); setP (*p, pid::reverbMix, 40.0f);
            setP (*p, id, 100.0f); p->prepareToPlay (sr, block);
            const auto same = process (*p, v, nullptr, block);
            auto q = make (sr, block, false);
            setP (*q, pid::dblVoices, 2.0f); setP (*q, pid::satDrive, 60.0f); setP (*q, pid::reverbMix, 40.0f);
            setP (*q, id, 0.0f); q->prepareToPlay (sr, block);
            const auto dry = process (*q, v, nullptr, block);
            check (maxDiff (ref, same) < 1.0e-6f && maxDiff (ref, dry) > 1.0e-3f,
                   juce::String::formatted ("%s : 100 %% = inchangé (%.1e), 0 %% change le son (%.3f)", id, maxDiff (ref, same), maxDiff (ref, dry)));
        }
    }
    // 5) changement d'ordre en pleine lecture : pas de clic, latence inchangée, l'ordre est appliqué
    {
        juce::AudioBuffer<float> sine (2, (int) (sr * 3.0));
        for (int i = 0; i < sine.getNumSamples(); ++i) { const float s = 0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / sr); sine.setSample (0, i, s); sine.setSample (1, i, s); }
        auto jump = [] (const juce::AudioBuffer<float>& b, int from2)
        {
            float m = 0;
            for (int c = 0; c < 2; ++c) for (int i = from2 + 1; i < b.getNumSamples(); ++i) m = std::max (m, std::abs (b.getSample (c, i) - b.getSample (c, i - 1)));
            return m;
        };
        auto p = make (sr, block, false);
        const int lat0 = p->getLatencySamples();
        const auto steady = process (*p, sine, nullptr, block);
        auto q = make (sr, block, false);
        const auto moved = process (*q, sine, nullptr, block, nullptr, [&] (int k) { if (k == 200) setP (*q, pid::chainOrder, (float) t2f::chainToIndex ({ 4, 2, 3, 1, 0 })); });
        auto r2 = make (sr, block, false);
        setP (*r2, pid::chainOrder, (float) t2f::chainToIndex ({ 4, 2, 3, 1, 0 })); r2->prepareToPlay (sr, block);
        const auto other = process (*r2, sine, nullptr, block);
        const int start = (int) (sr * 0.5);
        const float j0 = std::max (jump (steady, start), jump (other, start)), j1 = jump (moved, start);
        // un clic serait un saut de l'ordre de l'amplitude (0,3) ; on tolère la réadaptation des modules (niveau d'entrée différent)
        check (j1 <= j0 * 2.0f + 0.002f && q->getLatencySamples() == lat0,
               juce::String::formatted ("Ordre changé en pleine lecture : saut max %.4f (ancien / nouvel ordre seuls : %.4f), latence %d = %d", j1, j0, q->getLatencySamples(), lat0));
        check (maxDiff (steady, moved) > 1.0e-4f, "Le nouvel ordre change bien le traitement");
    }
    const auto v10 = voice (sr, 10.0);
    // 6) AD-LIB peint : la zone revient 1/8 plus tard, filtrée téléphone, sur un côté ; zone suivante de l'autre côté
    {
        auto run = [&] (bool withBlocks)
        {
            auto p = make (sr, block, false);
            auto* proc = p.get();
            juce::ignoreUnused (proc);
            Head h; h.bpm = 120; h.play = true;
            p->setPlayHead (&h);
            // zones (en noires) : 2,4 s → 3,0 s et 4,8 s → 5,4 s à 120 BPM
            if (withBlocks)
            {
                if (auto* tp = dynamic_cast<T2FMasterMixProcessor*> (p.get()))
                    tp->fxTrack.setBlocks ({ { 9, 4.8, 6.0 }, { 9, 9.6, 10.8 } });
                p->prepareToPlay (sr, block);
            }
            auto r = process (*p, v10, nullptr, block, &h);
            p->setPlayHead (nullptr);
            return std::make_pair (std::move (r), p->getLatencySamples());
        };
        auto [plain, latA] = run (false);
        auto [fx, latB] = run (true);
        // la sortie avec blocs est retardée de la latence de l'AI FX : on compare l'excédent d'énergie après chaque zone
        auto excess = [&] (double t0, double t1, int ch)
        {
            const int a = (int) (t0 * sr) + latB, b = std::min (fx.getNumSamples(), (int) (t1 * sr) + latB);
            const int a2 = (int) (t0 * sr) + latA, b2 = std::min (plain.getNumSamples(), (int) (t1 * sr) + latA);
            double e1 = 0, e2 = 0;
            for (int i = a; i < b; ++i) e1 += (double) fx.getSample (ch, i) * fx.getSample (ch, i);
            for (int i = a2; i < b2; ++i) e2 += (double) plain.getSample (ch, i) * plain.getSample (ch, i);
            return (float) (10.0 * std::log10 ((e1 + 1e-12) / (e2 + 1e-12)));
        };
        // 1re zone : 2,4 s → 3,0 s ; l'ad-lib commence 1/8 (0,25 s) plus tard
        const float l1 = excess (2.65, 3.5, 0), r1 = excess (2.65, 3.5, 1);
        const float l2 = excess (5.05, 5.9, 0), r2 = excess (5.05, 5.9, 1);
        const float before = std::max (excess (1.0, 2.3, 0), excess (1.0, 2.3, 1));
        const bool sideA = l1 > r1, sideB = l2 > r2;
        check (latB >= latA && std::max (l1, r1) > 1.0f && std::abs (before) < 0.2f && std::abs (l1 - r1) > 1.0f && sideA != sideB,
               juce::String::formatted ("AD-LIB : +%.1f/%.1f dB après la 1re zone, +%.1f/%.1f dB après la 2e (G/D), avant : %+.2f dB",
                                        l1, r1, l2, r2, before));
    }
    // 7) presets d'usine : présents, sans NaN, crête sous 0 dBFS ; « Live Record » = latence nulle
    {
        auto p = make (sr, block, false);
        int found = 0; bool ok = true; int liveLat = -1;
        for (int i = 0; i < p->getNumPrograms(); ++i)
        {
            const auto name = p->getProgramName (i);
            if (! (name.startsWith ("Rap Front") || name.startsWith ("Trap Auto") || name.startsWith ("R&B / Pop") || name.startsWith ("Afro Warm")
                   || name.startsWith ("Drill Dark") || name.startsWith ("Podcast / Voix") || name.startsWith ("Live Record") || name.startsWith ("Init /"))) continue;
            ++found;
            p->setCurrentProgram (i);
            p->prepareToPlay (sr, block);
            const auto o = process (*p, v, nullptr, block);
            for (int c = 0; c < 2; ++c) for (int k = 0; k < o.getNumSamples(); ++k) { const float x = o.getSample (c, k); ok &= std::isfinite (x) && std::abs (x) <= 1.0f; }
            if (name.startsWith ("Live Record")) liveLat = p->getLatencySamples();
        }
        check (found == 8 && ok && liveLat == 0, juce::String::formatted ("8 presets d'usine : %d trouvés, son propre, Live Record latence %d", found, liveLat));
    }
    // 8) limiteur : la file monotone donne exactement le même son que l'ancien parcours complet de la fenêtre
    {
        t2f::dsp::TruePeakLimiter lim; lim.prepare (sr); lim.setParams (-1.0f, 80.0f, 12.0f);
        // référence : l'ancien algorithme (minimum par parcours complet)
        const int look = std::max (2, (int) std::round (sr * 0.004)), win = look + 1;
        std::vector<float> minRing ((size_t) win, 1.0f), boxRing ((size_t) win, 1.0f);
        std::array<std::vector<float>, 2> delay { std::vector<float> ((size_t) look, 0.0f), std::vector<float> ((size_t) look, 0.0f) };
        std::array<std::array<float, 3>, 2> hist {};
        double boxSum = win; int dPos = 0, rPos = 0, recount = 0; float rel = 1.0f;
        const float ceil = t2f::dsp::dbToGain (-1.0f) * 0.995f, drive = t2f::dsp::dbToGain (12.0f), relCoef = t2f::dsp::timeCoef (sr, 80.0f);
        auto interPeak = [] (std::array<float, 3>& h, float x)
        {
            const float p0 = h[0], p1 = h[1], p2 = h[2], p3 = x; h[0] = p1; h[1] = p2; h[2] = p3;
            float m = std::max (std::abs (p2), std::abs (p3));
            for (float t : { 0.25f, 0.5f, 0.75f })
            {
                const float v = 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t * t * t);
                m = std::max (m, std::abs (v));
            }
            return m;
        };
        juce::AudioBuffer<float> a (v), b (v);
        float maxD = 0.0f;
        for (int off = 0; off < a.getNumSamples(); off += block)
        {
            const int len = std::min (block, a.getNumSamples() - off);
            float* d2[2] { a.getWritePointer (0, off), a.getWritePointer (1, off) };
            lim.process (d2, 2, len);
            for (int i = 0; i < len; ++i)
            {
                float peak = 0.0f; float x[2];
                for (int c = 0; c < 2; ++c) { x[c] = b.getSample (c, off + i) * drive; peak = std::max (peak, interPeak (hist[(size_t) c], x[c])); }
                const float target = peak > ceil ? ceil / peak : 1.0f;
                minRing[(size_t) rPos] = target;
                float mn = 1.0f; for (float q : minRing) mn = std::min (mn, q);
                boxSum += (double) mn - (double) boxRing[(size_t) rPos]; boxRing[(size_t) rPos] = mn;
                if (++recount >= 8192) { recount = 0; boxSum = 0; for (float q : boxRing) boxSum += q; }
                rPos = (rPos + 1) % win;
                const float avg = (float) (boxSum / win);
                rel = avg < rel ? avg : avg + (rel - avg) * relCoef;
                for (int c = 0; c < 2; ++c)
                {
                    auto& dl = delay[(size_t) c];
                    const float y = dl[(size_t) dPos]; dl[(size_t) dPos] = x[c];
                    b.setSample (c, off + i, juce::jlimit (-ceil, ceil, y * rel));
                }
                dPos = (dPos + 1) % look;
            }
        }
        maxD = maxDiff (a, b);
        check (maxD == 0.0f, juce::String::formatted ("Limiteur (file monotone) : identique à l'ancien calcul (écart max %.1e)", maxD));
    }
    // 9) VOCAL RIDER : phrases fortes / faibles ramenées au même niveau, souffle des silences jamais remonté
    {
        // phrases de 0,85 s, puis 0,75 s de souffle seul (respiration)
        const double per = 1.6;
        const int n = (int) (sr * 16.0);
        juce::AudioBuffer<float> x (2, n);
        juce::Random rnd (3);
        const auto base = voice (sr, 16.0, per, 0.85);
        // phrases de 0,85 s toutes les 1,2 s : une forte (~-14 dBFS RMS), une faible (18 dB plus bas)… + souffle constant à -66 dB
        float norm = 1.0f;
        {
            double e = 0; const int a0 = (int) (0.2 * sr), a1 = (int) (0.8 * sr);
            for (int i = a0; i < a1; ++i) e += (double) base.getSample (0, i) * base.getSample (0, i);
            norm = (float) (std::pow (10.0, -14.0 / 20.0) / std::sqrt (e / (a1 - a0) + 1e-20)) * 0.5f;
        }
        for (int i = 0; i < n; ++i)
        {
            const int phrase = (int) ((i / sr) / per);
            const float g = (phrase % 2 == 0) ? 1.0f : 0.125f;   // -18 dB d'écart
            const float noise = (rnd.nextFloat() * 2 - 1) * 0.0005f;
            for (int c = 0; c < 2; ++c) x.setSample (c, i, base.getSample (c, i) * g * 2.0f * norm + noise);
        }
        auto phraseDb = [&] (const juce::AudioBuffer<float>& b, int k)
        {
            const int a0 = (int) ((k * per + 0.2) * sr), a1 = (int) ((k * per + 0.8) * sr);
            double e = 0; for (int i = a0; i < a1; ++i) e += (double) b.getSample (0, i) * b.getSample (0, i);
            return (float) (10.0 * std::log10 (e / (a1 - a0) + 1e-20));
        };
        auto gapDb = [&] (const juce::AudioBuffer<float>& b, int k)
        {
            const int a0 = (int) ((k * per + 1.15) * sr), a1 = (int) ((k * per + 1.55) * sr);   // de 0,3 à 0,7 s après la phrase
            double e = 0; for (int i = a0; i < a1; ++i) e += (double) b.getSample (0, i) * b.getSample (0, i);
            return (float) (10.0 * std::log10 (e / (a1 - a0) + 1e-20));
        };
        juce::AudioBuffer<float> y (x);
        t2f::dsp::VocalRider r; r.prepare (sr); r.setParams (1.0f, -18.0f);
        float maxStep = 0.0f, prevG = 1.0f;
        for (int off = 0; off < n; off += block)
        {
            const int len = std::min (block, n - off);
            float* d2[2] { y.getWritePointer (0, off), y.getWritePointer (1, off) };
            r.process (d2, 2, len);

            for (int i = 0; i < len; ++i)
            {
                const float in = x.getSample (0, off + i);
                const float inPrev = off + i > 0 ? x.getSample (0, off + i - 1) : 0.0f;
                if (std::abs (in) > 0.001f && std::abs (inPrev) > 0.001f)
                {
                    const float g = y.getSample (0, off + i) / in, gp = y.getSample (0, off + i - 1) / inPrev;
                    maxStep = std::max (maxStep, std::abs (g - gp));
                }
                juce::ignoreUnused (prevG);
            }
        }
        // phrases 4 à 9 (après la mise en route)
        const float before = (phraseDb (x, 4) + phraseDb (x, 6) + phraseDb (x, 8)) / 3 - (phraseDb (x, 5) + phraseDb (x, 7) + phraseDb (x, 9)) / 3;
        const float after  = (phraseDb (y, 4) + phraseDb (y, 6) + phraseDb (y, 8)) / 3 - (phraseDb (y, 5) + phraseDb (y, 7) + phraseDb (y, 9)) / 3;
        float gapUp = -100.0f;
        for (int k = 4; k < 9; ++k) gapUp = std::max (gapUp, gapDb (y, k) - gapDb (x, k));
        check (after < before - 8.0f && gapUp < 3.0f && maxStep < 0.01f,
               juce::String::formatted ("Vocal Rider : écart fort / faible %.1f dB → %.1f dB, respirations entre les phrases max %+.1f dB, saut de gain max %.4f",
                                        before, after, gapUp, maxStep));
        // dans un long silence (souffle seul), le gain revient à 0 dB
        juce::AudioBuffer<float> hiss (2, (int) (sr * 4));
        for (int i = 0; i < hiss.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) hiss.setSample (c, i, (rnd.nextFloat() * 2 - 1) * 0.0005f);
        for (int off = 0; off < hiss.getNumSamples(); off += block)
        {
            const int len = std::min (block, hiss.getNumSamples() - off);
            float* d2[2] { hiss.getWritePointer (0, off), hiss.getWritePointer (1, off) };
            r.process (d2, 2, len);
        }
        check (std::abs (r.meterDb.load()) < 0.5f, juce::String::formatted ("Vocal Rider : souffle seul pendant 4 s → gain %+.2f dB (pas de remontée)", r.meterDb.load()));
    }
    return fails;
}
