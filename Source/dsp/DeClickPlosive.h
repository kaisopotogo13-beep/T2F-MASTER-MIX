#pragma once
#include "Common.h"

namespace t2f::dsp
{
    // Supprime les clics de bouche (interpolation sur les pics isolés) et les
    // plosives (P, B : souffle dans les graves) avec une bande basse dynamique.
    class DeClickPlosive
    {
    public:
        static constexpr int latency = 64;

        void prepare (double sampleRate, int /*maxBlock*/)
        {
            sr = sampleRate;
            for (auto& c : ch) { c.ring.assign (ringSize, 0.0f); c.lr.set (sr, 150.0); }
            reset();
        }

        void reset()
        {
            for (auto& c : ch)
            {
                std::fill (c.ring.begin(), c.ring.end(), 0.0f);
                c.lr.reset(); c.lowEnv.reset(); c.highEnv.reset(); c.gain = 1.0f;
                c.p1 = c.p2 = 0.0f; c.resAvg = 1.0e-3f; c.clickStart = -1; c.clickEnd = -1;
            }
            t = 0;
        }

        void setParams (bool enabled, float clickSens01, float plosiveSens01, float plosiveFreq)
        {
            on = enabled;
            clickThr = 14.0f - 10.0f * clickSens01;
            plosiveRatio = 7.0f - 5.0f * plosiveSens01;
            plosiveActive = plosiveSens01 > 0.001f;
            if (std::abs (plosiveFreq - lastPF) > 0.5f) { for (auto& c : ch) c.lr.retune (sr, plosiveFreq); lastPF = plosiveFreq; }
            for (auto& c : ch) { c.lowEnv.set (sr, 0.5f, 45.0f); c.highEnv.set (sr, 2.0f, 60.0f); }
            gA = timeCoef (sr, 0.4f); gR = timeCoef (sr, 50.0f);
        }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            float maxRed = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < numCh; ++c)
                {
                    auto& s = ch[(size_t) c];
                    float x = data[c][i];

                    // --- Plosives : réduction dynamique de la bande grave
                    if (on && plosiveActive)
                    {
                        float lo, hi;
                        s.lr.process (x, lo, hi);
                        const float le = s.lowEnv.process (std::abs (lo));
                        const float he = s.highEnv.process (std::abs (hi));
                        float target = 1.0f;
                        if (le > 0.01f)
                        {
                            const float ratio = le / (he + 1.0e-4f);
                            if (ratio > plosiveRatio) target = std::max (0.06f, plosiveRatio / ratio);
                        }
                        s.gain = target + (target < s.gain ? gA : gR) * (s.gain - target);
                        x = lo * s.gain + hi;
                        maxRed = std::max (maxRed, 1.0f - s.gain);
                    }

                    // --- Clics : détection par erreur de prédiction
                    const int pos = (int) (t & (ringSize - 1));
                    s.ring[(size_t) pos] = x;
                    if (on)
                    {
                        const float e = std::abs (x - (2.0f * s.p1 - s.p2));
                        if (e > clickThr * s.resAvg && std::abs (x) > 2.0e-3f && s.clickStart < 0)
                        {
                            s.clickStart = t - 2; s.clickEnd = t + 6;
                        }
                        else if (s.clickStart >= 0 && e > clickThr * s.resAvg && t <= s.clickEnd)
                        {
                            s.clickEnd = std::min (s.clickStart + 32, t + 6);
                        }
                        else
                        {
                            s.resAvg = 0.9985f * s.resAvg + 0.0015f * std::max (e, 1.0e-5f);
                        }

                        if (s.clickStart >= 0 && t >= s.clickEnd + 2)
                        {
                            repair (s);
                            ++clicksRepaired;
                            s.clickStart = s.clickEnd = -1;
                        }
                    }
                    s.p2 = s.p1; s.p1 = x;

                    data[c][i] = s.ring[(size_t) ((t - latency) & (ringSize - 1))];
                }
                ++t;
            }
            plosiveReduction = maxRed;
        }

        float plosiveReduction = 0.0f;
        int clicksRepaired = 0;

    private:
        static constexpr int ringSize = 256;

        struct Chan
        {
            std::vector<float> ring;
            LR4 lr;
            Envelope lowEnv, highEnv;
            float gain = 1.0f, p1 = 0, p2 = 0, resAvg = 1.0e-3f;
            long long clickStart = -1, clickEnd = -1;
        };

        void repair (Chan& s) noexcept
        {
            auto at = [&] (long long abs) -> float& { return s.ring[(size_t) (abs & (ringSize - 1))]; };
            const long long a = s.clickStart - 1, b = s.clickEnd + 1;
            const float y0 = at (a), y1 = at (b);
            const float span = (float) (b - a);
            const float m0 = (at (a) - at (a - 1)) * span;
            const float m1 = (at (b + 1) - at (b)) * span;
            for (long long k = a + 1; k < b; ++k)
            {
                const float u = (float) (k - a) / span, u2 = u * u, u3 = u2 * u;
                at (k) = (2 * u3 - 3 * u2 + 1) * y0 + (u3 - 2 * u2 + u) * m0
                       + (-2 * u3 + 3 * u2) * y1 + (u3 - u2) * m1;
            }
        }

        double sr = 48000.0;
        std::array<Chan, 2> ch;
        long long t = 0;
        bool on = true, plosiveActive = true;
        float clickThr = 8.0f, plosiveRatio = 4.0f, gA = 0, gR = 0, lastPF = -1.0f;
    };
}
