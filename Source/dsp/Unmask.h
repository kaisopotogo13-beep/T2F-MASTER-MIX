#pragma once
#include "Common.h"

namespace t2f::dsp
{
    //==========================================================================
    // UNMASK : la voix perce la prod sans monter le volume.
    //
    // L'instru arrive par l'entrée SIDECHAIN. On mesure son énergie dans la zone
    // des médiums / présence (1–4 kHz) et celle de la voix dans la même zone.
    // Quand la voix chante ET que l'instru y est dense, on ouvre doucement une
    // bosse de présence (2,8 kHz) sur la voix : de 0 à +5 dB selon UNMASK.
    //
    // L'enveloppe de l'instru est retardée de la latence des modules placés avant
    // (la voix analysée et l'instru restent synchrones). Aucune allocation dans
    // process(), gains lissés à l'échantillon : aucun clic. UNMASK à 0 % ou sans
    // sidechain branché : le son ne change pas du tout.
    //==========================================================================
    class Unmask
    {
    public:
        void prepare (double sampleRate, int maxDelaySamples)
        {
            sr = sampleRate;
            int size = 1; while (size < maxDelaySamples + 16) size <<= 1;
            ring.assign ((size_t) size, 0.0f); mask = size - 1; w = 0;
            for (auto* b : { &scHp, &vHp }) b->highpass (sr, 1000.0, 0.7071);
            for (auto* b : { &scLp, &vLp }) b->lowpass (sr, 4000.0, 0.7071);
            for (auto& b : bump) b.bandpass (sr, 2800.0, 1.4);   // bosse de présence ciblée (les graves ne bougent pas)
            envAtk = timeCoef (sr, 10.0f); envRel = timeCoef (sr, 200.0f);
            gAtk = timeCoef (sr, 60.0f); gRel = timeCoef (sr, 250.0f);
            gAtkCtl = timeCoef (sr / ctlLen, 60.0f); gRelCtl = timeCoef (sr / ctlLen, 250.0f);   // mêmes temps, en « control-rate »
            reset();
        }

        void reset()
        {
            std::fill (ring.begin(), ring.end(), 0.0f); w = 0;
            for (auto* b : { &scHp, &scLp, &vHp, &vLp }) b->reset();
            for (auto& b : bump) b.reset();
            scEnv = vEnv = 0.0f; boostDb = 0.0f; kNow = kStep = kTarget = 0.0f; ctl = 0; boostDisplay.store (0.0f); masking.store (0.0f);
        }

        // sc : canaux de l'instru (nullptr si rien n'est branché), delay : latence des modules d'avant
        void process (float* const* data, int nch, int n, const float* const* sc, int scCh, int delay, float amount01) noexcept
        {
            nch = std::min (nch, 2);   // bump : 2 canaux
            delay = juce::jlimit (0, mask - 1, delay);
            const bool active = sc != nullptr && scCh > 0 && amount01 > 0.0005f;
            if (! active && boostDb < 0.001f && kNow == 0.0f)
            {
                boostDisplay.store (0.0f); masking.store (0.0f);
                return;
            }
            float mMax = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                // ---- instru : bande 1–4 kHz, enveloppe, puis retard (à chaque échantillon : peu coûteux)
                float s = 0.0f;
                if (active) { s = sc[0][i]; if (scCh > 1) s = 0.5f * (s + sc[1][i]); }
                const float sb = scLp.process (scHp.process (s));
                const float s2 = sb * sb;
                scEnv = s2 > scEnv ? s2 + envAtk * (scEnv - s2) : s2 + envRel * (scEnv - s2);
                ring[(size_t) w] = scEnv; w = (w + 1) & mask;

                // ---- voix : même bande
                const float v = nch > 1 ? 0.5f * (data[0][i] + data[1][i]) : data[0][i];
                const float vb = vLp.process (vHp.process (v));
                const float v2 = vb * vb;
                vEnv = v2 > vEnv ? v2 + envAtk * (vEnv - v2) : v2 + envRel * (vEnv - v2);

                // ---- décision (log10 / pow) une fois tous les 16 échantillons ; le gain glisse en ligne droite entre deux
                if (ctl == 0)
                {
                    const float scD = ring[(size_t) ((w - 1 - delay) & mask)];
                    float target = 0.0f;
                    if (active)
                    {
                        const float vDb = 10.0f * std::log10 (vEnv + 1.0e-12f), sDb = 10.0f * std::log10 (scD + 1.0e-12f);
                        const float voiced = juce::jlimit (0.0f, 1.0f, (vDb + 60.0f) / 12.0f);   // la voix chante (> -60 dB dans la bande)
                        const float m = juce::jlimit (0.0f, 1.0f, (sDb - vDb + 9.0f) / 12.0f);  // instru à moins de 9 dB sous la voix → ça masque
                        mMax = std::max (mMax, m * voiced);
                        target = 5.0f * amount01 * m * voiced;
                    }
                    boostDb = target > boostDb ? target + gAtkCtl * (boostDb - target) : target + gRelCtl * (boostDb - target);
                    if (boostDb < 1.0e-4f) boostDb = 0.0f;
                    const float kNext = boostDb > 0.0f ? std::pow (10.0f, boostDb * 0.05f) - 1.0f : 0.0f;
                    kStep = (kNext - kNow) / (float) ctlLen; kTarget = kNext;
                }
                ctl = (ctl + 1) % ctlLen;
                kNow += kStep;
                if (ctl == 0) kNow = kTarget;   // fin de la rampe : valeur exacte (0 pile quand l'effet s'arrête)
                for (int c = 0; c < nch; ++c)
                {
                    const float x = data[c][i];
                    data[c][i] = x + kNow * bump[(size_t) c].process (x);
                }
            }
            boostDisplay.store (boostDb);
            masking.store (mMax);
        }

        std::atomic<float> boostDisplay { 0.0f }, masking { 0.0f };   // pour l'interface

    private:
        double sr = 48000.0;
        std::vector<float> ring; int mask = 0, w = 0;
        Biquad scHp, scLp, vHp, vLp;
        std::array<Biquad, 2> bump;
        float scEnv = 0, vEnv = 0, boostDb = 0, envAtk = 0.99f, envRel = 0.999f, gAtk = 0.999f, gRel = 0.999f;
        static constexpr int ctlLen = 16;
        float gAtkCtl = 0.99f, gRelCtl = 0.99f, kNow = 0.0f, kStep = 0.0f, kTarget = 0.0f;
        int ctl = 0;
    };
}
