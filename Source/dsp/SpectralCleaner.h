#pragma once
#include "Common.h"

namespace t2f::dsp
{
    // Moteur spectral (STFT, recouvrement 75 %, fenêtres racine de Hann)
    //  - De-Reverb : estimation de la réverbération tardive (modèle de Lebart)
    //    puis soustraction spectrale lissée (sans « bruit musical »)
    //  - Resonance Remover : atténuation dynamique des pics qui dépassent
    //    l'enveloppe spectrale lissée, réglable en graves / médiums / aigus
    class SpectralCleaner
    {
    public:
        static constexpr int displayBands = 64;

        void prepare (double sampleRate)
        {
            sr = sampleRate;
            order = sr <= 50000.0 ? 10 : (sr <= 100000.0 ? 11 : 12);
            N = 1 << order; hop = N / 4; bins = N / 2 + 1;
            fft = std::make_unique<juce::dsp::FFT> (order);

            win.assign ((size_t) N, 0.0f);
            for (int i = 0; i < N; ++i)
                win[(size_t) i] = (float) std::sqrt (0.5 * (1.0 - std::cos (2.0 * pi * i / N)));
            olaScale = 0.5f; // somme des fenêtres de Hann à 75 % de recouvrement = 2

            freq.assign ((size_t) bins, 0.0f);
            for (int k = 0; k < bins; ++k) freq[(size_t) k] = (float) (k * sr / N);
            // bandes de l'affichage (40 Hz – 16 kHz, logarithmiques) calculées une fois ici : plus de pow() par trame
            for (int b = 0; b < displayBands; ++b)
            {
                const float f0 = 40.0f * std::pow (400.0f, (float) b / displayBands);
                const float f1 = 40.0f * std::pow (400.0f, (float) (b + 1) / displayBands);
                displayK0[(size_t) b] = juce::jlimit (0, bins - 1, (int) (f0 * N / sr));
                displayK1[(size_t) b] = juce::jlimit (displayK0[(size_t) b], bins - 1, (int) (f1 * N / sr));
            }

            // pondérations des zones graves / médiums / aigus (transitions douces en octaves)
            wLow.assign ((size_t) bins, 0.0f); wMid = wLow; wHigh = wLow;
            for (int k = 0; k < bins; ++k)
            {
                const float f = std::max (freq[(size_t) k], 1.0f);
                const float o = std::log2 (f);
                auto smoothStep = [] (float a, float b, float x) { const float t = juce::jlimit (0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3 - 2 * t); };
                const float upLow  = smoothStep (std::log2 (60.0f),  std::log2 (120.0f), o);
                const float lowMid = smoothStep (std::log2 (350.0f), std::log2 (700.0f), o);
                const float midHi  = smoothStep (std::log2 (2500.0f), std::log2 (5000.0f), o);
                const float top    = 1.0f - smoothStep (std::log2 (15000.0f), std::log2 (19000.0f), o);
                wLow[(size_t) k]  = upLow * (1.0f - lowMid);
                wMid[(size_t) k]  = lowMid * (1.0f - midHi);
                wHigh[(size_t) k] = midHi * top;
            }

            // largeur de l'enveloppe : ±1/3 d'octave, en nombre de bins
            halfWidth.assign ((size_t) bins, 1);
            for (int k = 0; k < bins; ++k)
                halfWidth[(size_t) k] = std::max (2, (int) std::round (k * (std::pow (2.0, 1.0 / 3.0) - 1.0)));

            const double frameRate = sr / hop;
            // retard de la réverbération tardive : ~50 ms
            lateDelay = std::max (1, (int) std::round (0.05 * frameRate));
            frameSec = (float) (hop / sr);

            for (auto& c : ch)
            {
                c.inBuf.assign ((size_t) N, 0.0f);
                c.outBuf.assign ((size_t) N, 0.0f);
                c.psmooth.assign ((size_t) bins, 0.0f);
                c.hist.assign ((size_t) (lateDelay + 1) * (size_t) bins, 0.0f);
                c.gDerev.assign ((size_t) bins, 1.0f);
                c.gRes.assign ((size_t) bins, 1.0f);
                c.lm.assign ((size_t) bins, -120.0f);
            }
            work.assign ((size_t) N * 2, 0.0f);
            env.assign ((size_t) bins, 0.0f);
            tmpG.assign ((size_t) bins, 1.0f);
            prefix.assign ((size_t) bins + 1, 0.0);
            reset();
        }

