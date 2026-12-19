#pragma once

#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <cmath>
#include <vector>
#include <array>
#include <algorithm>
#include <complex>

namespace t2f::dsp
{
    constexpr double pi = juce::MathConstants<double>::pi;

    inline float dbToGain (float db)                           { return std::pow (10.0f, db * 0.05f); }
    inline float gainToDb (float g, float floorDb = -120.0f)   { return g > 1.0e-6f ? 20.0f * std::log10 (g) : floorDb; }
    inline float powToDb  (float p, float floorDb = -120.0f)   { return p > 1.0e-12f ? 10.0f * std::log10 (p) : floorDb; }

    // Coefficient de lissage d'un filtre à un pôle (constante de temps en ms)
    // interpolation cubique Catmull-Rom (4 points) : y1 → y2, f dans [0, 1[
    inline float catmullRom (float y0, float y1, float y2, float y3, float f) noexcept
    {
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    // Saturation g(u) = a·tanh(u) + b·u en ADAA du 1er ordre (anti-repliement sans latence ajoutée) :
    // y = (G(u) - G(u-1)) / (u - u-1), G = primitive ; ln(cosh) remplacé par |u| - ln 2 au-delà de 15 (pas de débordement)
    struct AdaaTanh
    {
        float a = 1.0f, b = 0.0f;
        float prev = 0.0f, Gprev = 0.0f;
        void reset() noexcept { prev = 0.0f; Gprev = 0.0f; }
        float g (float u) const noexcept { return a * std::tanh (u) + b * u; }
        float G (float u) const noexcept
        {
            const float au = std::abs (u);
            const float lc = au > 15.0f ? au - 0.69314718f : std::log (std::cosh (u));
            return a * lc + 0.5f * b * u * u;
        }
        float process (float u) noexcept
        {
            const float Gu = G (u), d = u - prev;
            const float y = std::abs (d) > 1.0e-5f ? (Gu - Gprev) / d : g (0.5f * (u + prev));
            prev = u; Gprev = Gu;
            return y;
        }
    };

    inline float timeCoef (double sr, float ms)
    {
        return ms <= 0.0f ? 0.0f : (float) std::exp (-1.0 / (ms * 0.001 * sr));
    }

    //==========================================================================
    // Suiveur d'enveloppe attaque / relâchement
    struct Envelope
    {
        float aA = 0.0f, aR = 0.0f, env = 0.0f;
        void set (double sr, float attackMs, float releaseMs) { aA = timeCoef (sr, attackMs); aR = timeCoef (sr, releaseMs); }
        void reset (float v = 0.0f) { env = v; }
        float process (float x) noexcept
        {
            const float c = x > env ? aA : aR;
            env = x + c * (env - x);
            return env;
        }
    };

    //==========================================================================
    // Biquad en double précision (forme transposée II), formules RBJ
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1 = 0, z2 = 0;

        void reset() noexcept { z1 = z2 = 0; }

        inline float process (float x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return (float) y;
        }

        void setNorm (double B0, double B1, double B2, double A0, double A1, double A2) noexcept
        {
            b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
        }

        static double clampF (double sr, double f) { return juce::jlimit (5.0, sr * 0.49, f); }

        void lowpass (double sr, double f, double q)
        {
            const double w = 2 * pi * clampF (sr, f) / sr, c = std::cos (w), a = std::sin (w) / (2 * q);
            setNorm ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + a, -2 * c, 1 - a);
        }
        void highpass (double sr, double f, double q)
        {
            const double w = 2 * pi * clampF (sr, f) / sr, c = std::cos (w), a = std::sin (w) / (2 * q);
            setNorm ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + a, -2 * c, 1 - a);
        }
        void bandpass (double sr, double f, double q)
        {
            const double w = 2 * pi * clampF (sr, f) / sr, c = std::cos (w), a = std::sin (w) / (2 * q);
            setNorm (a, 0, -a, 1 + a, -2 * c, 1 - a);
        }
        void peak (double sr, double f, double q, double db)
        {
            const double A = std::pow (10.0, db / 40.0), w = 2 * pi * clampF (sr, f) / sr;
            const double c = std::cos (w), a = std::sin (w) / (2 * q);
            setNorm (1 + a * A, -2 * c, 1 - a * A, 1 + a / A, -2 * c, 1 - a / A);
        }
        void lowShelf (double sr, double f, double q, double db)
        {
            const double A = std::pow (10.0, db / 40.0), w = 2 * pi * clampF (sr, f) / sr;
            const double c = std::cos (w), a = std::sin (w) / (2 * q), s = 2 * std::sqrt (A) * a;
            setNorm (A * ((A + 1) - (A - 1) * c + s), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s),
                     (A + 1) + (A - 1) * c + s, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s);
        }
        void highShelf (double sr, double f, double q, double db)
        {
            const double A = std::pow (10.0, db / 40.0), w = 2 * pi * clampF (sr, f) / sr;
            const double c = std::cos (w), a = std::sin (w) / (2 * q), s = 2 * std::sqrt (A) * a;
            setNorm (A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s),
                     (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s);
        }

        // Réponse en amplitude (pour l'affichage)
        double magnitude (double sr, double f) const
        {
            const double w = 2 * pi * f / sr;
            const std::complex<double> zz = std::polar (1.0, -w), zz2 = zz * zz;
            return std::abs ((b0 + b1 * zz + b2 * zz2) / (1.0 + a1 * zz + a2 * zz2));
        }
    };

    //==========================================================================
    // Filtre de séparation Linkwitz-Riley 4e ordre (somme à phase cohérente)
    struct LR4
    {
        Biquad lp1, lp2, hp1, hp2;
        void set (double sr, double f)
        {
            const double q = 0.70710678;
            lp1.lowpass (sr, f, q); lp2 = lp1;
            hp1.highpass (sr, f, q); hp2 = hp1;
        }
        void reset() { lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset(); }
        inline void process (float x, float& low, float& high) noexcept
        {
            low  = lp2.process (lp1.process (x));
            high = hp2.process (hp1.process (x));
        }
        // Mise à jour des coefficients sans perdre l'état
        void retune (double sr, double f)
        {
            Biquad a, b; a.lowpass (sr, f, 0.70710678); b.highpass (sr, f, 0.70710678);
            auto cp = [] (Biquad& d, const Biquad& s) { d.b0 = s.b0; d.b1 = s.b1; d.b2 = s.b2; d.a1 = s.a1; d.a2 = s.a2; };
            cp (lp1, a); cp (lp2, a); cp (hp1, b); cp (hp2, b);
        }
    };

    //==========================================================================
    // Ligne à retard simple (lecture entière ou interpolée cubique)
    struct DelayLine
    {
        std::vector<float> buf;
        int mask = 0, w = 0;

        void prepare (int maxDelay)
        {
            int size = 1;
            while (size < maxDelay + 4) size <<= 1;
            buf.assign ((size_t) size, 0.0f);
            mask = size - 1; w = 0;
        }
        void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
        inline void push (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }
        inline float tap (int d) const noexcept { return buf[(size_t) ((w - 1 - d) & mask)]; }
        inline float tapCubic (float d) const noexcept
        {
            const int i = (int) d;
            const float f = d - (float) i;
            const float y0 = tap (i - 1), y1 = tap (i), y2 = tap (i + 1), y3 = tap (i + 2);
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + y1;
        }
    };

    //==========================================================================
    // Mesure de loudness ITU-R BS.1770 (momentary 400 ms, short-term 3 s)
    class LoudnessMeter
    {
    public:
        void prepare (double sr)
        {
            { const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
              const double K = std::tan (pi * f0 / sr), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
              const double a0 = 1.0 + K / Q + K * K;
              for (auto& b : pre) b.setNorm (Vh + Vb * K / Q + K * K, 2.0 * (K * K - Vh), Vh - Vb * K / Q + K * K,
                                             a0, 2.0 * (K * K - 1.0), 1.0 - K / Q + K * K); }
            { const double f0 = 38.13547087602444, Q = 0.5003270373238773;
              const double K = std::tan (pi * f0 / sr);
              for (auto& b : rlb) b.setNorm (1.0, -2.0, 1.0, 1.0 + K / Q + K * K, 2.0 * (K * K - 1.0), 1.0 - K / Q + K * K); }
            blockLen = std::max (1, (int) std::round (sr * 0.1));
            reset();
        }
        void reset()
        {
            for (auto& b : pre) b.reset();
            for (auto& b : rlb) b.reset();
            std::fill (std::begin (blocks), std::end (blocks), 0.0);
            sum = 0; count = 0; idx = 0; filled = 0;
            momentary = shortTerm = -100.0f;
        }
        void process (const float* L, const float* R, int n) noexcept
        {
            for (int i = 0; i < n; ++i)
            {
                const double l = rlb[0].process (pre[0].process (L[i]));
                sum += l * l;
                if (R != nullptr) { const double r = rlb[1].process (pre[1].process (R[i])); sum += r * r; }
                if (++count >= blockLen)
                {
                    blocks[idx] = sum / blockLen; idx = (idx + 1) % 30; filled = std::min (filled + 1, 30);
                    sum = 0; count = 0;
                    momentary = toLufs (avg (4)); shortTerm = toLufs (avg (30));
                }
            }
        }
        float momentary = -100.0f, shortTerm = -100.0f;

    private:
        double avg (int nb) const
        {
            nb = std::min (nb, filled); if (nb == 0) return 0.0;
            double s = 0; for (int k = 1; k <= nb; ++k) s += blocks[(idx - k + 30) % 30];
            return s / nb;
        }
        static float toLufs (double ms) { return ms > 1.0e-12 ? (float) (-0.691 + 10.0 * std::log10 (ms)) : -100.0f; }
        Biquad pre[2], rlb[2];
        double blocks[30] {}, sum = 0;
        int blockLen = 4800, count = 0, idx = 0, filled = 0;
    };

    //==========================================================================
    // Profil de voix : réglages de base selon le type de voix
    struct VoiceProfile
    {
        float hpf, mudFreq, presenceFreq, f0Min, f0Max, plosiveFreq;
    };

    inline VoiceProfile getProfile (int index)
    {
        switch (index)
        {
            case 0:  return { 75.0f,  280.0f, 3500.0f,  70.0f,  420.0f, 140.0f }; // Male
            case 1:  return { 110.0f, 380.0f, 4500.0f, 130.0f, 1000.0f, 170.0f }; // Female
            case 2:  return { 85.0f,  300.0f, 3200.0f,  70.0f,  500.0f, 150.0f }; // Speech
            case 3:  return { 65.0f,  260.0f, 4000.0f,  70.0f,  600.0f, 140.0f }; // Rap
            case 4:  return { 45.0f,  240.0f, 3000.0f,  60.0f,  500.0f, 120.0f }; // Cinematic
            default: return { 35.0f,  320.0f, 3800.0f,  60.0f, 1000.0f, 150.0f }; // Custom
        }
    }
}
