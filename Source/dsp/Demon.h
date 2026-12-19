#pragma once
#include "Common.h"

namespace t2f::dsp
{
    // =========================================================================
    // DEMON : voix grave (pitch-shift -12 demi-tons par défaut, réglable), formant sombre, légère saturation.
    // Décaleur de hauteur granulaire à deux têtes de lecture croisées (fenêtres de Hann) : aucune latence,
    // aucune allocation dans le traitement. Activation douce (25 ms) pour l'automation / la piste FX.
    // =========================================================================
    class DemonFx
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            size = 1; while (size < (int) (sr * 0.25)) size <<= 1;
            mask = size - 1;
            for (auto& b : buf) b.assign ((size_t) size, 0.0f);
            win = std::max (256, (int) (sr * 0.045));   // grain de 45 ms
            onSm.reset (sr, 0.025); onSm.setCurrentAndTargetValue (0.0f);
            mixSm.reset (sr, 0.05); mixSm.setCurrentAndTargetValue (1.0f);
            inEnv.set (sr, 300.0f, 300.0f); outEnv.set (sr, 300.0f, 300.0f);
            configure();
            reset();
        }
        void reset()
        {
            for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
            w = 0; phase = 0.0;
            for (auto& ch : tone) for (auto& f : ch) f.reset();
            inEnv.reset (1.0e-6f); outEnv.reset (1.0e-6f); makeup = 1.0f;
        }
        void setParams (bool on, float semis, float mix01, float drive01)
        {
            onSm.setTargetValue (on ? 1.0f : 0.0f);
            mixSm.setTargetValue (juce::jlimit (0.0f, 1.0f, mix01));
            ratio = std::pow (2.0f, juce::jlimit (-24.0f, 0.0f, semis) / 12.0f);
            drive = juce::jlimit (0.0f, 1.0f, drive01);
        }
        bool isActive() const noexcept { return onSm.getTargetValue() > 0.0f || onSm.isSmoothing(); }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < 2; ++c) buf[(size_t) c][(size_t) w] = data[std::min (c, numCh - 1)][i];
                if (! isActive()) { w = (w + 1) & mask; continue; }

                // la tête de lecture avance à « ratio » : le retard grandit de (1 - ratio) par échantillon, sur une fenêtre glissante
                phase += (1.0 - ratio) / (double) win;
                if (phase >= 1.0) phase -= 1.0;
                float y[2] = { 0.0f, 0.0f };
                for (int head = 0; head < 2; ++head)
                {
                    const double ph = std::fmod (phase + 0.5 * head, 1.0);
                    const double delay = 4.0 + ph * win;
                    const float g = 0.5f - 0.5f * std::cos (2.0f * (float) pi * (float) ph);   // Hann
                    double rp = (double) w - delay;
                    const long long ip = (long long) std::floor (rp);
                    const float fr = (float) (rp - (double) ip);
                    for (int c = 0; c < 2; ++c)
                    {
                        const auto& b = buf[(size_t) c];
                        // cubique (Catmull-Rom) : grave propre, sans voile ni repliement
                        y[c] += g * catmullRom (b[(size_t) ((ip - 1) & mask)], b[(size_t) (ip & mask)],
                                                b[(size_t) ((ip + 1) & mask)], b[(size_t) ((ip + 2) & mask)], fr);
                    }
                }
                const float inMono = 0.5f * (data[0][i] + data[numCh - 1][i]);
                for (int c = 0; c < 2; ++c)
                {
                    float x = y[c];
                    for (auto& f : tone[(size_t) c]) x = f.process (x);         // formant sombre
                    const float k = 1.0f + drive * 5.0f;
                    x = std::tanh (x * k) / std::tanh (k);                          // saturation douce
                    y[c] = x;
                }
                // volume compensé
                const float ie = inEnv.process (inMono * inMono), oe = outEnv.process (0.25f * (y[0] + y[1]) * (y[0] + y[1]));
                if (ie > 1.0e-7f && oe > 1.0e-9f) makeup += 0.0005f * (juce::jlimit (0.25f, 4.0f, std::sqrt (ie / oe)) - makeup);
                const float gOn = onSm.getNextValue() * mixSm.getNextValue();
                for (int c = 0; c < numCh; ++c)
                {
                    const float out = y[c] * makeup;
                    data[c][i] += gOn * ((std::isfinite (out) ? out : 0.0f) - data[c][i]);
                }
                w = (w + 1) & mask;
            }
        }

    private:
        void configure()
        {
            for (auto& ch : tone) { ch[0].lowpass (sr, 5500.0, 0.7071); ch[1].peak (sr, 160.0, 0.8, 3.0); ch[2].peak (sr, 1400.0, 1.0, -2.0); }
        }
        double sr = 48000.0, phase = 0.0;
        int size = 16384, mask = 16383, w = 0, win = 2048;
        float ratio = 0.5f, drive = 0.3f, makeup = 1.0f;
        std::array<std::vector<float>, 2> buf;
        std::array<std::array<Biquad, 3>, 2> tone;
        Envelope inEnv, outEnv;
        juce::SmoothedValue<float> onSm, mixSm;
    };
}
