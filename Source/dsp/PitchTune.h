#pragma once
#include "Common.h"

namespace t2f::dsp
{
    // Pitch & Tune : détection de la hauteur (YIN), correction vers la gamme
    // choisie et décalage des formants, par synthèse PSOLA synchrone à la
    // période (le timbre de la voix est préservé).
    class PitchTune
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            decim = std::max (1, (int) std::round (sr / 12000.0));
            srDec = sr / decim;
            for (auto& b : aa) b.reset();
            aa[0].lowpass (sr, 4200.0, 0.54119610); aa[1].lowpass (sr, 4200.0, 1.30656296);
            decCount = 0;

            tMax = (int) std::ceil (sr / 65.0);
            latency = 3 * tMax + 64;
            ringSize = 1;
            while (ringSize < latency * 4 + 4096) ringSize <<= 1;
            mask = ringSize - 1;
            for (auto& c : ch) { c.in.assign ((size_t) ringSize, 0.0f); c.acc.assign ((size_t) ringSize, 0.0f); }
            wsum.assign ((size_t) ringSize, 0.0f);

            detBuf.assign (detSize, 0.0f);
            detW = 0; detNew = 0;
            W = (int) (0.032 * srDec);
            maxLag = std::min (detSize / 2 - 2, (int) std::ceil (srDec / 65.0));
            minLag = std::max (2, (int) std::floor (srDec / 1050.0));
            yin.assign ((size_t) maxLag + 2, 0.0f);

