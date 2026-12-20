#pragma once
// Mode LOGICIEL AUTONOME : importer une voix et une prod, les écouter ensemble dans T2F, exporter en WAV 24 bits.
// Actif seulement dans l'application autonome (pas dans le VST3 / AU).
//  - fichiers décodés et convertis au débit de la carte son sur un fil d'arrière-plan, gardés en mémoire
//  - lecture sans verrou dans le traitement audio (pointeur atomique, ancien média libéré quand l'audio l'a lâché)
//  - la voix traverse toute la chaîne T2F ; la prod part en sidechain (UNMASK) puis est ajoutée à la sortie,
//    creusée légèrement vers 2,5 kHz quand la voix chante, et le tout passe dans un limiteur de sécurité à -1 dBTP
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "dsp/Common.h"
#include "dsp/Dynamics.h"

namespace t2f
{
    //==========================================================================
    struct Media
    {
        juce::AudioBuffer<float> voice, prod;         // au débit de la carte son
        juce::AudioBuffer<float> voiceSrc, prodSrc;   // fichiers d'origine (pour l'export et l'analyse)
        double voiceSrcSr = 0.0, prodSrcSr = 0.0, deviceSr = 48000.0;
        juce::String voiceName, prodName;
        juce::int64 length = 0;                       // en échantillons (carte son)
        void updateLength() { length = std::max (voice.getNumSamples(), prod.getNumSamples()); }
    };

