#pragma once
#include "Common.h"
#include <random>

namespace t2f::dsp
{
    // =========================================================================
    // Effet RADIO sur la voix : radio, téléphone, mégaphone, talkie-walkie.
    // - distorsions calculées en ADAA (anti-repliement sans latence) : pas de grésillement numérique
    // - volume compensé en continu : basculer l'effet ne fait ni trou ni saut de niveau
    // - activation douce (25 ms) : l'automation ON/OFF ne claque jamais
    // =========================================================================
    class RadioFx
    {
    public:
        enum Type { radio = 0, telephone, megaphone, talkie };

        void prepare (double sampleRate)
        {
            sr = sampleRate;
            onSm.reset (sr, 0.025); onSm.setCurrentAndTargetValue (0.0f);
            mixSm.reset (sr, 0.05); mixSm.setCurrentAndTargetValue (1.0f);
            inEnv.set (sr, 300.0f, 300.0f); outEnv.set (sr, 300.0f, 300.0f);
            voice.set (sr, 5.0f, 120.0f); slowV.set (sr, 50.0f, 1500.0f);
            holdN = std::max (1, (int) std::round (sr / 8000.0));
            configure();
            reset();
        }

        void reset()
        {
            for (auto& f : pre) f.reset();
            for (auto& f : post) f.reset();
            for (auto& f : noiseBp) f.reset();
            x1 = F0 (0.0f); xPrev = 0.0f; hold = 0.0f; holdCount = 0;
            inEnv.reset (1.0e-6f); outEnv.reset (1.0e-6f); makeup = 1.0f;
            voice.reset(); slowV.reset(); micOpen = false; burst = 0; burstLen = 1;
        }

        void setParams (bool on, int t, float mix01, float drive01, float noise01)
        {
            onSm.setTargetValue (on ? 1.0f : 0.0f);
            mixSm.setTargetValue (juce::jlimit (0.0f, 1.0f, mix01));
            drive = juce::jlimit (0.0f, 1.0f, drive01);
            noise = juce::jlimit (0.0f, 1.0f, noise01);
            if (t != type) { type = juce::jlimit (0, 3, t); configure(); }
        }

        bool isActive() const noexcept { return onSm.getTargetValue() > 0.0f || onSm.isSmoothing(); }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            if (! isActive()) { for (int i = 0; i < n; ++i) track (0.5f * (data[0][i] + data[numCh - 1][i])); return; }
            const float k = 1.0f + drive * kDrive;
            const float makeLimit = dbToGain (14.0f);
            for (int i = 0; i < n; ++i)
            {
                const float l = data[0][i], r = data[numCh - 1][i];
                const float in = 0.5f * (l + r);
                track (in);

                // ---- couleur du poste
                float x = in;
                for (int s = 0; s < nPre; ++s) x = pre[(size_t) s].process (x);
                x = shape (x * k) / std::sqrt (k);
                if (type == telephone)
                {
                    // codage téléphonique : compression µ-law 8 bits, échantillonné à 8 kHz
                    if (++holdCount >= holdN) { holdCount = 0; hold = muLaw (x); }
                    x = hold;
                }
                for (int s = 0; s < nPost; ++s) x = post[(size_t) s].process (x);

                // ---- bruits du poste (talkie : souffle micro ouvert + « kssht » à la coupure ; radio : léger souffle)
                x += noiseSample();

                // ---- volume compensé (seulement quand la voix est là)
                const float ie = inEnv.process (in * in), oe = outEnv.process (x * x);
                if (ie > 1.0e-7f && oe > 1.0e-9f)
                {
                    const float target = juce::jlimit (0.25f, makeLimit, std::sqrt (ie / oe));
                    makeup += 0.0005f * (target - makeup);
                }
                x *= makeup;
                if (! std::isfinite (x)) { reset(); x = 0.0f; }

                const float g = onSm.getNextValue() * mixSm.getNextValue();
                data[0][i] = l + g * (x - l);
                if (numCh > 1) data[1][i] = r + g * (x - r);
            }
        }

