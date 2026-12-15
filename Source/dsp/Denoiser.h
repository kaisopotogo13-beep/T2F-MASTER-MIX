#pragma once
#include "Common.h"
#include <memory>
#include "CDSPResampler.h"
#include "rnnoise.h"

namespace t2f::dsp
{
    // Débruitage par réseau de neurones (RNNoise, 48 kHz, trames de 480).
    // À d'autres fréquences d'échantillonnage, le signal est converti en 48 kHz
    // puis reconverti (r8brain, qualité 24 bits). La latence est mesurée
    // précisément à la préparation et reste constante.
    class NeuralDenoiser
    {
    public:
        static constexpr int frame = 480;

        ~NeuralDenoiser() { release(); }

        void prepare (double sampleRate, int maxBlock)
        {
            release();
            sr = sampleRate;
            needRs = std::abs (sr - 48000.0) > 0.5;
            maxIn = std::max (1, maxBlock);

            for (auto& c : ch)
            {
                c.state = rnnoise_create (nullptr);
                if (needRs)
                {
                    // filtres à phase minimale : latence faible, qualité 24 bits (atténuation 140 dB)
                    c.inRs  = std::make_unique<r8b::CDSPResampler> (sr, 48000.0, maxIn, 6.0, 140.0, r8b::fprMinPhase);
                    c.outRs = std::make_unique<r8b::CDSPResampler> (48000.0, sr, frame, 6.0, 140.0, r8b::fprMinPhase);
                }
                c.inD.assign ((size_t) maxIn, 0.0);
                c.fifo.assign (fifoSize, 0.0f);
            }

            // 1) Préremplissage minimal pour ne jamais manquer d'échantillons
            //    (simulation échantillon par échantillon : cas le plus défavorable)
            prefill = 0;
            {
                resetState (0);
                long long produced = 0, consumed = 0;
                int worst = 0;
                const int total = (int) (sr * 0.6);
                float x = 0.0f;
                for (int t = 0; t < total; ++t)
                {
                    produced += pushSamples (ch[0], &x, 1);
                    ++consumed;
                    worst = std::max (worst, (int) (consumed - produced));
                }
                prefill = worst + 2;
            }

            // 2) Mesure de la latence réelle avec une impulsion
            latency = prefill;
            {
                resetState (prefill);
                rnnoise_t2f_set (ch[0].state, 0.0f, 1.0f);
                const int total = prefill + (int) (sr * 0.1) + 4096;
                std::vector<float> buf ((size_t) total, 0.0f);
                const int impulseAt = 64;
                buf[(size_t) impulseAt] = 0.5f;
                float best = 0.0f; int bestIdx = 0;
                for (int t = 0; t < total; ++t)
                {
                    float* p = &buf[(size_t) t];
                    pushSamples (ch[0], p, 1);
                    popSamples (ch[0], p, 1);
                    if (std::abs (*p) > best) { best = std::abs (*p); bestIdx = t; }
                }
                latency = bestIdx - impulseAt;
            }

            for (auto& c : ch) { (void) c; }
            resetState (prefill);
        }

        void reset() { resetState (prefill); }

        // remise à zéro sans allocation (utilisable dans le fil audio)
        void softReset() noexcept
        {
            for (auto& c : ch)
            {
                if (c.inRs)  c.inRs->clear();
                if (c.outRs) c.outRs->clear();
                c.fill = 0;
                std::fill (c.fifo.begin(), c.fifo.end(), 0.0f);
                c.r = 0; c.w = (size_t) prefill;
            }
        }

        int getLatency() const noexcept { return latency; }

        // amount 0..1, heavy = débruitage renforcé
        void setParams (float amount01, bool heavy)
        {
            strength = juce::jlimit (0.0f, 1.0f, amount01);
            exponent = heavy ? 2.0f : 1.0f;
            for (auto& c : ch) if (c.state != nullptr) rnnoise_t2f_set (c.state, strength, exponent);
        }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            float vadSum = 0.0f, redSum = 0.0f;
            for (int c = 0; c < numCh; ++c)
            {
                auto& s = ch[(size_t) c];
                // découpe en morceaux de taille maxIn au plus
                for (int off = 0; off < n; off += maxIn)
                {
                    const int len = std::min (maxIn, n - off);
                    pushSamples (s, data[c] + off, len);
                    popSamples (s, data[c] + off, len);
                }
                vadSum += s.lastVad;
                redSum += s.lastRed;
            }
            if (numCh > 0) { vad = vadSum / (float) numCh; reduction = redSum / (float) numCh; }
        }

