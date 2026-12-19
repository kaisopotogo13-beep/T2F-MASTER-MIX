#pragma once
#include "Common.h"
#include <memory>

namespace t2f::dsp
{
    //==========================================================================
    // Saturation Tube / Tape / Warmth, sur-échantillonnée (1x à 8x)
    class Saturation
    {
    public:
        void prepare (double sampleRate, int maxBlock)
        {
            sr = sampleRate;
            for (int i = 0; i < 3; ++i)
            {
                os[(size_t) i] = std::make_unique<juce::dsp::Oversampling<float>> (
                    2, (size_t) (i + 1), juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
                os[(size_t) i]->initProcessing ((size_t) maxBlock);
                os[(size_t) i]->reset();
            }
            for (auto& c : ch) { c.pre.reset(); c.post.reset(); c.dc.reset(); c.bump.reset(); c.dc.highpass (sr, 10.0, 0.7); }
            lastMode = -1;
            driveSm.reset (sr, 0.05); driveSm.setCurrentAndTargetValue (drive);
        }

        // facteur : 0 = 1x, 1 = 2x, 2 = 4x, 3 = 8x
        void setOversampling (int factorIndex) { osIndex = juce::jlimit (0, 3, factorIndex); }
        int getLatency() const
        {
            return osIndex == 0 ? 0 : (int) std::round (os[(size_t) osIndex - 1]->getLatencyInSamples());
        }

        void setParams (int mode_, float drive01)
        {
            mode = mode_;
            drive = drive01;
            driveSm.setTargetValue (drive01);
            if (mode != lastMode)
            {
                lastMode = mode;
                for (auto& c : ch)
                {
                    // Tape : pré-accentuation des aigus avant saturation, désaccentuation après
                    if (mode == 1) { c.pre.highShelf (sr, 3000.0, 0.7, 4.0); c.post.highShelf (sr, 3000.0, 0.7, -4.0); c.bump.peak (sr, 90.0, 0.9, 1.2); }
                    // Warmth : légère rondeur bas-médium
                    else if (mode == 2) { c.pre = Biquad(); c.post.lowShelf (sr, 220.0, 0.7, 1.0); c.bump = Biquad(); }
                    else { c.pre = Biquad(); c.post = Biquad(); c.bump = Biquad(); }
                }
            }
        }

        void process (juce::AudioBuffer<float>& buffer, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            const bool active = drive > 0.0005f || driveSm.isSmoothing();
            const float d0 = driveSm.getCurrentValue();
            driveSm.skip (n);
            const float d1 = driveSm.getCurrentValue();

            if (active)
                for (int c = 0; c < numCh; ++c)
                {
                    float* x = buffer.getWritePointer (c);
                    for (int i = 0; i < n; ++i) x[i] = ch[(size_t) c].pre.process (x[i]);
                }

            juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) numCh, (size_t) n);
            if (osIndex == 0)
            {
                if (active) shape (block, d0, d1);
            }
            else
            {
                auto& o = *os[(size_t) osIndex - 1];
                auto up = o.processSamplesUp (block);
                if (active) shape (up, d0, d1);
                o.processSamplesDown (block);
            }

            if (active)
                for (int c = 0; c < numCh; ++c)
                {
                    float* x = buffer.getWritePointer (c);
                    auto& s = ch[(size_t) c];
                    for (int i = 0; i < n; ++i) x[i] = s.dc.process (s.bump.process (s.post.process (x[i])));
                }
        }

    private:
        void shape (juce::dsp::AudioBlock<float>& b, float d0, float d1) noexcept
        {
            const int n = (int) b.getNumSamples();
            for (size_t c = 0; c < b.getNumChannels(); ++c)
            {
                float* x = b.getChannelPointer (c);
                for (int i = 0; i < n; ++i)
                {
                    const float d = d0 + (d1 - d0) * (float) i / (float) n;
                    x[i] = shapeSample (x[i], d);
                }
            }
        }

        inline float shapeSample (float x, float d) const noexcept
        {
            switch (mode)
            {
                case 0: // Tube : courbe asymétrique (harmoniques paires), compensée
                {
                    const float k = 1.0f + 4.0f * d;
                    const float bias = 0.08f + 0.12f * d;
                    const float tb = std::tanh (bias);
                    const float y = (std::tanh (k * x + bias) - tb) / (k * (1.0f - tb * tb));
                    return x + d * (0.6f + 0.5f * d) * (y - x);
                }
                case 1: // Tape : saturation douce et symétrique
                {
                    const float k = 1.0f + 5.0f * d;
                    const float y = std::atan (k * x) / std::atan (k);
                    return x + std::min (1.0f, d * 1.6f) * (y * std::min (1.0f, 1.0f / (0.9f + 0.6f * d)) - x);
                }
                default: // Warmth : polynôme doux (2e et 3e harmoniques)
                {
                    const float k = 0.3f + 1.2f * d;
                    const float xc = juce::jlimit (-1.2f, 1.2f, x);
                    const float y = xc + k * 0.18f * xc * xc - k * 0.12f * xc * xc * xc;
                    return x + d * (y - x);
                }
            }
        }

