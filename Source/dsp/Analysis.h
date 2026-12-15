#pragma once
#include "Common.h"

namespace t2f::dsp
{
    // Analyse de la voix : utilisée par l'indicateur PURITY (en continu, sur la
    // sortie) et par AI ASSIST (écoute de l'entrée pendant quelques secondes).
    class VoiceAnalyzer
    {
    public:
        struct Report
        {
            float noiseFloorDb = -90, voiceDb = -20, snrDb = 60;
            float mudRatio = 0, presenceRatio = 0, sibilanceRatio = 0, airRatio = 0, lowRatio = 0;
            float tailDb = -60;           // énergie juste après les fins de phrases (réverbération)
            float peakDb = -100, pitchHz = 0, voicedSeconds = 0;
        };

        void prepare (double sampleRate)
        {
            sr = sampleRate;
            frameLen = std::max (64, (int) (sr * 0.02));
            const double fr[5] = { 100.0, 280.0, 3500.0, 7000.0, 12000.0 };
            for (int b = 0; b < 5; ++b) for (auto& f : bp[(size_t) b]) f.bandpass (sr, std::min (fr[b], sr * 0.45), 1.0);
            reset();
        }

        void reset()
        {
            for (auto& a : bp) for (auto& f : a) f.reset();
            acc = {}; frameCount = 0; frameEnergy = 0; std::fill (std::begin (bandE), std::end (bandE), 0.0);
            voiceDb = -60; noiseDb = -60; prevLoud = false; tailFrames = 0; peak = 0;
            pitchSum = 0; pitchN = 0;
        }

        // pitchHz : hauteur détectée (0 si non voisé)
        void process (const float* L, const float* R, int n, float pitchHz) noexcept
        {
            for (int i = 0; i < n; ++i)
            {
                const float x = R != nullptr ? 0.5f * (L[i] + R[i]) : L[i];
                peak = std::max (peak, std::abs (x));
                frameEnergy += (double) x * x;
                for (int b = 0; b < 5; ++b) { const float y = bp[(size_t) b][0].process (x); bandE[b] += (double) y * y; }
                if (++frameCount >= frameLen) endFrame (pitchHz);
            }
        }

        // ---- en continu
        float purity() const noexcept { return purityValue; }
        float snrDb() const noexcept { return voiceDb - noiseDb; }

        // ---- apprentissage (AI ASSIST)
        void startLearning() { const juce::SpinLock::ScopedLockType sl (lock); acc = {}; learning = true; }
        void stopLearning()  { learning = false; }
        bool isLearning() const { return learning; }
        Report getReport() const
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            Report r;
            r.noiseFloorDb = noiseDb; r.voiceDb = voiceDb; r.snrDb = voiceDb - noiseDb;
            if (acc.voiced > 0)
            {
                const double t = std::max (1.0e-12, acc.total);
                r.lowRatio       = (float) (acc.band[0] / t);
                r.mudRatio       = (float) (acc.band[1] / t);
                r.presenceRatio  = (float) (acc.band[2] / t);
                r.sibilanceRatio = (float) (acc.band[3] / t);
                r.airRatio       = (float) (acc.band[4] / t);
            }
            r.tailDb = acc.tailN > 0 ? (float) (acc.tailSum / acc.tailN) : -60.0f;
            r.peakDb = gainToDb (acc.peak, -100.0f);
            r.pitchHz = acc.pitchN > 0 ? (float) (acc.pitchSum / acc.pitchN) : 0.0f;
            r.voicedSeconds = (float) (acc.voiced * frameLen / sr);
            return r;
        }

    private:
        void endFrame (float pitchHz) noexcept
        {
            const float db = powToDb ((float) (frameEnergy / frameCount), -120.0f);
            const float frameSec = (float) frameLen / (float) sr;

            // niveau de voix : suiveur de maximum (relâchement lent)
            voiceDb = db > voiceDb ? voiceDb + 0.5f * (db - voiceDb) : voiceDb - 2.0f * frameSec;
            // plancher de bruit : suiveur de minimum (remonte lentement)
            noiseDb = db < noiseDb ? db : noiseDb + 1.5f * frameSec;
            noiseDb = std::min (noiseDb, voiceDb);

            const bool loud = db > noiseDb + 12.0f && db > -70.0f;

            // PURITY : rapport signal/bruit, sifflantes et queue de réverbération
            const double tot = std::max (1.0e-12, frameEnergy);
            if (loud)
            {
                sib = 0.95f * sib + 0.05f * (float) (bandE[3] / tot);
            }
            if (prevLoud && ! loud) tailFrames = 1;
            if (tailFrames > 0 && tailFrames <= 8)
            {
                // 20 à 160 ms après la fin d'un son : énergie résiduelle
                tail = 0.9f * tail + 0.1f * juce::jlimit (0.0f, 1.0f, (db - noiseDb) / 30.0f);
                ++tailFrames;
            }
            const float snrScore = juce::jlimit (0.0f, 1.0f, (voiceDb - noiseDb - 12.0f) / 45.0f);
            const float sibScore = 1.0f - juce::jlimit (0.0f, 1.0f, (sib - 0.04f) / 0.25f);
            const float target = 100.0f * (0.62f * snrScore + 0.2f * sibScore + 0.18f * (1.0f - tail));
            if (voiceDb > -65.0f) purityValue += 0.05f * (target - purityValue);

            const juce::SpinLock::ScopedTryLockType tl (lock);
            if (learning && tl.isLocked())
            {
                acc.peak = std::max (acc.peak, peak);
                if (loud)
                {
                    ++acc.voiced;
                    acc.total += tot;
                    for (int b = 0; b < 5; ++b) acc.band[b] += bandE[b];
                    if (pitchHz > 0.0f) { acc.pitchSum += pitchHz; ++acc.pitchN; }
                }
                if (tailFrames > 1 && tailFrames <= 8) { acc.tailSum += db - voiceDb; ++acc.tailN; }
            }

            prevLoud = loud;
            frameEnergy = 0; frameCount = 0; peak = 0;
            std::fill (std::begin (bandE), std::end (bandE), 0.0);
        }

        struct Acc
        {
            double total = 0, band[5] {}, tailSum = 0, pitchSum = 0;
            long voiced = 0, tailN = 0, pitchN = 0;
            float peak = 0;
        } acc;

        std::array<std::array<Biquad, 1>, 5> bp;
        double sr = 48000.0, frameEnergy = 0, bandE[5] {}, pitchSum = 0;
        int frameLen = 960, frameCount = 0, tailFrames = 0;
        long pitchN = 0;
        float voiceDb = -60, noiseDb = -60, peak = 0, sib = 0.05f, tail = 0.2f, purityValue = 75.0f;
        bool prevLoud = false;
        std::atomic<bool> learning { false };
        mutable juce::SpinLock lock;
    };
}