    private:
        void configure()
        {
            nPre = nPost = 0;
            auto P = [&] (int idx) -> Biquad& { return pre[(size_t) idx]; };
            auto Q = [&] (int idx) -> Biquad& { return post[(size_t) idx]; };
            switch (type)
            {
                case radio:       // vieux poste : bande 250 Hz – 4,5 kHz, médium chaud, saturation douce
                    P (0).highpass (sr, 250, 0.7071); P (1).lowpass (sr, 4500, 0.7071); P (2).peak (sr, 1200, 0.8, 3.0); nPre = 3;
                    Q (0).highpass (sr, 200, 0.7071); Q (1).lowpass (sr, 5000, 0.7071); nPost = 2;
                    kDrive = 6.0f; hard = false; break;
                case telephone:   // ligne téléphonique : 380 Hz – 3,3 kHz, pentes raides
                    P (0).highpass (sr, 380, 0.54); P (1).highpass (sr, 380, 1.31); P (2).lowpass (sr, 3300, 0.54); P (3).lowpass (sr, 3300, 1.31); nPre = 4;
                    Q (0).highpass (sr, 350, 0.54); Q (1).highpass (sr, 350, 1.31); Q (2).lowpass (sr, 3400, 0.54); Q (3).lowpass (sr, 3400, 1.31);
                    Q (4).peak (sr, 1800, 1.2, 2.5); nPost = 5;
                    kDrive = 2.0f; hard = false; break;
                case megaphone:   // pavillon : résonances 1,6 et 3,1 kHz, distorsion dure
                    P (0).highpass (sr, 500, 0.7071); P (1).lowpass (sr, 5000, 0.7071); P (2).peak (sr, 1600, 2.5, 8.0); P (3).peak (sr, 3100, 3.0, 4.0); nPre = 4;
                    Q (0).highpass (sr, 450, 0.54); Q (1).highpass (sr, 450, 1.31); Q (2).lowpass (sr, 4500, 0.54); Q (3).lowpass (sr, 4500, 1.31); nPost = 4;
                    kDrive = 18.0f; hard = true; break;
                default:          // talkie-walkie : bande étroite 600 Hz – 2,8 kHz, écrêtage
                    P (0).highpass (sr, 600, 0.54); P (1).highpass (sr, 600, 1.31); P (2).lowpass (sr, 2800, 0.54); P (3).lowpass (sr, 2800, 1.31); nPre = 4;
                    Q (0).highpass (sr, 550, 0.54); Q (1).highpass (sr, 550, 1.31); Q (2).lowpass (sr, 3000, 0.54); Q (3).lowpass (sr, 3000, 1.31); nPost = 4;
                    kDrive = 24.0f; hard = true; break;
            }
            noiseBp[0].highpass (sr, type == talkie ? 800 : 400, 0.7071);
            noiseBp[1].lowpass (sr, type == talkie ? 4000 : 4500, 0.7071);
            x1 = F0 (xPrev);
        }

        // ---- distorsion anti-repliement du 1er ordre (ADAA)
        // douce : 0,7·tanh + 0,3·x pour la radio et le téléphone ; dure : écrêtage net pour le mégaphone et le talkie
        float f (float x) const noexcept { return hard ? juce::jlimit (-1.0f, 1.0f, x) : 0.7f * std::tanh (x) + 0.3f * x; }
        float F0 (float x) const noexcept
        {
            if (hard) { const float a = std::abs (x); return a <= 1.0f ? 0.5f * x * x : a - 0.5f; }
            const float a = std::abs (x);
            const float lc = a > 15.0f ? a - 0.69314718f : std::log (std::cosh (x));
            return 0.7f * lc + 0.15f * x * x;
        }
        float shape (float x) noexcept
        {
            const float Fx = F0 (x), d = x - xPrev;
            const float y = std::abs (d) > 1.0e-5f ? (Fx - x1) / d : f (0.5f * (x + xPrev));
            xPrev = x; x1 = Fx;
            return y;
        }

        static float muLaw (float x) noexcept
        {
            constexpr float mu = 255.0f;
            x = juce::jlimit (-1.0f, 1.0f, x);
            float c = std::copysign (std::log1p (mu * std::abs (x)) / std::log1p (mu), x);
            c = std::round (c * 127.0f) / 127.0f;
            return std::copysign ((std::pow (1.0f + mu, std::abs (c)) - 1.0f) / mu, c);
        }

        void track (float in) noexcept
        {
            const float v = voice.process (std::abs (in));
            const float s = slowV.process (v);
            const bool open = v > std::max (0.0005f, s * 0.25f);
            if (micOpen && ! open && type == talkie && noise > 0.0f) { burst = burstLen = (int) (sr * 0.09); }
            micOpen = open;
            lastLevel = s;
        }

        float noiseSample() noexcept
        {
            if (noise <= 0.0f || type == telephone) return 0.0f;
            float w = dist (rng);
            w = noiseBp[1].process (noiseBp[0].process (w));
            const float ref = std::max (lastLevel, 1.0e-4f);
            float g = 0.0f;
            if (type == talkie)
            {
                if (micOpen) g = ref * 0.05f * noise;
                if (burst > 0) { const float e = (float) burst / (float) burstLen; g += ref * 1.2f * noise * e * e; --burst; }
            }
            else g = micOpen ? ref * 0.02f * noise : 0.0f;
            return w * g;
        }

        double sr = 48000.0;
        int type = 0, nPre = 0, nPost = 0, holdN = 6, holdCount = 0;
        float drive = 0.5f, noise = 0.3f, kDrive = 6.0f, makeup = 1.0f, hold = 0.0f;
        bool hard = false, micOpen = false;
        int burst = 0, burstLen = 1;
        float xPrev = 0.0f, x1 = 0.0f, lastLevel = 0.0f;
        std::array<Biquad, 4> pre;
        std::array<Biquad, 5> post;
        std::array<Biquad, 2> noiseBp;
        Envelope inEnv, outEnv, voice, slowV;
        juce::SmoothedValue<float> onSm, mixSm;
        std::minstd_rand rng { 20261218u };
        std::uniform_real_distribution<float> dist { -1.0f, 1.0f };
    };
}