            t = 0; nextSynth = 0.0; anaMark = 0.0;
            period = sr * 0.006; voiced = false; ratio = 1.0f; ratioTarget = 1.0f;
            activeSm.reset (sr, 0.03); activeSm.setCurrentAndTargetValue (0.0f);
            detectedHz = 0.0f; noteName = -1;
            level.set (sr, 5.0f, 100.0f);
        }

        int getLatency() const noexcept { return latency; }

        // remise à zéro sans allocation
        void reset() noexcept
        {
            for (auto& c : ch) { std::fill (c.in.begin(), c.in.end(), 0.0f); std::fill (c.acc.begin(), c.acc.end(), 0.0f); }
            std::fill (wsum.begin(), wsum.end(), 0.0f);
            std::fill (detBuf.begin(), detBuf.end(), 0.0f);
            for (auto& b : aa) b.reset();
            t = 0; detW = 0; detNew = 0; decCount = 0; curRead = 0; nextSynth = 0.0; anaMark = 0.0;
            voiced = false; ratio = ratioTarget = 1.0f; period = sr * 0.006;
        }

        // amount 0..1 (vitesse/force de correction), scaleIndex 0 = OFF, 1 = chromatique,
        // 2..13 majeures (C..B), 14..25 mineures ; formant en demi-tons
        void setParams (float amount01, int scaleIndex, float formantSemis, float f0Min, float f0Max)
        {
            amount = amount01; scale = scaleIndex; lowF = f0Min; highF = f0Max;
            step = std::pow (2.0f, juce::jlimit (-12.0f, 12.0f, formantSemis) / 12.0f);
            const bool tuneOn = scale > 0 && amount > 0.001f;
            const bool formOn = std::abs (formantSemis) > 0.01f;
            activeSm.setTargetValue (tuneOn || formOn ? 1.0f : 0.0f);
            tuning = tuneOn;
            // temps de correction : 300 ms (doux) à 1 ms (effet « robot »)
            const float ms = 1.0f + 300.0f * (1.0f - amount) * (1.0f - amount);
            ratioCoef = timeCoef (sr, ms);
        }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            for (int i = 0; i < n; ++i)
            {
                // --- entrée
                float mono = 0.0f;
                for (int c = 0; c < numCh; ++c) { ch[(size_t) c].in[(size_t) (t & mask)] = data[c][i]; mono += data[c][i]; }
                mono /= (float) numCh;
                lvl = level.process (std::abs (mono));
                feedDetector (mono);

                // --- lissage du rapport de correction
                ratio = ratioTarget + ratioCoef * (ratio - ratioTarget);

                const long long oRead = t - latency;
                curRead = oRead;
                const float act = activeSm.getNextValue();
                if (act > 0.0f || activeSm.isSmoothing())
                {
                    // placement des grains jusqu'à oRead + tMax
                    while (nextSynth <= (double) (oRead + tMax)) placeGrain (numCh);
                }
                else
                {
                    nextSynth = (double) oRead;
                    anaMark = nextSynth;
                }

                for (int c = 0; c < numCh; ++c)
                {
                    auto& s = ch[(size_t) c];
                    const size_t ix = (size_t) (oRead & mask);
                    const float dry = oRead >= 0 ? s.in[ix] : 0.0f;
                    float y = dry;
                    if (act > 0.0f)
                    {
                        const float ws = wsum[ix];
                        const float wet = ws > 1.0e-4f ? s.acc[ix] / ws : 0.0f;
                        y = dry + act * (wet - dry);
                    }
                    s.acc[ix] = 0.0f;
                    data[c][i] = y;
                }
                wsum[(size_t) (oRead & mask)] = 0.0f;
                ++t;
            }
        }

        float detectedHz = 0.0f;   // hauteur détectée (0 = non voisé)
        int noteName = -1;         // note cible (0 = C ... 11 = B), -1 si aucune
        float correctionCents = 0.0f;

    private:
        void feedDetector (float x) noexcept
        {
            const float y = aa[1].process (aa[0].process (x));
            if (++decCount < decim) return;
            decCount = 0;
            detBuf[(size_t) (detW & (detSize - 1))] = y;
            ++detW;
            if (++detNew >= 64) { detNew = 0; runYin(); }
        }

        void runYin() noexcept
        {
            if (detW < W + maxLag) return;
            const long long start = detW - W - maxLag;
            auto X = [&] (long long k) { return detBuf[(size_t) (k & (detSize - 1))]; };

            float energy = 0.0f;
            for (int j = 0; j < W; ++j) { const float v = X (start + j); energy += v * v; }
            const bool loud = lvl > 0.003f && energy > 1.0e-6f * W;

            yin[0] = 1.0f;
            float running = 0.0f;
            for (int tau = 1; tau <= maxLag; ++tau)
            {
                float d = 0.0f;
                for (int j = 0; j < W; ++j) { const float e = X (start + j) - X (start + j + tau); d += e * e; }
                running += d;
                yin[(size_t) tau] = running > 0.0f ? d * (float) tau / running : 1.0f;
            }
            const int lo = std::max (minLag, (int) std::floor (srDec / std::max (60.0f, highF * 1.1f)));
            const int hi = std::min (maxLag - 1, (int) std::ceil (srDec / std::max (55.0f, lowF * 0.85f)));
            int best = -1;
            for (int tau = lo; tau <= hi; ++tau)
            {
                if (yin[(size_t) tau] < 0.15f)
                {
                    while (tau + 1 <= hi && yin[(size_t) tau + 1] < yin[(size_t) tau]) ++tau;
                    best = tau; break;
                }
            }
            if (best < 0 || ! loud)
            {
                voiced = false; detectedHz = 0.0f; noteName = -1;
                ratioTarget = 1.0f; correctionCents = 0.0f;
                period = sr * 0.006;
                return;
            }
            // interpolation parabolique
            const float a = yin[(size_t) best - 1], b = yin[(size_t) best], c = yin[(size_t) best + 1];
            const float den = a - 2.0f * b + c;
            const float frac = std::abs (den) > 1.0e-9f ? 0.5f * (a - c) / den : 0.0f;
            const float tauF = (float) best + juce::jlimit (-0.5f, 0.5f, frac);
            const float f = (float) srDec / tauF;
            voiced = true;
            detectedHz = f;
            period = sr / f;

            if (! tuning) { ratioTarget = 1.0f; noteName = -1; correctionCents = 0.0f; return; }
            const float midi = 69.0f + 12.0f * std::log2 (f / 440.0f);
            const float target = quantize (midi);
            noteName = ((int) std::round (target) % 12 + 12) % 12;
            correctionCents = (target - midi) * 100.0f;
            ratioTarget = std::pow (2.0f, (target - midi) / 12.0f);
        }

        float quantize (float midi) const noexcept
        {
            if (scale <= 1) return std::round (midi);
            static constexpr int major[7] = { 0, 2, 4, 5, 7, 9, 11 };
            static constexpr int minor[7] = { 0, 2, 3, 5, 7, 8, 10 };
            const bool isMinor = scale >= 14;
            const int root = isMinor ? scale - 14 : scale - 2;
            const int* sc = isMinor ? minor : major;
            float best = midi; float bestD = 1.0e9f;
            const int base = (int) std::floor (midi) - 12;
            for (int k = base; k <= base + 24; ++k)
            {
                const int pc = ((k - root) % 12 + 12) % 12;
                bool in = false;
                for (int j = 0; j < 7; ++j) in |= (sc[j] == pc);
                if (! in) continue;
                const float d = std::abs ((float) k - midi);
                if (d < bestD) { bestD = d; best = (float) k; }
            }
            return best;
        }

        void placeGrain (int numCh) noexcept
        {
            const double T = juce::jlimit (sr / 1100.0, (double) tMax, period);
            const double s = nextSynth;
            // marque d'analyse synchrone à la période, la plus proche de s
            if (voiced)
            {
                if (std::abs (anaMark - s) > 2.0 * T) anaMark = s;
                while (anaMark + 0.5 * T < s) anaMark += T;
                while (anaMark - 0.5 * T > s) anaMark -= T;
            }
            else anaMark = s;

            const double L = T;
            const float st = step;
            const long long o0 = (long long) std::ceil (s - L), o1 = (long long) std::floor (s + L);
            for (long long o = std::max (o0, curRead); o <= o1; ++o)   // jamais dans le passé déjà lu
            {
                const double j = (double) o - s;                       // décalage réel (fractionnaire)
                const float w = (float) (0.5 + 0.5 * std::cos (pi * j / L));
                if (w <= 0.0f) continue;
                const double p = anaMark + j * st;
                const long long ip = (long long) std::floor (p);
                const float fr = (float) (p - (double) ip);
                const size_t oi = (size_t) (o & mask);
                wsum[oi] += w;
                for (int c = 0; c < numCh; ++c)
                {
                    const auto& in = ch[(size_t) c].in;
                    auto at = [&] (long long k) { return in[(size_t) (k & mask)]; };
                    const float y0 = at (ip - 1), y1 = at (ip), y2 = at (ip + 1), y3 = at (ip + 2);
                    const float c1 = 0.5f * (y2 - y0);
                    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
                    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                    ch[(size_t) c].acc[oi] += w * (((c3 * fr + c2) * fr + c1) * fr + y1);
                }
            }
            const double r = voiced ? juce::jlimit (0.5, 2.0, (double) ratio) : 1.0;
            nextSynth += T / r;
        }

        struct Chan { std::vector<float> in, acc; };
        std::array<Chan, 2> ch;
        std::vector<float> wsum, detBuf, yin;
        Biquad aa[2];
        Envelope level;
        juce::SmoothedValue<float> activeSm;
        static constexpr int detSize = 4096;
        double sr = 48000.0, srDec = 12000.0, nextSynth = 0, anaMark = 0, period = 300;
        long long t = 0, detW = 0, curRead = 0;
        int decim = 4, decCount = 0, detNew = 0, W = 384, maxLag = 185, minLag = 12;
        int tMax = 740, latency = 2300, ringSize = 16384, mask = 16383, scale = 0;
        float amount = 0, step = 1.0f, ratio = 1.0f, ratioTarget = 1.0f, ratioCoef = 0.99f, lowF = 70, highF = 1000, lvl = 0;
        bool voiced = false, tuning = false;
    };
}