        struct Chan { Biquad pre, post, dc, bump; };
        std::array<Chan, 2> ch;
        std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 3> os;
        juce::SmoothedValue<float> driveSm;
        double sr = 48000.0;
        int mode = 0, lastMode = -1, osIndex = 2;
        float drive = 0.0f;
    };

    //==========================================================================
    // Doubler & Chorus : jusqu'à 4 voix décalées, légèrement désaccordées,
    // réparties dans l'espace stéréo
    class Doubler
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            line.prepare ((int) (sr * 0.08));
            hp.reset(); hp.highpass (sr, 160.0, 0.7);
            for (int v = 0; v < 4; ++v) { phase[(size_t) v] = 0.23 * v; drift[(size_t) v] = 0.0f; }
            levelSm.reset (sr, 0.08); levelSm.setCurrentAndTargetValue (0.0f);
            rng.setSeed (1234);
        }

        void setParams (int voices_, float spread01, float detuneCents)
        {
            voices = juce::jlimit (0, 4, voices_);
            spread = spread01;
            detune = detuneCents;
            levelSm.setTargetValue (voices > 0 ? 0.62f / std::sqrt ((float) voices) : 0.0f);
        }

        void process (float* const* data, int numCh, int n) noexcept
        {
            if (voices == 0 && ! levelSm.isSmoothing() && levelSm.getCurrentValue() <= 0.0f)
            {
                // continue d'alimenter la ligne pour une reprise sans clic
                for (int i = 0; i < n; ++i) line.push (numCh > 1 ? 0.5f * (data[0][i] + data[1][i]) : data[0][i]);
                return;
            }
            static constexpr float baseMs[4] = { 16.0f, 23.0f, 29.0f, 35.0f };
            static constexpr float rate[4]   = { 0.31f, 0.47f, 0.59f, 0.73f };
            static constexpr float pan[4]    = { -1.0f, 1.0f, -0.55f, 0.55f };
            const float ratioDev = std::pow (2.0f, detune / 1200.0f) - 1.0f;
            const int nv = std::max (voices, 1);

            for (int i = 0; i < n; ++i)
            {
                const float in = numCh > 1 ? 0.5f * (data[0][i] + data[1][i]) : data[0][i];
                line.push (hp.process (in));
                const float lvl = levelSm.getNextValue();
                float l = 0.0f, r = 0.0f;
                for (int v = 0; v < nv; ++v)
                {
                    auto& ph = phase[(size_t) v];
                    ph += rate[v] / sr; if (ph >= 1.0) ph -= 1.0;
                    // dérive aléatoire très lente (naturel)
                    if ((i & 255) == 0) drift[(size_t) v] += 0.02f * ((rng.nextFloat() * 2.0f - 1.0f) - drift[(size_t) v]);
                    const float depth = (float) (ratioDev / (2.0 * pi * rate[v])) * (float) sr;   // en échantillons
                    const float d = baseMs[v] * 0.001f * (float) sr + depth * (float) std::sin (2.0 * pi * ph)
                                  + drift[(size_t) v] * 0.002f * (float) sr;
                    const float s = line.tapCubic (std::max (2.0f, d));
                    const float p = pan[v] * spread;
                    const float gl = std::sqrt (0.5f * (1.0f - p)), gr = std::sqrt (0.5f * (1.0f + p));
                    l += s * gl; r += s * gr;
                }
                if (numCh > 1) { data[0][i] += l * lvl; data[1][i] += r * lvl; }
                else data[0][i] += 0.5f * (l + r) * lvl;
            }
        }

    private:
        DelayLine line;
        Biquad hp;
        std::array<double, 4> phase {};
        std::array<float, 4> drift {};
        juce::SmoothedValue<float> levelSm;
        juce::Random rng;
        double sr = 48000.0;
        int voices = 0;
        float spread = 0.6f, detune = 10.0f;
    };

    //==========================================================================
    // Vocal Space : réverbération « lush » (réseau à 8 lignes modulées) +
    // delay ping-pong synchronisé au tempo, largeur stéréo réglable
    class VocalSpace
    {
    public:
        void prepare (double sampleRate, int maxBlock)
        {
            sr = sampleRate;
            for (int k = 0; k < 8; ++k) fdn[(size_t) k].prepare ((int) (sr * 0.2));
            pre.prepare ((int) (sr * 0.08));
            preDelaySm.reset (sr, 0.08);   // 80 ms : le pré-délai glisse sans clic
            preDelaySm.setCurrentAndTargetValue (0.032f);
            for (auto& a : diff) a.prepare ((int) (sr * 0.02));
            for (auto& d : dly) d.prepare ((int) (sr * 2.1));
            for (auto& f : damp) f = 0.0f;
            for (auto& c : ch) { c.wetHp.reset(); c.wetLp.reset(); c.fbHp.reset(); c.fbLp.reset(); }
            for (auto& c : ch) { c.wetHp.highpass (sr, 350.0, 0.7); c.wetLp.lowpass (sr, 8000.0, 0.7); c.fbHp.highpass (sr, 300.0, 0.7); c.fbLp.lowpass (sr, 4800.0, 0.7); }
            for (int k = 0; k < 8; ++k) lfo[(size_t) k] = 0.13 * k;
            revSm.reset (sr, 0.05); dlySm.reset (sr, 0.05); widthSm.reset (sr, 0.05);
            timeSm.reset (sr, 0.3); timeSm.setCurrentAndTargetValue ((float) (0.375 * sr));
            duckFastA = std::exp (-1.0f / (0.004f * (float) sr)); duckFastR = std::exp (-1.0f / (0.12f * (float) sr));
            duckSlowA = std::exp (-1.0f / (0.05f * (float) sr)); duckSlowR = std::exp (-1.0f / (2.0f * (float) sr));
            duckGainR = std::exp (-1.0f / (0.28f * (float) sr)); duckGainA = std::exp (-1.0f / (0.012f * (float) sr));
            envF = envS = 0.0f; duckG = 1.0f;
            wetL.assign ((size_t) maxBlock, 0.0f); wetR = wetL;
        }

        void setTempo (double bpm) { if (bpm > 30.0 && bpm < 300.0) tempo = bpm; }

        void setParams (float reverb01, float size01, float delay01, float width01)
        {
            // courbe douce : 20 % ≈ réverb discrète (~ -23 dB sous la voix), 100 % ≈ -16 dB
            revSm.setTargetValue (1.8f * std::sqrt (juce::jlimit (0.0f, 1.0f, reverb01)));
            // écho léger : en moyenne ~ -24 dB sous la voix à 12 %, ~ -14 dB à 100 % (jamais au niveau de la voix)
            dlySm.setTargetValue (0.7f * std::sqrt (juce::jlimit (0.0f, 1.0f, delay01)));
            widthSm.setTargetValue (0.2f + 1.4f * width01);
            size = size01;
            preDelaySm.setTargetValue (0.020f + 0.035f * juce::jlimit (0.0f, 1.0f, size01));   // 20 ms (pièce serrée) → 55 ms (grande réverb)
            const float t60 = 0.45f + 1.8f * size01;   // plaque studio : enveloppe la voix sans la brouiller
            const float scale = 0.65f + 0.9f * size01;
            static constexpr float ms[8] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.3f, 67.9f, 73.7f };
            for (int k = 0; k < 8; ++k)
            {
                len[(size_t) k] = ms[k] * 0.001f * scale * (float) sr;
                fb[(size_t) k] = std::pow (10.0f, -3.0f * len[(size_t) k] / (t60 * (float) sr));
            }
            dampCoef = std::exp (-2.0f * (float) pi * (5200.0f - 2200.0f * size01) / (float) sr);
            feedback = 0.25f + 0.4f * delay01;
            timeSm.setTargetValue ((float) (60.0 / tempo * sr * 0.75));   // croche pointée
        }

        void process (float* const* data, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            const bool revActive = revSm.getTargetValue() > 0.0f || revSm.isSmoothing();
            const bool dlyActive = dlySm.getTargetValue() > 0.0f || dlySm.isSmoothing();
            if (! revActive && ! dlyActive) { tailFeed (data, numCh, n); return; }

            for (int i = 0; i < n; ++i)
            {
                const float inL = data[0][i], inR = numCh > 1 ? data[1][i] : inL;
                const float in = 0.5f * (inL + inR);
                const float rv = revSm.getNextValue(), dv = dlySm.getNextValue(), w = widthSm.getNextValue();
                const float dt = timeSm.getNextValue();

                // ---- réverbération
                pre.push (in);
                float x = pre.tapCubic (preDelaySm.getNextValue() * (float) sr);   // pré-délai adapté à la taille : les attaques restent nettes
                for (int a = 0; a < 4; ++a)
                {
                    static constexpr float apMs[4] = { 4.7f, 3.6f, 12.7f, 9.3f };
                    const int d = (int) (apMs[a] * 0.001f * (float) sr);
                    const float del = diff[(size_t) a].tap (d - 1);
                    const float v = x + 0.62f * del;
                    diff[(size_t) a].push (v);
                    x = del - 0.62f * v;
                }
                float o[8];
                for (int k = 0; k < 8; ++k)
                {
                    auto& ph = lfo[(size_t) k];
                    ph += (0.11 + 0.037 * k) / sr; if (ph >= 1.0) ph -= 1.0;
                    const float mod = 6.0f * (float) std::sin (2.0 * pi * ph) * (0.5f + size);
                    float v = fdn[(size_t) k].tapCubic (std::max (4.0f, len[(size_t) k] + mod));
                    damp[(size_t) k] = v + dampCoef * (damp[(size_t) k] - v);
                    o[k] = damp[(size_t) k] * fb[(size_t) k];
                }
                // matrice de Hadamard 8x8 (diffusion maximale, énergie conservée)
                hadamard8 (o);
                for (int k = 0; k < 8; ++k) fdn[(size_t) k].push (o[k] + x * (k & 1 ? 0.35f : -0.35f));
                float rl = (o[0] + o[2] + o[4] + o[6]) * 0.5f;
                float rr = (o[1] + o[3] + o[5] + o[7]) * 0.5f;

                // ---- delay ping-pong
                const float tl = dly[0].tapCubic (std::max (8.0f, dt));
                const float tr = dly[1].tapCubic (std::max (8.0f, dt));
                const float fl = ch[0].fbLp.process (ch[0].fbHp.process (tr));
                const float fr = ch[1].fbLp.process (ch[1].fbHp.process (tl));
                dly[0].push (in + fl * feedback);
                dly[1].push (fr * feedback);

                // ---- ducking : l'effet s'efface pendant les mots et revient doucement entre les phrases
                const float ax = std::abs (in);
                envF = ax > envF ? ax + duckFastA * (envF - ax) : ax + duckFastR * (envF - ax);
                envS = envF > envS ? envF + duckSlowA * (envS - envF) : envF + duckSlowR * (envS - envF);
                const float rel = envS > 1.0e-4f ? juce::jlimit (0.0f, 1.0f, envF / envS) : 0.0f;
                const float target = 1.0f - rel * rel * (3.0f - 2.0f * rel);
                duckG = target < duckG ? target + duckGainA * (duckG - target) : target + duckGainR * (duckG - target);
                // réverb : s'efface un peu pendant les mots (-6 dB) pour rester propre, enveloppe entre les phrases
                // écho : surtout entre les phrases (-12 dB pendant les mots), pour que les répétitions s'entendent sans brouiller
                const float rg = 0.5f + 0.5f * duckG, dg = 0.25f + 0.75f * duckG;
                float wl = rl * rv * rg + tl * dv * dg;
                float wr = rr * rv * rg + tr * dv * dg;
                wl = ch[0].wetLp.process (ch[0].wetHp.process (wl));
                wr = ch[1].wetLp.process (ch[1].wetHp.process (wr));
                // largeur stéréo de l'effet
                const float m = 0.5f * (wl + wr), s = 0.5f * (wl - wr) * w;
                if (numCh > 1) { data[0][i] = inL + m + s; data[1][i] = inR + m - s; }
                else data[0][i] = inL + m;
            }
        }

    private:
        juce::SmoothedValue<float> preDelaySm;
        void tailFeed (float* const* data, int numCh, int n) noexcept
        {
            for (int i = 0; i < n; ++i)
            {
                const float in = numCh > 1 ? 0.5f * (data[0][i] + data[1][i]) : data[0][i];
                pre.push (in);
            }
        }

        float envF = 0, envS = 0, duckG = 1, duckFastA = 0, duckFastR = 0, duckSlowA = 0, duckSlowR = 0, duckGainA = 0, duckGainR = 0;
        static void hadamard8 (float* x) noexcept
        {
            for (int h = 1; h < 8; h <<= 1)
                for (int i = 0; i < 8; i += h << 1)
                    for (int j = i; j < i + h; ++j)
                    {
                        const float a = x[j], b = x[j + h];
                        x[j] = a + b; x[j + h] = a - b;
                    }
            constexpr float norm = 0.35355339f; // 1/sqrt(8)
            for (int i = 0; i < 8; ++i) x[i] *= norm;
        }

        struct Chan { Biquad wetHp, wetLp, fbHp, fbLp; };
        std::array<DelayLine, 8> fdn;
        std::array<DelayLine, 4> diff;
        std::array<DelayLine, 2> dly;
        DelayLine pre;
        std::array<Chan, 2> ch;
        std::array<float, 8> len {}, fb {}, damp {};
        std::array<double, 8> lfo {};
        std::vector<float> wetL, wetR;
        juce::SmoothedValue<float> revSm, dlySm, widthSm, timeSm;
        double sr = 48000.0, tempo = 120.0;
        float size = 0.5f, dampCoef = 0.5f, feedback = 0.3f;
    };
}
