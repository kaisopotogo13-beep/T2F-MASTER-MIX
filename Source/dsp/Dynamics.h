#pragma once
#include "Common.h"

namespace t2f::dsp
{
    // Biquad à coefficients interpolés (évite les « clics » quand le gain bouge)
    struct SmoothBiquad
    {
        Biquad f[2];
        void reset() { f[0].reset(); f[1].reset(); }
        template <typename Fn> void design (Fn&& fn) { Biquad t; fn (t); for (auto& b : f) { b.b0 = t.b0; b.b1 = t.b1; b.b2 = t.b2; b.a1 = t.a1; b.a2 = t.a2; } }
    };

    //==========================================================================
    // De-esser à bande séparée et seuil adaptatif : il compare les sifflantes au
    // timbre habituel de la voix (et non à un seuil fixe), donc il n'agit que sur
    // les « S » vraiment trop forts. Séparation complémentaire : aucune coloration.
    class DeEsser
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            for (auto& c : ch) { c.lo.reset(); c.det.reset(); c.full.reset(); }
            bandEnv.set (sr, 0.25f, 28.0f); fullEnv.set (sr, 3.0f, 60.0f);   // attaque plus rapide : le début du « s » est pris
            gA = timeCoef (sr, 0.5f); gR = timeCoef (sr, 55.0f);
            refCoef = timeCoef (sr, 1500.0f);
            gain = 1.0f; lastF = -1.0f; ref = -12.0f; lastDb = 0.0f;
        }

        void setParams (float amount01, float freqHz)
        {
            amount = amount01;
            if (std::abs (freqHz - lastF) > 1.0f)
            {
                lastF = freqHz;
                for (auto& c : ch)
                {
                    c.det.bandpass (sr, freqHz, 1.4); c.full.highpass (sr, 150.0, 0.7071);
                    c.lo.lowpass (sr, freqHz * 0.75, 0.7071);
                }
            }
            margin = 10.0f - 5.0f * amount01;           // marge au-dessus du timbre habituel (dB)
            maxRed = 2.0f + 9.0f * amount01;            // réduction maximale (dB)
            slope = 0.35f + 0.4f * amount01;
        }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            float peakRed = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                float b = 0.0f, f = 0.0f;
                for (int c = 0; c < numCh; ++c)
                {
                    const float x = data[c][i];
                    b = std::max (b, std::abs (ch[(size_t) c].det.process (x)));
                    f = std::max (f, std::abs (ch[(size_t) c].full.process (x)));
                }
                const float bDb = gainToDb (bandEnv.process (b) + 1.0e-7f), fDb = gainToDb (fullEnv.process (f) + 1.0e-7f);
                const float rel = bDb - fDb;
                if (fDb > -50.0f) ref = rel + refCoef * (ref - rel);   // timbre habituel (moyenne lente)
                float target = 1.0f;
                if (amount > 0.001f && bDb > -55.0f)
                {
                    const float excess = rel - (ref + margin);
                    if (excess > 0.0f) target = dbToGain (-std::min (maxRed, excess * slope));
                }
                gain = target + (target < gain ? gA : gR) * (gain - target);
                peakRed = std::max (peakRed, 1.0f - gain);
                // séparation complémentaire : seule la bande des sifflantes baisse,
                // gain lissé échantillon par échantillon (aucun changement de filtre = aucun artefact)
                for (int c = 0; c < numCh; ++c)
                {
                    const float x = data[c][i];
                    const float lo = ch[(size_t) c].lo.process (x);
                    data[c][i] = lo + gain * (x - lo);
                }
            }
            reductionDb = -gainToDb (1.0f - peakRed, -40.0f);
        }

        float reductionDb = 0.0f;

    private:
        struct Chan { Biquad lo, det, full; };
        std::array<Chan, 2> ch;
        Envelope bandEnv, fullEnv;
        double sr = 48000.0;
        float amount = 0, margin = 5.0f, maxRed = 8.0f, slope = 0.6f, gA = 0, gR = 0, gain = 1.0f, lastF = 6000.0f, ref = -12.0f, refCoef = 0.999f, lastDb = 0.0f;
        unsigned counter = 0;
    };

    //==========================================================================
    // Clarity : passe-haut adapté à la voix, nettoyage dynamique de la « boue »
    // (bas-médiums) et présence, + récupération des harmoniques après débruitage.
    class Clarity
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            for (auto& c : ch) { c.hp1.reset(); c.hp2.reset(); c.mud.reset(); c.pres.reset(); c.mudDet.reset(); c.exBand.reset(); c.exHp.reset();
                                 c.exBand.bandpass (sr, 4200.0, 0.7); c.exHp.highpass (sr, 2500.0, 0.7);
                                 c.exSat.a = -1.0f; c.exSat.b = 1.0f; c.exSat.reset(); }   // u - tanh(u)
            lastMud = -1.0f;
            mudEnv.set (sr, 10.0f, 150.0f); fullEnv.set (sr, 10.0f, 150.0f);
            counter = 0; mudGainDb = 0.0f;
            // lissage de la coupe de boue : mis à jour tous les 32 échantillons ; constante de temps fixe (3 ms)
            // quelle que soit la fréquence d'échantillonnage (même réglage qu'avant à 48 kHz)
            mudSmooth = 1.0f - timeCoef (sr / 32.0, 3.0f);
        }

        void setParams (float clarity01, const VoiceProfile& vp, bool harmonicRecovery, float denoiseReduction01)
        {
            amount = clarity01; prof = vp;
            recover = harmonicRecovery ? juce::jlimit (0.0f, 1.0f, denoiseReduction01 * 1.6f + 0.15f) : 0.0f;
        }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            for (int i = 0; i < n; ++i)
            {
                if ((counter++ & 31) == 0) updateFilters();

                float md = 0.0f, fl = 0.0f;
                for (int c = 0; c < numCh; ++c)
                {
                    auto& s = ch[(size_t) c];
                    float x = data[c][i];
                    x = s.hp2.process (s.hp1.process (x));
                    md = std::max (md, std::abs (s.mudDet.process (x)));
                    fl = std::max (fl, std::abs (x));
                    x = s.pres.process (s.mud.process (x));

                    if (recover > 0.0f)
                    {
                        // excitation douce de la bande 2,5 – 7 kHz (harmoniques perdues)
                        const float band = s.exBand.process (x);
                        // (band - tanh(4·band)/4) calculé en ADAA : harmoniques sans repliement ni dureté
                        const float ex = s.exHp.process (s.exSat.process (band * 4.0f) * 0.25f);
                        x += ex * recover * 3.0f;
                    }
                    data[c][i] = x;
                }
                mudLevel = mudEnv.process (md);
                fullLevel = fullEnv.process (fl);
            }
        }

        // pour l'affichage
        float hpFreq = 20.0f, mudGainDb = 0.0f, presGainDb = 0.0f;

    private:
        void updateFilters()
        {
            hpFreq = 20.0f + (prof.hpf - 20.0f) * std::min (1.0f, amount * 1.6f);
            // la boue est réduite davantage quand elle domine le signal
            const float ratioDb = gainToDb (mudLevel + 1.0e-6f) - gainToDb (fullLevel + 1.0e-6f);
            const float dyn = juce::jlimit (0.0f, 1.0f, (ratioDb + 9.0f) / 6.0f);
            const float targetMud = -amount * (2.0f + 4.0f * dyn);
            mudGainDb += mudSmooth * (targetMud - mudGainDb);
            presGainDb = amount * 5.5f;
            for (auto& s : ch)
            {
                setCoefs (s.hp1, [&] (Biquad& b) { b.highpass (sr, hpFreq, 0.54119610); });
                setCoefs (s.hp2, [&] (Biquad& b) { b.highpass (sr, hpFreq, 1.30656296); });
                setCoefs (s.mud,  [&] (Biquad& b) { b.peak (sr, prof.mudFreq, 1.1, mudGainDb); });
                setCoefs (s.pres, [&] (Biquad& b) { b.peak (sr, prof.presenceFreq, 0.8, presGainDb); });
            }
            if (std::abs (prof.mudFreq - lastMud) > 1.0f) { lastMud = prof.mudFreq; for (auto& s : ch) s.mudDet.bandpass (sr, prof.mudFreq, 1.2); }
        }
        template <typename Fn> static void setCoefs (Biquad& d, Fn&& fn) { Biquad t; fn (t); d.b0 = t.b0; d.b1 = t.b1; d.b2 = t.b2; d.a1 = t.a1; d.a2 = t.a2; }

        struct Chan { Biquad hp1, hp2, mud, pres, mudDet, exBand, exHp; AdaaTanh exSat; };
        std::array<Chan, 2> ch;
        Envelope mudEnv, fullEnv;
        VoiceProfile prof = getProfile (0);
        double sr = 48000.0;
        float amount = 0.5f, recover = 0.0f, mudLevel = 0, fullLevel = 0, lastMud = -1.0f;
        float mudSmooth = 0.2f;
        unsigned counter = 0;
    };

    //==========================================================================
    // Compresseur optique : genou doux, relâchement à deux étages dépendant
    // du programme (comme une cellule LA-2A), gain de compensation automatique.
    class OptoCompressor
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate; grFast = grSlow = 0.0f; held = 0.0f;
            rms.set (sr, 8.0f, 8.0f);   // vrai détecteur RMS (puissance moyennée ~8 ms)
            // le détecteur n'écoute pas les graves de proximité (< 130 Hz) : pas de pompage ; le son, lui, garde ses graves
            for (auto& h : scHp) { h.highpass (sr, 130.0, 0.7071); h.reset(); }
            lvlRef = -24.0f; refCoef = timeCoef (sr, 2500.0f);
        }

        void setParams (float amount01, float ratio_, float attackMs, float releaseMs)
        {
            amount = amount01;
            thr = -6.0f - 34.0f * amount01;   // remplacé en continu par le seuil automatique
            ratio = ratio_;
            aA = timeCoef (sr, attackMs);
            aRf = timeCoef (sr, releaseMs);
            aRs = timeCoef (sr, releaseMs * 5.0f);
            // compensation : 60 % de la réduction obtenue sur un signal à -18 dBFS
            makeupDb = amount01 > 0.0f ? 0.6f * (8.0f - 3.0f + 16.0f * amount01) * (1.0f - 1.0f / std::max (1.01f, ratio_)) : 0.0f;
        }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            float peakGr = 0.0f;
            const float mk = dbToGain (makeupDb);
            for (int i = 0; i < n; ++i)
            {
                float d = 0.0f;
                for (int c = 0; c < numCh; ++c) { const float hx = scHp[(size_t) c].process (data[c][i]); d = std::max (d, hx * hx); }
                const float lvl = 0.5f * gainToDb (rms.process (d), -240.0f);
                // seuil automatique : suit le niveau moyen de la voix, la compression
                // est donc la même que tu chantes fort ou doucement (comme un ingé qui règle le seuil)
                if (lvl > lvlRef - 18.0f && lvl > -70.0f) lvlRef = lvl + refCoef * (lvlRef - lvl);
                thr = juce::jlimit (-50.0f, -6.0f, lvlRef + 3.0f - 16.0f * amount);
                const float gr = amount > 0.0f ? staticGr (lvl) : 0.0f;

                if (gr > grFast) grFast = gr + aA * (grFast - gr);
                else             grFast = gr + aRf * (grFast - gr);
                // l'étage lent « se charge » quand la compression dure
                held = std::min (1.0f, held + (gr > 1.0f ? 0.00002f : -0.00001f) * (float) (48000.0 / sr));
                held = std::max (0.0f, held);
                if (gr > grSlow) grSlow = gr + aA * (grSlow - gr);
                else             grSlow = gr + aRs * (grSlow - gr);
                const float g = grFast + held * std::max (0.0f, grSlow - grFast);

                peakGr = std::max (peakGr, g);
                const float k = (1.0f - mix) + mix * dbToGain (-g) * mk;
                for (int c = 0; c < numCh; ++c) data[c][i] *= k;
            }
            grDb = peakGr;
        }

        float grDb = 0.0f;
        // compression parallèle : 1 = 100 % compressé
        void setMix (float m01) noexcept { mix = juce::jlimit (0.0f, 1.0f, m01); }

    private:
        float mix = 1.0f;
        float lvlRef = -24.0f, refCoef = 0.9999f;
        float staticGr (float x) const
        {
            const float knee = 8.0f, d = x - thr;
            if (2.0f * d < -knee) return 0.0f;
            if (2.0f * std::abs (d) <= knee) { const float t = d + knee * 0.5f; return (1.0f - 1.0f / ratio) * t * t / (2.0f * knee); }
            return d * (1.0f - 1.0f / ratio);
        }
        Envelope rms;
        std::array<Biquad, 2> scHp;
        double sr = 48000.0;
        float amount = 0, thr = -18, ratio = 3, aA = 0, aRf = 0, aRs = 0, makeupDb = 0, grFast = 0, grSlow = 0, held = 0;
    };

    //==========================================================================
    // EQ dynamique 3 bandes (la 3e = « Air Band », en plateau ou en cloche).
    // Mode dynamique : les creux n'agissent que lorsque la bande est trop forte,
    // les bosses que lorsqu'elle manque.
    class DynamicEQ
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            for (auto& b : bands) { for (auto& c : b.f) c.reset(); for (auto& c : b.det) c.reset(); b.env.set (sr, 5.0f, 120.0f); b.ref.set (sr, 300.0f, 1500.0f); b.applied = 0.0f; }
            full.set (sr, 300.0f, 1500.0f);
            counter = 0;
            applySmooth = 1.0f - timeCoef (sr / 32.0, 2.3f);   // même rapidité qu'avant à 48 kHz, identique en 44,1 / 96 kHz
        }

        void setParams (bool dynamic_, bool shelf3, const std::array<float, 3>& f, const std::array<float, 3>& g)
        {
            dynamic = dynamic_; shelf = shelf3;
            for (int b = 0; b < 3; ++b)
            {
                auto& B = bands[(size_t) b];
                if (std::abs (f[(size_t) b] - B.freq) > 0.5f)
                {
                    B.freq = f[(size_t) b];
                    for (auto& d : B.det) d.bandpass (sr, B.freq, b == 2 ? 0.7 : 1.2);
                }
                B.gain = g[(size_t) b];
            }
        }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            for (int i = 0; i < n; ++i)
            {
                if ((counter++ & 31) == 0) update();
                float fl = 0.0f;
                for (int c = 0; c < numCh; ++c) fl = std::max (fl, std::abs (data[c][i]));
                fullLevel = full.process (fl);
                for (auto& B : bands)
                {
                    float d = 0.0f;
                    for (int c = 0; c < numCh; ++c) d = std::max (d, std::abs (B.det[(size_t) c].process (data[c][i])));
                    B.level = B.env.process (d);
                    B.refLevel = B.ref.process (d);
                    for (int c = 0; c < numCh; ++c) data[c][i] = B.f[(size_t) c].process (data[c][i]);
                }
            }
        }

        // gains appliqués (dB), pour l'affichage
        std::array<float, 3> appliedDb() const { return { bands[0].applied, bands[1].applied, bands[2].applied }; }

        // réponse (dB) à une fréquence donnée, pour l'affichage
        float responseDb (float f) const
        {
            double m = 1.0;
            for (auto& B : bands) m *= B.f[0].magnitude (sr, f);
            return (float) (20.0 * std::log10 (std::max (m, 1.0e-6)));
        }

    private:
        struct Band
        {
            Biquad f[2], det[2];
            Envelope env, ref;
            float freq = -1, gain = 0, applied = 0, level = 0, refLevel = 0;
        };

        void update()
        {
            for (int b = 0; b < 3; ++b)
            {
                auto& B = bands[(size_t) b];
                float target = B.gain;
                if (dynamic)
                {
                    // écart entre le niveau instantané de la bande et sa moyenne longue
                    const float dev = gainToDb (B.level + 1.0e-6f) - gainToDb (B.refLevel + 1.0e-6f);
                    const float k = B.gain < 0.0f ? juce::jlimit (0.0f, 1.0f, (dev + 1.0f) / 6.0f)
                                                  : juce::jlimit (0.0f, 1.0f, (1.0f - dev) / 6.0f);
                    target = B.gain * k;
                }
                B.applied += applySmooth * (target - B.applied);
                for (auto& f : B.f)
                {
                    Biquad t;
                    if (b == 2 && shelf) t.highShelf (sr, B.freq, 0.707, B.applied);
                    else                 t.peak (sr, B.freq, b == 2 ? 0.8 : (b == 0 ? 1.0 : 1.4), B.applied);
                    f.b0 = t.b0; f.b1 = t.b1; f.b2 = t.b2; f.a1 = t.a1; f.a2 = t.a2;
                }
            }
        }

        std::array<Band, 3> bands;
        Envelope full;
        double sr = 48000.0;
        bool dynamic = true, shelf = true;
        float fullLevel = 0.0f;
        float applySmooth = 0.25f;
        unsigned counter = 0;
    };

    //==========================================================================
    // Air & Shine : plateau aigu doux + excitation harmonique très fine
    //==========================================================================
    // VOCAL RIDER (auto-leveler) : chaque mot ressort au même niveau.
    // Placé juste après le débruitage / nettoyage (le bruit de fond est déjà parti) et avant le compresseur
    // et le limiteur. Zéro latence.
    //  - niveau court terme : RMS ~180 ms, comparé à une cible (−18 dBFS par défaut, ou celle trouvée par l'IA)
    //  - anti-souffle : il n'agit que quand la voix chante (niveau > plancher de bruit + 10 dB et > −55 dBFS) ;
    //    dans les silences et respirations, le gain revient doucement à 0 dB (jamais de souffle remonté)
    //  - plage : +8 dB sur les mots bas, −6 dB sur les mots criés ; 40 ms quand ça baisse, 250 ms quand ça remonte
    //  - calcul du gain tous les 16 échantillons, rampe linéaire entre deux : aucun clic
    //==========================================================================
    class VocalRider
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            rms.set (sr, 180.0f, 180.0f);
            fast.set (sr, 3.0f, 20.0f);   // détecteur rapide pour savoir si la voix chante (respirations repérées tout de suite)
            holdLen = (int) std::round (0.08 * sr / ctlLen);   // 80 ms de maintien : les petits creux entre syllabes ne font pas pomper
            const double ctlRate = sr / ctlLen;
            floorUp = timeCoef (ctlRate, 3000.0f);   // le plancher de bruit remonte lentement dans les silences…
            floorUpVoiced = timeCoef (ctlRate, 60000.0f);   // …et presque pas pendant le chant (sinon les mots bas passeraient pour du bruit)
            floorDn = timeCoef (ctlRate, 150.0f);    // …et redescend vite
            gAtk = timeCoef (ctlRate, 40.0f); gRel = timeCoef (ctlRate, 250.0f);
            vadSm = timeCoef (ctlRate, 30.0f);
            reset();
        }
        void reset()
        {
            rms.reset(); fast.reset(); noiseDb = -70.0f; gainDb = 0.0f; vad = 0.0f;
            gNow = 1.0f; gStep = 0.0f; gTarget = 1.0f; ctl = 0; hold = 0;
            meterDb.store (0.0f);
        }
        void setParams (float amount01, float targetDb) noexcept { amount = juce::jlimit (0.0f, 1.0f, amount01); target = targetDb; }

        void process (float* const* data, int nch, int n) noexcept
        {
            nch = std::min (nch, 2);
            if (amount <= 0.0005f && gainDb == 0.0f && gNow == 1.0f) { meterDb.store (0.0f); return; }
            for (int i = 0; i < n; ++i)
            {
                float p = 0.0f;
                for (int c = 0; c < nch; ++c) p = std::max (p, data[c][i] * data[c][i]);
                const float e = rms.process (p), ef = fast.process (p);
                if (ctl == 0)
                {
                    const float lvl = 10.0f * std::log10 (e + 1.0e-12f);    // niveau du mot (180 ms) : sert au nivellement
                    const float lf  = 10.0f * std::log10 (ef + 1.0e-12f);   // niveau instantané : sert à savoir si ça chante
                    // plancher de bruit : suit les creux du signal
                    noiseDb = lf < noiseDb ? lf + floorDn * (noiseDb - lf) : lf + (vad > 0.35f ? floorUpVoiced : floorUp) * (noiseDb - lf);
                    // la voix chante-t-elle ? (douce transition 0..1)
                    float v = juce::jlimit (0.0f, 1.0f, (lf - (noiseDb + 10.0f)) / 6.0f) * juce::jlimit (0.0f, 1.0f, (lf + 55.0f) / 6.0f);
                    if (v > 0.5f) hold = holdLen; else if (hold > 0) { --hold; v = 1.0f; }
                    vad = v + vadSm * (vad - v);
                    float want = 0.0f;
                    if (vad > 0.35f) want = juce::jlimit (-6.0f, 8.0f, target - lvl) * amount * vad;
                    gainDb = want < gainDb ? want + gAtk * (gainDb - want) : want + gRel * (gainDb - want);
                    if (std::abs (gainDb) < 1.0e-4f && amount <= 0.0005f) gainDb = 0.0f;
                    const float gNext = gainDb == 0.0f ? 1.0f : dbToGain (gainDb);
                    gStep = (gNext - gNow) / (float) ctlLen; gTarget = gNext;
                }
                ctl = (ctl + 1) % ctlLen;
                gNow += gStep;
                if (ctl == 0) gNow = gTarget;
                for (int c = 0; c < nch; ++c) data[c][i] *= gNow;
            }
            meterDb.store (gainDb);
        }

        std::atomic<float> meterDb { 0.0f };   // gain appliqué (dB), pour l'interface

    private:
        static constexpr int ctlLen = 16;
        double sr = 48000.0;
        Envelope rms, fast;
        float amount = 0.0f, target = -18.0f, noiseDb = -70.0f, gainDb = 0.0f, vad = 0.0f;
        float floorUp = 0.999f, floorUpVoiced = 0.9999f, floorDn = 0.99f, gAtk = 0.99f, gRel = 0.999f, vadSm = 0.9f;
        float gNow = 1.0f, gStep = 0.0f, gTarget = 1.0f;
        int ctl = 0, hold = 0, holdLen = 240;
    };

    class AirShine
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            for (auto& c : ch) { c.shelf.reset(); c.hp.reset(); c.hp2.reset(); }
            for (auto& c : ch) { c.hp.highpass (sr, 6000.0, 0.7); c.hp2.highpass (sr, 7000.0, 0.7); c.sat.a = 1.0f; c.sat.b = -0.85f; c.sat.reset(); }   // tanh(u) - 0,85·u
            last = -1.0f;
        }
        void setParams (float amount01)
        {
            if (std::abs (amount01 - last) < 1.0e-4f) return;
            last = amount01;
            for (auto& c : ch) { Biquad t; t.highShelf (sr, 8500.0, 0.6, amount01 * 8.0); c.shelf.b0 = t.b0; c.shelf.b1 = t.b1; c.shelf.b2 = t.b2; c.shelf.a1 = t.a1; c.shelf.a2 = t.a2; }
            exciter = amount01 * 0.35f;
        }
        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            for (int c = 0; c < numCh; ++c)
            {
                auto& s = ch[(size_t) c];
                for (int i = 0; i < n; ++i)
                {
                    float x = s.shelf.process (data[c][i]);
                    if (exciter > 0.0f)
                    {
                        const float h = s.hp.process (x);
                        // (tanh(3h)/3 - 0,85·h) en ADAA : air soyeux, sans repliement
                        x += s.hp2.process (s.sat.process (h * 3.0f) / 3.0f) * exciter;
                    }
                    data[c][i] = x;
                }
            }
        }
    private:
        struct Chan { Biquad shelf, hp, hp2; AdaaTanh sat; };
        std::array<Chan, 2> ch;
        double sr = 48000.0;
        float exciter = 0.0f, last = -1.0f;
    };

    //==========================================================================
    // Limiteur final à anticipation avec détection des crêtes inter-échantillons
    class TruePeakLimiter
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            look = std::max (2, (int) std::round (sr * 0.004));   // 4 ms : attaque douce, pas de distorsion dans les graves
            win = look + 1;
            for (auto& d : delay) d.assign ((size_t) look, 0.0f);
            minRing.assign ((size_t) win, 1.0f);
            boxRing.assign ((size_t) win, 1.0f);
            dqVal.assign ((size_t) win + 1, 1.0f);   // file monotone (minimum glissant en O(1))
            dqIdx.assign ((size_t) win + 1, 0);
            for (auto& h : hist) h = { 0, 0, 0 };
            reset();
        }
        void reset()
        {
            for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
            std::fill (minRing.begin(), minRing.end(), 1.0f);
            std::fill (boxRing.begin(), boxRing.end(), 1.0f);
            boxSum = win; dPos = rPos = 0; rel = 1.0f; recount = 0;
            dqHead = dqSize = 0; sampleIdx = 0;
            for (auto& h : hist) h = { 0, 0, 0 };
        }
        int getLatency() const noexcept { return softOnly ? 0 : look; }
        // Live Monitor : simple écrêteur doux, sans anticipation (zéro latence)
        void setSoftOnly (bool s) noexcept { if (s != softOnly) { softOnly = s; reset(); } }

        void setParams (float ceilingDb, float releaseMs, float driveDb)
        {
            ceil = dbToGain (ceilingDb) * 0.995f;   // petite marge pour les crêtes inter-échantillons
            relCoef = timeCoef (sr, releaseMs);
            drive = dbToGain (driveDb);
        }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            if (softOnly)
            {
                float minG = 1.0f;
                const float knee = 0.7f * ceil;
                for (int c = 0; c < numCh; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        const float x = data[c][i] * drive, a = std::abs (x);
                        float y = x;
                        if (a > knee)
                        {
                            const float over = (a - knee) / (ceil - knee);
                            y = std::copysign (knee + (ceil - knee) * std::tanh (over), x);
                            minG = std::min (minG, std::abs (y) / a);
                        }
                        data[c][i] = y;
                    }
                grDb = -gainToDb (minG, -60.0f);
                return;
            }
            float minG = 1.0f;
            for (int i = 0; i < n; ++i)
            {
                float peak = 0.0f;
                for (int c = 0; c < numCh; ++c)
                {
                    const float x = data[c][i] * drive;
                    data[c][i] = x;
                    peak = std::max (peak, interPeak (hist[(size_t) c], x));
                }
                const float target = peak > ceil ? ceil / peak : 1.0f;
                // minimum des « win » dernières valeurs : file monotone (O(1) amorti, même résultat qu'un parcours complet ;
                // les cases pas encore remplies valaient 1, et target <= 1, donc le minimum est identique)
                {
                    const int cap = win + 1;
                    while (dqSize > 0 && dqVal[(size_t) ((dqHead + dqSize - 1) % cap)] >= target) --dqSize;
                    const int at = (dqHead + dqSize) % cap;
                    dqVal[(size_t) at] = target; dqIdx[(size_t) at] = sampleIdx; ++dqSize;
                    while (dqIdx[(size_t) dqHead] <= sampleIdx - win) { dqHead = (dqHead + 1) % cap; --dqSize; }
                    ++sampleIdx;
                }
                const float mn = dqVal[(size_t) dqHead];
                boxSum += (double) mn - (double) boxRing[(size_t) rPos];
                boxRing[(size_t) rPos] = mn;
                if (++recount >= 8192) { recount = 0; boxSum = 0; for (float v : boxRing) boxSum += v; }
                rPos = (rPos + 1) % win;
                const float avg = (float) (boxSum / win);
                rel = avg < rel ? avg : avg + (rel - avg) * relCoef;
                minG = std::min (minG, rel);

                for (int c = 0; c < numCh; ++c)
                {
                    auto& d = delay[(size_t) c];
                    const float y = d[(size_t) dPos];
                    d[(size_t) dPos] = data[c][i];
                    data[c][i] = juce::jlimit (-ceil, ceil, y * rel);
                }
                dPos = (dPos + 1) % look;
            }
            grDb = -gainToDb (minG, -60.0f);
        }

        float grDb = 0.0f;

    private:
        // crête estimée entre les échantillons (interpolation Catmull-Rom, 4 points)
        static float interPeak (std::array<float, 3>& h, float x) noexcept
        {
            const float p0 = h[0], p1 = h[1], p2 = h[2], p3 = x;
            h[0] = p1; h[1] = p2; h[2] = p3;
            float m = std::max (std::abs (p2), std::abs (p3));
            for (float t : { 0.25f, 0.5f, 0.75f })
            {
                const float v = 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t
                                        + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t * t * t);
                m = std::max (m, std::abs (v));
            }
            return m;
        }

        double sr = 48000.0;
        int look = 72, win = 73, dPos = 0, rPos = 0, recount = 0;
        std::array<std::vector<float>, 2> delay;
        std::array<std::array<float, 3>, 2> hist {};
        std::vector<float> minRing, boxRing, dqVal;
        std::vector<long long> dqIdx;
        int dqHead = 0, dqSize = 0;
        long long sampleIdx = 0;
        double boxSum = 0;
        float rel = 1.0f, relCoef = 0.999f, ceil = 1.0f, drive = 1.0f;
        bool softOnly = false;
    };
}
