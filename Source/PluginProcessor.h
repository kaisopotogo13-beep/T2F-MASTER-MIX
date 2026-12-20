#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"
#include "dsp/Common.h"
#include "dsp/DeClickPlosive.h"
#include "dsp/Denoiser.h"
#include "dsp/SpectralCleaner.h"
#include "dsp/Dynamics.h"
#include "dsp/Effects.h"
#include "dsp/PitchTune.h"
#include "dsp/Analysis.h"
#include "dsp/AiFx.h"
#include "dsp/Radio.h"
#include "dsp/Demon.h"
#include "dsp/Unmask.h"
#include "StandaloneEngine.h"
#include "FxTrack.h"

// Tampon circulaire sans verrou : audio -> interface (spectre)
struct ScopeFifo
{
    static constexpr int size = 8192;
    float data[size] {};
    std::atomic<int> writePos { 0 };
    void push (const float* L, const float* R, int n) noexcept
    {
        int w = writePos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) { data[w] = R != nullptr ? 0.5f * (L[i] + R[i]) : L[i]; w = (w + 1) & (size - 1); }
        writePos.store (w, std::memory_order_release);
    }
    void read (float* out, int n) const noexcept
    {
        const int w = writePos.load (std::memory_order_acquire);
        const int s = (w - n + size) & (size - 1);
        for (int i = 0; i < n; ++i) out[i] = data[(s + i) & (size - 1)];
    }
};

// Valeurs affichées par l'interface (écrites par l'audio, lues à 60 i/s)
struct Meters
{
    std::atomic<float> inPeak[2] { {0.0f}, {0.0f} }, outPeak[2] { {0.0f}, {0.0f} };
    std::atomic<float> compInPeak { 0.0f }, compOutPeak[2] { {0.0f}, {0.0f} };
    std::atomic<float> inLufs { -100.0f }, outLufs { -100.0f }, outLufsM { -100.0f };
    std::atomic<float> compGr { 0.0f }, limGr { 0.0f }, deessDb { 0.0f }, plosive { 0.0f };
    std::atomic<float> denoiseRed { 0.0f }, derevRed { 0.0f }, resRed { 0.0f }, vad { 0.0f };
    std::atomic<float> purity { 75.0f }, pitchHz { 0.0f }, autoGainDb { 0.0f };
    std::atomic<int> clicks { 0 };
    std::array<std::atomic<float>, 3> deqApplied { std::atomic<float> {0.0f}, std::atomic<float> {0.0f}, std::atomic<float> {0.0f} };
};

