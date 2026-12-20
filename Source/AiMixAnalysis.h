#pragma once
// Analyse « IA » hors-ligne (fil d'arrière-plan, jamais dans le traitement audio) :
// qui est la voix / qui est la prod, BPM, tonalité, loudness. Tout est calculé localement.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/Common.h"

namespace t2f::ai
{
    // Mono (moyenne des canaux)
    inline std::vector<float> mono (const juce::AudioBuffer<float>& b, int maxSamples = -1)
    {
        const int n = maxSamples > 0 ? std::min (maxSamples, b.getNumSamples()) : b.getNumSamples();
        std::vector<float> m ((size_t) n, 0.0f);
        const int nc = std::max (1, b.getNumChannels());
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            auto* p = b.getReadPointer (c);
            for (int i = 0; i < n; ++i) m[(size_t) i] += p[i] / (float) nc;
        }
        return m;
    }

    // Loudness intégrée (LUFS, pondération K, portes -70 LUFS et -10 LU) ; voicedOnly : seulement les passages actifs
    inline float integratedLufs (const juce::AudioBuffer<float>& b, double sr)
    {
        t2f::dsp::Biquad pre[2], rlb[2];
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (t2f::dsp::pi * f0 / sr), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            for (auto& q : pre) q.setNorm (Vh + Vb * K / Q + K * K, 2.0 * (K * K - Vh), Vh - Vb * K / Q + K * K, a0, 2.0 * (K * K - 1.0), 1.0 - K / Q + K * K);
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (t2f::dsp::pi * f0 / sr);
            for (auto& q : rlb) q.setNorm (1.0, -2.0, 1.0, 1.0 + K / Q + K * K, 2.0 * (K * K - 1.0), 1.0 - K / Q + K * K);
        }
        const int step = (int) (sr * 0.1);
        std::vector<double> blocks;
        double s = 0; int cnt = 0;
        const int nc = std::min (2, b.getNumChannels());
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            for (int c = 0; c < nc; ++c) { const double y = rlb[c].process (pre[c].process (b.getSample (c, i))); s += y * y; }
            if (nc == 1) s *= 2.0;
            if (++cnt >= step) { blocks.push_back (s / step); s = 0; cnt = 0; }
        }
        // fenêtres de 400 ms (4 blocs) qui se chevauchent
        std::vector<double> win;
        for (size_t k = 3; k < blocks.size(); ++k) win.push_back ((blocks[k] + blocks[k - 1] + blocks[k - 2] + blocks[k - 3]) * 0.25);
        auto lufs = [] (double ms) { return -0.691 + 10.0 * std::log10 (ms + 1.0e-20); };
        double sum = 0; int nn = 0;
        for (double w : win) if (lufs (w) > -70.0) { sum += w; ++nn; }
        if (nn == 0) return -100.0f;
        const double rel = lufs (sum / nn) - 10.0;
        sum = 0; nn = 0;
        for (double w : win) if (lufs (w) > -70.0 && lufs (w) > rel) { sum += w; ++nn; }
        return nn == 0 ? -100.0f : (float) lufs (sum / nn);
    }

    // Caractéristiques pour reconnaître la prod : graves continus (< 80 Hz) et activité presque permanente
    struct Features { float lowRatio = 0, activity = 0, activeRmsDb = -100; };
    inline Features features (const juce::AudioBuffer<float>& b, double sr)
    {
        Features f;
        const auto m = mono (b, (int) (sr * 120.0));   // 2 minutes suffisent
        t2f::dsp::Biquad lp1, lp2; lp1.lowpass (sr, 80.0, 0.7071); lp2.lowpass (sr, 80.0, 0.7071);
        double eAll = 0, eLow = 0;
        const int frame = (int) (sr * 0.05);
        std::vector<float> fr;
        double acc = 0; int cnt = 0;
        for (float x : m)
        {
            const float l = lp2.process (lp1.process (x));
            eAll += (double) x * x; eLow += (double) l * l;
            acc += (double) x * x;
            if (++cnt >= frame) { fr.push_back ((float) (10.0 * std::log10 (acc / frame + 1.0e-20))); acc = 0; cnt = 0; }
        }
        f.lowRatio = (float) (eLow / (eAll + 1.0e-20));
        if (! fr.empty())
        {
            const float mx = *std::max_element (fr.begin(), fr.end());
            int act = 0; std::vector<float> on;
            for (float d : fr) if (d > mx - 30.0f) { ++act; on.push_back (d); }
            f.activity = (float) act / (float) fr.size();
            if (! on.empty()) { std::nth_element (on.begin(), on.begin() + (long) on.size() / 2, on.end()); f.activeRmsDb = on[on.size() / 2]; }
        }
        return f;
    }

    // vrai si « a » ressemble plus à une prod que « b »
    inline bool looksLikeProd (const Features& a, const Features& b)
    {
        const float sa = a.lowRatio * 4.0f + a.activity, sb = b.lowRatio * 4.0f + b.activity;
        return sa > sb;
    }

    // enveloppe d'attaques (flux spectral), 1 valeur toutes les « hop » échantillons
    inline std::vector<float> onsetEnvelope (const std::vector<float>& m, double sr, int& hopOut)
    {
        const int order = 10, N = 1 << order, hop = N / 2;
        hopOut = hop;
        juce::dsp::FFT fft (order);
        std::vector<float> win ((size_t) N), work ((size_t) N * 2), prev ((size_t) N / 2 + 1, 0.0f);
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * (float) t2f::dsp::pi * i / N);
        std::vector<float> env;
        juce::ignoreUnused (sr);
        for (size_t pos = 0; pos + (size_t) N < m.size(); pos += (size_t) hop)
        {
            std::fill (work.begin(), work.end(), 0.0f);
            for (int i = 0; i < N; ++i) work[(size_t) i] = m[pos + (size_t) i] * win[(size_t) i];
            fft.performFrequencyOnlyForwardTransform (work.data());
            float flux = 0.0f;
            for (int k = 1; k <= N / 2; ++k)
            {
                const float mag = std::log1p (100.0f * work[(size_t) k]);
                flux += std::max (0.0f, mag - prev[(size_t) k]);
                prev[(size_t) k] = mag;
            }
            env.push_back (flux);
        }
        // on retire la tendance lente (moyenne glissante) : seules les attaques comptent
        std::vector<float> out (env.size(), 0.0f);
        const int w = 16;
        for (size_t i = 0; i < env.size(); ++i)
        {
            double s = 0; int c = 0;
            for (int k = -w; k <= w; ++k) { const long j = (long) i + k; if (j >= 0 && j < (long) env.size()) { s += env[(size_t) j]; ++c; } }
            out[i] = std::max (0.0f, env[i] - (float) (s / c));
        }
        return out;
    }

    // BPM (75–165) et position du premier temps : peigne de temps sur l'enveloppe d'attaques
    inline void estimateTempo (const juce::AudioBuffer<float>& prod, double sr, double& bpmOut, double& offsetSec)
    {
        const auto m = mono (prod, (int) (sr * 90.0));
        int hop = 512;
        const auto env = onsetEnvelope (m, sr, hop);
        bpmOut = 120.0; offsetSec = 0.0;
        if (env.size() < 64) return;
        const double fr = sr / hop;
        auto score = [&] (double bpm, double& bestPh)
        {
            const double per = 60.0 / bpm * fr;
            double best = -1; bestPh = 0;
            for (double ph = 0; ph < per; ph += 0.5)
            {
                double s = 0; int c = 0;
                for (double t = ph; t < (double) env.size() - 1; t += per)
                {
                    const int i0 = (int) t; const double f = t - i0;
                    s += env[(size_t) i0] * (1.0 - f) + env[(size_t) i0 + 1] * f; ++c;
                }
                if (c > 0 && s / c > best) { best = s / c; bestPh = ph; }
            }
            return best;
        };
        double bestBpm = 120, bestS = -1, bestPh = 0;
        for (double bpm = 75.0; bpm <= 165.0; bpm += 0.5)
        {
            double ph; const double s = score (bpm, ph);
            if (s > bestS) { bestS = s; bestBpm = bpm; bestPh = ph; }
        }
        // affinage au 1/20 de BPM
        for (double bpm = bestBpm - 0.5; bpm <= bestBpm + 0.5; bpm += 0.05)
        {
            double ph; const double s = score (bpm, ph);
            if (s > bestS) { bestS = s; bestBpm = bpm; bestPh = ph; }
        }
        // les prods sont presque toujours à un tempo entier : on arrondit si on en est tout près, puis on recale la phase
        if (std::abs (bestBpm - std::round (bestBpm)) <= 0.3) { double ph; bestBpm = std::round (bestBpm); score (bestBpm, ph); bestPh = ph; }
        bpmOut = std::round (bestBpm * 10.0) / 10.0;
        // le premier temps fort : parmi les 4 temps de la mesure, celui où les attaques sont les plus fortes
        const double per = 60.0 / bpmOut * fr;
        double bestBar = -1; int bestK = 0;
        for (int k = 0; k < 4; ++k)
        {
            double s = 0; int c = 0;
            for (double t = bestPh + k * per; t < (double) env.size() - 1; t += 4 * per) { s += env[(size_t) t]; ++c; }
            if (c > 0 && s / c > bestBar) { bestBar = s / c; bestK = k; }
        }
        offsetSec = (bestPh + bestK * per) / fr + (double) hop / sr * 0.5;
        while (offsetSec >= 4.0 * 60.0 / bpmOut) offsetSec -= 4.0 * 60.0 / bpmOut;
    }

    // Tonalité : chromagramme (12 demi-tons) comparé aux profils majeur / mineur (Krumhansl)
    inline void estimateKey (const juce::AudioBuffer<float>& audio, double sr, int& root, bool& minor, float& confidence)
    {
        const auto m = mono (audio, (int) (sr * 120.0));
        const int order = 13, N = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> win ((size_t) N), work ((size_t) N * 2);
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * (float) t2f::dsp::pi * i / N);
        std::array<double, 12> chroma {};
        for (size_t pos = 0; pos + (size_t) N < m.size(); pos += (size_t) N / 2)
        {
            std::fill (work.begin(), work.end(), 0.0f);
            for (int i = 0; i < N; ++i) work[(size_t) i] = m[pos + (size_t) i] * win[(size_t) i];
            fft.performFrequencyOnlyForwardTransform (work.data());
            for (int k = 1; k < N / 2; ++k)
            {
                const double f = k * sr / N;
                if (f < 60.0 || f > 2000.0) continue;
                const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
                const int pc = ((int) std::lround (midi) % 12 + 12) % 12;
                chroma[(size_t) pc] += std::sqrt ((double) work[(size_t) k]);
            }
        }
        static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double mnr[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        auto corr = [&] (const double* prof, int k)
        {
            double mx = 0, my = 0;
            for (int i = 0; i < 12; ++i) { mx += chroma[(size_t) i]; my += prof[(i - k + 12) % 12]; }
            mx /= 12; my /= 12;
            double sxy = 0, sxx = 0, syy = 0;
            for (int i = 0; i < 12; ++i)
            {
                const double x = chroma[(size_t) i] - mx, y = prof[(i - k + 12) % 12] - my;
                sxy += x * y; sxx += x * x; syy += y * y;
            }
            return sxy / std::sqrt (sxx * syy + 1.0e-20);
        };
        double c24[2][12];
        double best = -2; root = 0; minor = false;
        for (int q = 0; q < 2; ++q)
            for (int k = 0; k < 12; ++k)
            {
                c24[q][k] = corr (q == 0 ? maj : mnr, k);
                if (c24[q][k] > best) { best = c24[q][k]; root = k; minor = q == 1; }
            }
        // la tonalité relative (mêmes notes : Do majeur / La mineur) ne compte pas comme concurrente
        const int relRoot = minor ? (root + 3) % 12 : (root + 9) % 12;
        double second = -2;
        for (int q = 0; q < 2; ++q)
            for (int k = 0; k < 12; ++k)
            {
                const bool self = (q == (minor ? 1 : 0)) && k == root;
                const bool rel = (q == (minor ? 0 : 1)) && k == relRoot;
                if (! self && ! rel) second = std::max (second, c24[q][k]);
            }
        // confiance : la meilleure tonalité doit dépasser nettement la suivante
        confidence = (float) juce::jlimit (0.0, 1.0, (best - 0.5) * 2.0) * (float) juce::jlimit (0.0, 1.0, (best - second) * 10.0);
    }
}