        void reset()
        {
            hopCount = 0;
            for (auto& c : ch)
            {
                std::fill (c.inBuf.begin(), c.inBuf.end(), 0.0f);
                std::fill (c.outBuf.begin(), c.outBuf.end(), 0.0f);
                std::fill (c.psmooth.begin(), c.psmooth.end(), 0.0f);
                std::fill (c.hist.begin(), c.hist.end(), 0.0f);
                std::fill (c.gDerev.begin(), c.gDerev.end(), 1.0f);
                std::fill (c.gRes.begin(), c.gRes.end(), 1.0f);
                std::fill (c.lm.begin(), c.lm.end(), -120.0f);
                c.histIdx = 0;
            }
            pos = 0;
            for (auto& d : resDisplay) d.store (0.0f);
        }

        int getLatency() const noexcept { return N; }

        void setParams (float derevAmount01, float derevDamping01,
                        float resLow01, float resMid01, float resHigh01)
        {
            derev = derevAmount01; damp = derevDamping01;
            rLow = resLow01; rMid = resMid01; rHigh = resHigh01;
        }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < numCh; ++c)
                {
                    auto& s = ch[(size_t) c];
                    const float x = data[c][i];
                    data[c][i] = s.outBuf[(size_t) pos];
                    s.outBuf[(size_t) pos] = 0.0f;
                    s.inBuf[(size_t) pos] = x;
                }
                if (++pos >= N) pos = 0;
                if (++hopCount >= hop)
                {
                    hopCount = 0;
                    for (int c = 0; c < numCh; ++c) processFrame (ch[(size_t) c], c == 0);
                }
            }
        }

        float derevReduction = 0.0f;   // réduction moyenne (0..1)
        float resReduction   = 0.0f;
        std::array<std::atomic<float>, displayBands> resDisplay {}; // réduction (dB) par bande, pour l'interface

    private:
        struct Chan
        {
            std::vector<float> inBuf, outBuf, psmooth, hist, gDerev, gRes, lm;
            int histIdx = 0;
        };

        void processFrame (Chan& s, bool first) noexcept
        {
            // fenêtre d'analyse sur les N derniers échantillons (tampon circulaire)
            for (int i = 0; i < N; ++i)
                work[(size_t) i] = s.inBuf[(size_t) ((pos + i) & (N - 1))] * win[(size_t) i];
            std::fill (work.begin() + N, work.end(), 0.0f);
            fft->performRealOnlyForwardTransform (work.data(), true);

            auto re = [&] (int k) -> float& { return work[(size_t) (2 * k)]; };
            auto im = [&] (int k) -> float& { return work[(size_t) (2 * k + 1)]; };

            // ---------- De-Reverb
            const bool derevOn = derev > 0.001f;
            // temps de réverbération supposé : 0.3 à 1.4 s selon le réglage
            const float t60 = 0.3f + 1.1f * derev;
            const float decay = std::exp (-13.8155f * (float) lateDelay * frameSec / t60);
            const float over = 0.25f + 0.9f * derev;                  // soustraction douce
            const float floorG = dbToGain (-2.0f - 10.0f * derev);    // plancher : jamais de « trou »
            const float aSm = std::exp (-frameSec / 0.012f);          // lissage de la puissance
            const float gRelease = std::exp (-frameSec / 0.15f);
            const float gAttack  = std::exp (-frameSec / 0.02f);
            float derevSum = 0.0f;

            float* histNow = &s.hist[(size_t) s.histIdx * (size_t) bins];
            const int oldIdx = (s.histIdx + 1) % (lateDelay + 1);
            const float* histOld = &s.hist[(size_t) oldIdx * (size_t) bins];

            for (int k = 0; k < bins; ++k)
            {
                const float p = re (k) * re (k) + im (k) * im (k);
                float& ps = s.psmooth[(size_t) k];
                ps = aSm * ps + (1.0f - aSm) * p;
                histNow[k] = ps;

                float g = 1.0f;
                if (derevOn)
                {
                    // amortissement : les aigus de la queue sont réduits davantage
                    // (plafonné : DAMP n'éteint pas l'air ni les consonnes au-dessus de 6 kHz)
                    const float tilt = 1.0f + damp * juce::jlimit (0.0f, 1.5f, freq[(size_t) k] / 6000.0f);
                    const float overT = std::min (over * tilt, 1.4f);
                    const float late = decay * histOld[k];
                    // dénominateur : la puissance instantanée OU lissée (la plus forte) → pas de creux sur une trame isolée
                    g = 1.0f - overT * late / (std::max (p, ps) + 1.0e-12f);
                    g = std::max (floorG, g);
                }
                env[(size_t) k] = g;   // gain brut (lissé ensuite en fréquence et dans le temps)
            }
            s.histIdx = (s.histIdx + 1) % (lateDelay + 1);
            // lissage en fréquence (5 bins) puis dans le temps : supprime le « bruit musical »
            for (int k = 0; k < bins; ++k)
            {
                float acc = 0.0f; int cnt = 0;
                for (int d = -2; d <= 2; ++d) { const int kk = k + d; if (kk >= 0 && kk < bins) { acc += env[(size_t) kk]; ++cnt; } }
                const float g = acc / (float) cnt;
                float& gd = s.gDerev[(size_t) k];
                gd = g + (g < gd ? gAttack : gRelease) * (gd - g);
                tmpG[(size_t) k] = gd;
            }

            // ---------- Resonance Remover
            const bool resOn = (rLow + rMid + rHigh) > 0.001f;
            const float rA = std::exp (-frameSec / 0.015f), rR = std::exp (-frameSec / 0.15f);
            float resSum = 0.0f;
            if (resOn)
            {
                const float lmA = std::exp (-frameSec / 0.01f);
                for (int k = 0; k < bins; ++k)
                {
                    const float p = re (k) * re (k) + im (k) * im (k);
                    const float l = powToDb (p, -140.0f);
                    float& lm = s.lm[(size_t) k];
                    lm = lmA * lm + (1.0f - lmA) * l;
                }
                prefix[0] = 0.0;
                for (int k = 0; k < bins; ++k) prefix[(size_t) k + 1] = prefix[(size_t) k] + s.lm[(size_t) k];
                for (int k = 0; k < bins; ++k)
                {
                    const int hw = halfWidth[(size_t) k];
                    const int a = std::max (0, k - hw), b = std::min (bins - 1, k + hw);
                    env[(size_t) k] = (float) ((prefix[(size_t) b + 1] - prefix[(size_t) a]) / (b - a + 1));
                }
            }
            for (int k = 0; k < bins; ++k)
            {
                float target = 1.0f;
                if (resOn)
                {
                    const float amt = rLow * wLow[(size_t) k] + rMid * wMid[(size_t) k] + rHigh * wHigh[(size_t) k];
                    const float excess = s.lm[(size_t) k] - env[(size_t) k] - 5.0f;
                    if (amt > 0.0f && excess > 0.0f && s.lm[(size_t) k] > -80.0f)
                        target = dbToGain (-std::min (7.0f * amt, excess * (0.25f + 0.35f * amt)));
                }
                float& gr = s.gRes[(size_t) k];
                gr = target + (target < gr ? rA : rR) * (gr - target);
            }
            for (int k = 0; k < bins; ++k)
            {
                // gain de résonance lissé entre bins voisins (pas d'effet « métallique »)
                const float gr = (s.gRes[(size_t) std::max (0, k - 1)] + 2.0f * s.gRes[(size_t) k] + s.gRes[(size_t) std::min (bins - 1, k + 1)]) * 0.25f;
                resSum += 1.0f - gr;
                const float g = tmpG[(size_t) k] * gr;
                derevSum += 1.0f - tmpG[(size_t) k];
                re (k) *= g; im (k) *= g;
            }

            if (first)
            {
                derevReduction = derevSum / (float) bins;
                resReduction = resSum / (float) bins;
                // affichage : réduction de résonance par bande logarithmique (40 Hz – 16 kHz)
                for (int b = 0; b < displayBands; ++b)
                {
                    const int k0 = displayK0[(size_t) b], k1 = displayK1[(size_t) b];
                    float mn = 1.0f;
                    for (int k = k0; k <= k1; ++k) mn = std::min (mn, s.gRes[(size_t) k]);
                    resDisplay[(size_t) b].store (-gainToDb (mn, -24.0f));
                }
            }

            fft->performRealOnlyInverseTransform (work.data());
            // synthèse : ajout-recouvrement dans le tampon de sortie
            for (int i = 0; i < N; ++i)
                s.outBuf[(size_t) ((pos + i) & (N - 1))] += work[(size_t) i] * win[(size_t) i] * olaScale;
        }

        double sr = 48000.0;
        int order = 10, N = 1024, hop = 256, bins = 513, pos = 0, hopCount = 0, lateDelay = 9;
        std::array<int, displayBands> displayK0 {}, displayK1 {};
        float frameSec = 0.005f;
        std::unique_ptr<juce::dsp::FFT> fft;
        std::vector<float> win, freq, wLow, wMid, wHigh, work, env, tmpG;
        std::vector<int> halfWidth;
        std::vector<double> prefix;
        std::array<Chan, 2> ch;
        float derev = 0, damp = 0.5f, rLow = 0, rMid = 0, rHigh = 0, olaScale = 1.0f;
    };
}