class T2FMasterMixProcessor : public juce::AudioProcessor
{
public:
    T2FMasterMixProcessor();
    ~T2FMasterMixProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                       { return true; }
    const juce::String getName() const override           { return JucePlugin_Name; }
    bool acceptsMidi() const override                     { return false; }
    bool producesMidi() const override                    { return false; }
    bool isMidiEffect() const override                    { return false; }
    double getTailLengthSeconds() const override          { return 5.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override                      { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override;

    juce::UndoManager undo { 30000, 60 };
    juce::AudioProcessorValueTreeState apvts;

    // ---- préréglages, A/B
    static juce::StringArray presetNames();
    static juce::String presetCategory (int index);
    void loadPreset (int index);
    int currentPreset = 0;
    void selectAB (int slot);        // 0 = A, 1 = B
    int currentAB = 0;

    // ---- AI ASSIST
    void startAssist();
    bool isAssistRunning() const     { return assistRunning.load(); }
    float assistProgress() const;    // 0..1
    juce::String assistMessage;      // résumé affiché après l'analyse
    void finishAssistIfReady();      // appelé par l'interface (fil principal)
    std::function<juce::int64()> clock = [] { return juce::Time::currentTimeMillis(); };   // horloge (remplaçable pour le rendu vidéo)

    // ---- pour l'interface
    Meters meters;
    ScopeFifo scope, inScope;
    std::atomic<float> cpuLoad { 0.0f };
    const t2f::dsp::SpectralCleaner& spectral() const { return spectralCleaner; }
    const t2f::dsp::DynamicEQ& dynEq() const { return dynamicEq; }
    float unmaskBoostDb() const { return unmask.boostDisplay.load(); }
    float riderGainDb() const { return rider.meterDb.load(); }
    float unmaskConflict() const { return unmask.masking.load(); }
    std::atomic<bool> sidechainConnected { false };
    double getCurrentSampleRate() const { return sr; }
    int getTotalLatency() const { return totalLatency; }
    void getAiDisplay (t2f::dsp::AiFx::Display& d) const { aifx.getDisplay (d); }
    int getOversampling() const { return osActive; }
    t2f::FxTrack fxTrack;   // PISTE FX (effets posés à la main sur les mesures)

private:
    void readParameters();
    int computeLatency (bool live, int osIndex, bool ai) const;
    void applyAssistReport (const t2f::dsp::VoiceAnalyzer::Report&);

    struct P { std::atomic<float>* v = nullptr; float get() const { return v->load(); } };
    P pBypass, pProfile, pHeavy, pHarm, pLive, pDn, pDeess, pDeessF, pDrv, pDrvDamp, pDeclickOn, pDeclick, pPlosive,
      pResL, pResM, pResH, pClarity, pTune, pScale, pFormant, pSatMode, pSatDrive, pRevMix, pSize, pDelay, pWidth,
      pVoices, pSpread, pDetune, pAir, pCompAmt, pRatio, pAtk, pRel, pDeqDyn, pDeqShelf, pF1, pG1, pF2, pG2, pF3, pG3,
      pCeil, pLimRel, pLimDrive, pOs, pAutoGain,
      pAiOn, pAiAmt, pAiRate, pBvOn, pBvMode, pBvLen, pBvDecay, pBvTone, pBvLevel,
      pRvOn, pRvMode, pRvLen, pRvPos, pRvVerb, pRvLevel,
      pEcOn, pEcMode, pEcStyle, pEcSync, pEcDiv, pEcMs, pEcFb, pEcLevel, pEcPing, pEcLow, pEcHigh, pEcDuck,
      pStOn, pStTarget, pStDiv, pStRep, pStFb, pStFx, pStLevel,
      pBvTrig, pRvTrig, pEcTrig, pStTrig, pRadioOn, pRadioTrig, pBypClean, pBypPitch, pBypDyn, pBypSpace, pBypFinal, pCompMix, pTuneKey, pTuneType, pRetune, pHuman, pTsTrig, pTsLen, pTsCurve, pPanOn, pPanTrig, pPanDiv, pPanDepth, pRefTrig, pRefSpread, pRefReverb, pRefWidth, pRefAir, pRefDrive, pRadioType, pRadioMix, pRadioDrive, pRadioNoise,
      pEnEcho, pEnBlue, pEnStutter, pEnTape, pEnDemon, pEnRadio, pTsMix, pTsDepth, pStGrid, pStPattern, pDemonTrig, pDemonPitch, pDemonMix, pDemonDrive,
      pUnmask, pSatMix, pDblMix, pSpaceMix, pChain, pAdOn, pAdTrig, pAdDiv, pAdLevel, pAdVerb, pAdWidth, pEnAdlib,
      pRider, pRiderTarget;

    double sr = 48000.0;
    double chunkPpqOffset = 0.0;   // décalage de position quand l'hôte envoie un très grand bloc
    int trackBits = 0, trackBitsAi = 0;
    int curBlock = 0;
    juce::SmoothedValue<float> refrainSm;   // 0 = couplet, 1 = refrain (transition 150 ms)
    int maxBlock = 512, totalLatency = 0;

    t2f::dsp::DeClickPlosive declick;
    t2f::dsp::NeuralDenoiser denoiser;
    t2f::dsp::SpectralCleaner spectralCleaner;
    t2f::dsp::DeEsser deesser;
    t2f::dsp::Clarity clarity;
    t2f::dsp::PitchTune pitch;
    t2f::dsp::Saturation saturation;
    t2f::dsp::Doubler doubler;
    t2f::dsp::OptoCompressor comp;
    t2f::dsp::DynamicEQ dynamicEq;
    t2f::dsp::AirShine air;
    t2f::dsp::VocalSpace space;
    t2f::dsp::AiFx aifx;
    t2f::dsp::RadioFx radio;
    t2f::dsp::DemonFx demon;
    t2f::dsp::Unmask unmask;
    t2f::dsp::VocalRider rider;
public:
    // mode logiciel autonome : import voix + prod, lecture, export (inactif dans le VST3 / AU)
    t2f::StandaloneEngine engine;
private:
    int fxEnableMask() const noexcept;
    t2f::dsp::TruePeakLimiter limiter;
    t2f::dsp::LoudnessMeter inLoud, preLoud, outLoud;
    t2f::dsp::VoiceAnalyzer inAnalyzer, outAnalyzer;

    // chemin direct retardé (bypass), même latence que le traitement
    std::array<t2f::dsp::DelayLine, 2> dryDelay;
    juce::AudioBuffer<float> dryBuf, aiSide;

    // changements qui modifient la latence : fondu, bascule, fondu
    bool liveActive = false;
    int osActive = 2;
    bool aiActive = false;
    int fadeState = 0;          // 0 = normal, 1 = fondu de sortie en cours, 2 = silence le temps de vider les modules (nouvel ordre)
    int holdSamples = 0;
    bool engineBlock = false;
    juce::SmoothedValue<float> modeFade;   // fondu de bascule (10 ms, indépendant de la taille du bloc)

    // bypass d'un grand module : fondu entre le traité et le direct retardé de la latence du module
    struct GroupBypass
    {
        std::array<t2f::dsp::DelayLine, 2> d;
        juce::SmoothedValue<float> wet;
        void prepare (double sr, int maxLat) { for (auto& x : d) x.prepare (maxLat); wet.reset (sr, 0.03); wet.setCurrentAndTargetValue (1.0f); }
        void reset() { for (auto& x : d) x.reset(); }
        void capture (float* const* data, int nch, int n) noexcept { for (int c = 0; c < nch; ++c) for (int i = 0; i < n; ++i) d[(size_t) c].push (data[c][i]); }
        // amount : MIX du module (1 = 100 % traité) ; bypass = 0 ; transitions lissées (30 ms)
        void mix (float* const* data, int nch, int n, int lat, bool bypassed, float amount = 1.0f) noexcept
        {
            wet.setTargetValue (bypassed ? 0.0f : juce::jlimit (0.0f, 1.0f, amount));
            if (! wet.isSmoothing() && wet.getCurrentValue() >= 1.0f) return;
            for (int i = 0; i < n; ++i)
            {
                const float w = wet.getNextValue();
                for (int c = 0; c < nch; ++c) data[c][i] = w * data[c][i] + (1.0f - w) * d[(size_t) c].tap (lat + n - 1 - i);
            }
        }
    };
    GroupBypass gbClean, gbPitch, gbSat, gbComp, gbEq, gbSpace, gbFinal, mixDbl, mixSpace;
    // ordre des 5 grands blocs (RESTORE, PITCH, SATURATION, COMPRESSEUR, EQ / AIR) : tableau fixe, changé pendant un fondu
    std::array<int, 5> activeOrder { 0, 1, 2, 3, 4 };
    int activeOrderIdx = 0;
    void runBlock (int block, juce::AudioBuffer<float>& buffer, float* const* data, int nch, int n,
                   const float* const* sc, int scCh, int& latSoFar) noexcept;
    juce::SmoothedValue<float> bypassSm, autoGainSm;
    float autoGainDb = 0.0f;
    int limiterLookahead = 0;

    // AI ASSIST
    std::atomic<bool> assistRunning { false };
    juce::int64 assistStartMs = 0;
    static constexpr int assistDurationMs = 6000;

    // A/B
    juce::ValueTree abSlots[2];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (T2FMasterMixProcessor)
};