        float vad = 0.0f;        // probabilité de voix (0..1)
        float reduction = 0.0f;  // part de signal retiré (0..1)

    private:
        static constexpr size_t fifoSize = 1 << 15;

        struct Chan
        {
            DenoiseState* state = nullptr;
            std::unique_ptr<r8b::CDSPResampler> inRs, outRs;
            std::vector<double> inD;
            float in48[frame] {}, out48[frame] {};
            double outD[frame] {};
            int fill = 0;
            std::vector<float> fifo;
            size_t w = 0, r = 0;
            float lastVad = 0.0f, lastRed = 0.0f;
        };

        void release()
        {
            for (auto& c : ch)
            {
                if (c.state != nullptr) rnnoise_destroy (c.state);
                c.state = nullptr;
                c.inRs.reset(); c.outRs.reset();
            }
        }

        void resetState (int pre)
        {
            for (auto& c : ch)
            {
                if (c.state != nullptr)
                {
                    rnnoise_destroy (c.state);
                    c.state = rnnoise_create (nullptr);
                    rnnoise_t2f_set (c.state, strength, exponent);
                }
                if (c.inRs)  c.inRs->clear();
                if (c.outRs) c.outRs->clear();
                c.fill = 0;
                std::fill (c.fifo.begin(), c.fifo.end(), 0.0f);
                c.r = 0;
                c.w = (size_t) std::max (0, pre);
                c.lastVad = c.lastRed = 0.0f;
            }
        }

        // Pousse des échantillons ; retourne le nombre d'échantillons produits en sortie
        int pushSamples (Chan& s, const float* x, int len) noexcept
        {
            int produced = 0;
            if (! needRs)
            {
                for (int i = 0; i < len; ++i) produced += feed48 (s, x[i]);
                return produced;
            }
            for (int i = 0; i < len; ++i) s.inD[(size_t) i] = (double) x[i];
            double* op = nullptr;
            const int m = s.inRs->process (s.inD.data(), len, op);
            for (int i = 0; i < m; ++i) produced += feed48 (s, (float) op[i]);
            return produced;
        }

        int feed48 (Chan& s, float v) noexcept
        {
            s.in48[s.fill++] = v * 32768.0f;
            if (s.fill < frame) return 0;
            s.fill = 0;
            s.lastVad = rnnoise_process_frame (s.state, s.out48, s.in48);
            s.lastRed = rnnoise_t2f_reduction (s.state);
            constexpr float inv = 1.0f / 32768.0f;
            if (! needRs)
            {
                for (int i = 0; i < frame; ++i) writeFifo (s, s.out48[i] * inv);
                return frame;
            }
            for (int i = 0; i < frame; ++i) s.outD[i] = (double) (s.out48[i] * inv);
            double* op = nullptr;
            const int m = s.outRs->process (s.outD, frame, op);
            for (int i = 0; i < m; ++i) writeFifo (s, (float) op[i]);
            return m;
        }

        void writeFifo (Chan& s, float v) noexcept
        {
            s.fifo[s.w & (fifoSize - 1)] = v;
            ++s.w;
        }

        void popSamples (Chan& s, float* out, int len) noexcept
        {
            for (int i = 0; i < len; ++i)
            {
                if (s.r < s.w) { out[i] = s.fifo[s.r & (fifoSize - 1)]; ++s.r; }
                else out[i] = 0.0f; // ne devrait jamais arriver (préremplissage)
            }
        }

        double sr = 48000.0;
        bool needRs = false;
        int maxIn = 512, prefill = 0, latency = 0;
        float strength = 0.6f, exponent = 1.0f;
        std::array<Chan, 2> ch;
    };
}
