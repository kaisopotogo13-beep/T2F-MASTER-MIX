#pragma once
#include "Common.h"

namespace t2f::dsp
{
    // De-click & plosives, transparent quand il n'y a rien à corriger :
    //  - séparation complémentaire (grave + reste = signal exact, aucune coloration)
    //  - clics : impulsions très courtes dans les aigus (rapport enveloppe rapide /
    //    enveloppe lente), réparées en atténuant seulement les aigus sur ~2,5 ms
    //  - plosives (P, B) : brusque montée des graves, atténuées seulement à ce moment-là
    class DeClickPlosive
    {
    public:
        void prepare (double sampleRate, int /*maxBlock*/)
        {
            sr = sampleRate;
            latency = std::max (32, (int) std::round (sr * 0.003));
            ringSize = 1;
            while (ringSize < latency * 4 + 64) ringSize <<= 1;
            pre = (int) std::round (sr * 0.001);
            post = (int) std::round (sr * 0.0015);
            for (auto& c : ch)
            {
                c.low.assign ((size_t) ringSize, 0.0f);
                c.high.assign ((size_t) ringSize, 0.0f);
                c.clickGain.assign ((size_t) ringSize, 1.0f);
                c.split.lowpass (sr, 2500.0, 0.7071);
                c.lp.lowpass (sr, 150.0, 0.7071);
                c.plDelayed.lowpass (sr, 150.0, 0.7071);
            }
            fastHi.set (sr, 0.05f, 0.4f);
            slowHi.set (sr, 6.0f, 25.0f);
            fastLo.set (sr, 1.0f, 30.0f);
            slowLo.set (sr, 40.0f, 120.0f);
            hiEnvForPlosive.set (sr, 2.0f, 60.0f);
            lastPF = -1.0f;
            reset();
        }

        void reset()
        {
            for (auto& c : ch)
            {
                std::fill (c.low.begin(), c.low.end(), 0.0f);
                std::fill (c.high.begin(), c.high.end(), 0.0f);
                std::fill (c.clickGain.begin(), c.clickGain.end(), 1.0f);
                c.split.reset(); c.lp.reset(); c.plDelayed.reset();
            }
            gainRing.fill (1.0f);
            fastHi.reset(); slowHi.reset(); fastLo.reset(); slowLo.reset(); hiEnvForPlosive.reset();
            t = 0; plosiveGain = 1.0f; holdUntil = -1;
        }

        int getLatency() const noexcept { return latency; }

        void setParams (bool enabled, float clickSens01, float plosiveSens01, float plosiveFreq)
        {
            on = enabled;
            clickOn = clickSens01 > 0.001f;
            plosiveOn = plosiveSens01 > 0.001f;
            // seuil des clics : 26 dB (prudent) à 14 dB (sensible) au-dessus du niveau des aigus
            clickRatio = dbToGain (26.0f - 12.0f * clickSens01);
            // plosives : montée soudaine des graves (6 à 12 dB) qui dominent les aigus
            onsetRatio = dbToGain (12.0f - 6.0f * plosiveSens01);
            dominance = dbToGain (18.0f - 8.0f * plosiveSens01);
            maxPlosiveCut = dbToGain (-4.0f - 8.0f * plosiveSens01);
            if (std::abs (plosiveFreq - lastPF) > 0.5f)
            {
                lastPF = plosiveFreq;
                for (auto& c : ch) { Biquad b; b.lowpass (sr, plosiveFreq, 0.7071);
                    for (auto* d : { &c.lp, &c.plDelayed }) { d->b0 = b.b0; d->b1 = b.b1; d->b2 = b.b2; d->a1 = b.a1; d->a2 = b.a2; } }
            }
            gA = timeCoef (sr, 2.0f); gR = timeCoef (sr, 60.0f);
        }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            float maxRed = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const int w = (int) (t & (ringSize - 1));
                float hiPk = 0.0f, loPk = 0.0f;
                for (int c = 0; c < numCh; ++c)
                {
                    auto& s = ch[(size_t) c];
                    const float x = data[c][i];
                    const float lo = s.split.process (x);
                    const float hi = x - lo;                   // reconstruction exacte : lo + hi = x
                    s.low[(size_t) w] = lo;
                    s.high[(size_t) w] = hi;
                    s.clickGain[(size_t) w] = 1.0f;
                    hiPk = std::max (hiPk, std::abs (hi));
                    const float pl = s.lp.process (x);
                    loPk = std::max (loPk, std::abs (pl));
                }

                if (on && clickOn)
                {
                    const float f = fastHi.process (hiPk), sl = slowHi.process (hiPk);
                    if (f > clickRatio * (sl + 1.0e-5f) && f > 2.0e-3f && t > holdUntil)
                    {
                        // atténuation des aigus autour de l'impulsion (fenêtre en cosinus)
                        const int len = pre + post;
                        for (int k = 0; k < len; ++k)
                        {
                            const float u = (float) k / (float) (len - 1);
                            const float g = 1.0f - 0.92f * (float) std::sin (pi * u);
                            const int idx = (int) ((t - pre + k) & (ringSize - 1));
                            for (int c = 0; c < numCh; ++c)
                            {
                                auto& v = ch[(size_t) c].clickGain[(size_t) idx];
                                v = std::min (v, g);
                            }
                        }
                        holdUntil = t + post;
                        ++clicksRepaired;
                    }
                }

                // plosives
                float target = 1.0f;
                if (on && plosiveOn)
                {
                    const float fl = fastLo.process (loPk), sl = slowLo.process (loPk);
                    const float he = hiEnvForPlosive.process (hiPk);
                    if (fl > 0.02f && fl > onsetRatio * sl && fl > dominance * (he + 1.0e-4f))
                        target = std::max (maxPlosiveCut, (onsetRatio * sl) / fl);
                }
                plosiveGain = target + (target < plosiveGain ? gA : gR) * (plosiveGain - target);
                maxRed = std::max (maxRed, 1.0f - plosiveGain);

                // sortie retardée : grave (avec réduction des plosives) + aigus (avec réparation des clics)
                const int r = (int) ((t - latency) & (ringSize - 1));
                const float pg = gainRing[(size_t) ((t - latency) & 4095)];
                for (int c = 0; c < numCh; ++c)
                {
                    auto& s = ch[(size_t) c];
                    const float lo = s.low[(size_t) r], hi = s.high[(size_t) r];
                    float y = lo + hi * s.clickGain[(size_t) r];
                    // seule la bande très grave est atténuée, avec le même retard que le signal
                    const float bass = s.plDelayed.process (y);
                    y = y - bass + bass * pg;
                    data[c][i] = y;
                }
                gainRing[(size_t) (t & 4095)] = plosiveGain;
                ++t;
            }
            plosiveReduction = maxRed;
        }

        float plosiveReduction = 0.0f;
        int clicksRepaired = 0;

    private:
        struct Chan
        {
            std::vector<float> low, high, clickGain;
            Biquad split, lp, plDelayed;
        };

        double sr = 48000.0;
        int latency = 144, ringSize = 1024, pre = 48, post = 72;
        long long t = 0, holdUntil = -1;
        std::array<Chan, 2> ch;
        std::array<float, 4096> gainRing {};
        Envelope fastHi, slowHi, fastLo, slowLo, hiEnvForPlosive;
        bool on = true, clickOn = true, plosiveOn = true;
        float clickRatio = 10.0f, onsetRatio = 2.0f, dominance = 4.0f, maxPlosiveCut = 0.3f;
        float plosiveGain = 1.0f, gA = 0.0f, gR = 0.0f, lastPF = -1.0f;
    };
}