    //==========================================================================
    // Creusage de la prod piloté par la voix + limiteur final (utilisé en lecture et à l'export)
    class ProdMixer
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            for (auto& b : bp) { b.bandpass (sr, 2500.0, 1.0); b.reset(); }
            env.set (sr, 10.0f, 200.0f); env.reset();
            cutDb = 0.0f; cutCoef = t2f::dsp::timeCoef (sr / 16.0, 30.0f); ctl = 0; k = 0.0f;
            lim.prepare (sr); lim.setParams (-1.0f, 80.0f, 0.0f);
        }
        int latency() const { return lim.getLatency(); }
        void reset() { for (auto& b : bp) b.reset(); env.reset(); cutDb = 0; k = 0; ctl = 0; lim.reset(); }

        // out : voix traitée (modifiée en place) ; prod : prod alignée sur la voix ; addProd = mix complet
        void process (float* const* out, int nch, const float* const* prod, int n, float prodGain, float carve01, bool addProd) noexcept
        {
            nch = std::min (nch, 2);
            for (int i = 0; i < n; ++i)
            {
                float v = 0.0f;
                for (int c = 0; c < nch; ++c) v = std::max (v, std::abs (out[c][i]));
                const float e = env.process (v * v);
                if (ctl == 0)
                {
                    const float vDb = 10.0f * std::log10 (e + 1.0e-12f);
                    const float target = -3.0f * carve01 * juce::jlimit (0.0f, 1.0f, (vDb + 45.0f) / 15.0f);   // -3 dB max quand ça chante
                    cutDb = target + cutCoef * (cutDb - target);
                    k = t2f::dsp::dbToGain (cutDb) - 1.0f;
                }
                ctl = (ctl + 1) & 15;
                if (addProd)
                    for (int c = 0; c < nch; ++c)
                    {
                        float p = prod[c][i] * prodGain;
                        p += k * bp[(size_t) c].process (p);
                        out[c][i] += p;
                    }
            }
            lim.process (out, nch, n);
        }
        float currentCutDb() const { return cutDb; }

    private:
        double sr = 48000.0;
        std::array<t2f::dsp::Biquad, 2> bp;
        t2f::dsp::Envelope env;
        float cutDb = 0.0f, cutCoef = 0.99f, k = 0.0f;
        int ctl = 0;
        t2f::dsp::TruePeakLimiter lim;
    };

    //==========================================================================
    struct AutoMixResult
    {
        bool ok = false, swapped = false;
        double bpm = 0.0, beatOffset = 0.0;
        int keyRoot = -1; bool minor = false; float keyConfidence = 0.0f;
        float prodLufs = -100.0f, voiceOutLufs = -100.0f, prodGainDb = 0.0f, riderTargetDb = -18.0f;
        juce::String message;
    };

    //==========================================================================
    class StandaloneEngine
    {
    public:
        StandaloneEngine();
        ~StandaloneEngine();

        void setEnabled (bool e) { enabled = e; }
        bool isEnabled() const { return enabled; }
        void prepare (double sampleRate, int maxBlock);

        // ---- traitement audio (aucun verrou, aucune allocation)
        bool beginBlock (float* const* io, int nch, int n, double& bpm, double& ppq, bool& playing) noexcept;
        const float* const* sidechain() const noexcept { return scPtr; }
        void endBlock (float* const* io, int nch, int n, int procLatency) noexcept;

        // ---- interface (fil principal)
        enum class Slot { voice, prod, autoDetect };
        // chargement en arrière-plan ; done(message) est appelé sur le fil principal
        void loadFiles (const juce::StringArray& paths, Slot slot, std::function<void (juce::String)> done);
        void play()  { if (cHasVoice.load() || cHasProd.load()) playing = true; }
        void pause() { playing = false; }
        void stop()  { playing = false; pos = 0; }
        void seek (double frac01);
        void swapTracks();
        bool hasVoice() const;
        bool hasProd() const;
        juce::String voiceName() const;
        juce::String prodName() const;
        double lengthSec() const;
        double positionSec() const { return (double) pos.load() / sr; }
        bool busy() const { return jobRunning.load(); }

        // export WAV 24 bits (mix complet ou voix seule) ; state = état du plugin (réglages + piste FX)
        void exportWav (const juce::File& out, bool fullMix, const juce::MemoryBlock& state, std::function<void (bool, juce::String)> done);
        // analyse IA : voix / prod, BPM, tonalité, équilibrage
        void autoMix (const juce::MemoryBlock& state, std::function<void (AutoMixResult)> done);

        // versions synchrones (utilisées par les fils d'arrière-plan et les essais)
        juce::String loadNow (const juce::StringArray& paths, Slot slot);
        bool exportNow (const juce::File& out, bool fullMix, const juce::MemoryBlock& state, juce::String& err);
        AutoMixResult autoMixNow (const juce::MemoryBlock& state);
        // pour les essais : installer directement des sons déjà en mémoire
        void setMediaForTest (const juce::AudioBuffer<float>& voice, const juce::AudioBuffer<float>& prod, double srcSr);

        std::atomic<bool> playing { false }, loop { false };
        std::atomic<juce::int64> pos { 0 };
        std::atomic<float> prodGainDb { 0.0f }, syncMs { 0.0f }, carve { 0.0f };
        std::atomic<bool> monitorProd { true };
        std::atomic<double> bpmA { 120.0 }, beatOffset { 0.0 };
        std::atomic<float> progress { 0.0f };   // export / analyse en cours (0..1)

    private:
        static float sampleAt (const juce::AudioBuffer<float>& b, int c, juce::int64 idx) noexcept
        {
            if (idx < 0 || idx >= b.getNumSamples() || b.getNumChannels() == 0) return 0.0f;
            return b.getSample (std::min (c, b.getNumChannels() - 1), (int) idx);
        }
        static juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& in, double from, double to);
        bool decode (const juce::File& f, juce::AudioBuffer<float>& out, double& rate, juce::String& err);
        void install (std::unique_ptr<Media> m);
        void runJob (std::function<void()> job);

        bool enabled = false;
        double sr = 48000.0;
        int maxBlk = 512;
        std::atomic<Media*> media { nullptr };
        Media* cur = nullptr;   // média utilisé pendant le bloc audio en cours
        std::atomic<juce::uint64> blockCounter { 0 };
        juce::AudioBuffer<float> scBuf, prodAligned;
        const float* scPtr[2] { nullptr, nullptr };
        ProdMixer mixer;
        juce::AudioFormatManager formats;
        juce::ThreadPool pool { 1 };
        std::atomic<bool> jobRunning { false };
        juce::CriticalSection mediaLock;   // entre les travaux d'arrière-plan seulement (jamais l'audio, jamais l'interface)
        // ce que l'interface lit (copié à chaque changement de média : l'interface ne touche jamais au média lui-même)
        juce::SpinLock nameLock;
        juce::String cVoiceName, cProdName;
        std::atomic<bool> cHasVoice { false }, cHasProd { false };
        std::atomic<juce::int64> cLength { 0 };

        JUCE_DECLARE_NON_COPYABLE (StandaloneEngine)
    };
}
