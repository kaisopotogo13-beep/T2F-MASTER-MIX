#include "PluginProcessor.h"
#include "License.h"
#include "PluginEditor.h"

using namespace t2f;

//==============================================================================
T2FMasterMixProcessor::T2FMasterMixProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),   // l'instru (optionnel) pour UNMASK
      apvts (*this, &undo, "T2FMasterMix", createParameterLayout())
{
    auto bind = [this] (P& p, const char* id) { p.v = apvts.getRawParameterValue (id); jassert (p.v != nullptr); };
    bind (pBypass, pid::bypass); bind (pProfile, pid::voiceProfile); bind (pHeavy, pid::heavyCleanse);
    bind (pHarm, pid::harmonicRec); bind (pLive, pid::liveMonitor);
    bind (pDn, pid::dnAmount); bind (pDeess, pid::deessAmount); bind (pDeessF, pid::deessFreq);
    bind (pDrv, pid::drvAmount); bind (pDrvDamp, pid::drvDamp); bind (pDeclickOn, pid::declickOn);
    bind (pDeclick, pid::declickSens); bind (pPlosive, pid::plosiveSens);
    bind (pResL, pid::resLow); bind (pResM, pid::resMid); bind (pResH, pid::resHigh); bind (pClarity, pid::clarity);
    bind (pTune, pid::tuneAmount); bind (pScale, pid::tuneScale); bind (pFormant, pid::formant);
    bind (pSatMode, pid::satMode); bind (pSatDrive, pid::satDrive);
    bind (pRevMix, pid::reverbMix); bind (pSize, pid::spaceSize); bind (pDelay, pid::spaceDelay); bind (pWidth, pid::spaceWidth);
    bind (pVoices, pid::dblVoices); bind (pSpread, pid::dblSpread); bind (pDetune, pid::dblDetune); bind (pAir, pid::air);
    bind (pCompAmt, pid::compAmount); bind (pRatio, pid::compRatio); bind (pAtk, pid::compAttack); bind (pRel, pid::compRelease);
    bind (pDeqDyn, pid::deqDynamic); bind (pDeqShelf, pid::deq3Shelf);
    bind (pF1, pid::deq1Freq); bind (pG1, pid::deq1Gain); bind (pF2, pid::deq2Freq); bind (pG2, pid::deq2Gain);
    bind (pF3, pid::deq3Freq); bind (pG3, pid::deq3Gain);
    bind (pCeil, pid::limCeiling); bind (pLimRel, pid::limRelease); bind (pLimDrive, pid::limDrive);
    bind (pOs, pid::oversampling); bind (pAutoGain, pid::autoGain);
    bind (pAiOn, pid::aiOn); bind (pAiAmt, pid::aiAmount); bind (pAiRate, pid::aiRate);
    bind (pBvOn, pid::bvOn); bind (pBvMode, pid::bvMode); bind (pBvLen, pid::bvLength); bind (pBvDecay, pid::bvDecay);
    bind (pBvTone, pid::bvTone); bind (pBvLevel, pid::bvLevel);
    bind (pRvOn, pid::rvOn); bind (pRvMode, pid::rvMode); bind (pRvLen, pid::rvLength); bind (pRvPos, pid::rvPosition);
    bind (pRvVerb, pid::rvReverb); bind (pRvLevel, pid::rvLevel);
    bind (pEcOn, pid::ecOn); bind (pEcMode, pid::ecMode); bind (pEcStyle, pid::ecStyle); bind (pEcSync, pid::ecSync);
    bind (pEcDiv, pid::ecDiv); bind (pEcMs, pid::ecTimeMs); bind (pEcFb, pid::ecFeedback); bind (pEcLevel, pid::ecLevel);
    bind (pEcPing, pid::ecPingPong); bind (pEcLow, pid::ecLowCut); bind (pEcHigh, pid::ecHighCut); bind (pEcDuck, pid::ecDuck);
    bind (pStOn, pid::stOn); bind (pStTarget, pid::stTarget); bind (pStDiv, pid::stDiv); bind (pStRep, pid::stRepeats);
    bind (pStFb, pid::stDecay); bind (pStFx, pid::stFx); bind (pStLevel, pid::stLevel);
    bind (pBvTrig, pid::bvTrig); bind (pRvTrig, pid::rvTrig); bind (pEcTrig, pid::ecTrig); bind (pStTrig, pid::stTrig);
    bind (pRadioOn, pid::radioOn); bind (pRadioTrig, pid::radioTrig);
    bind (pBypClean, pid::bypClean); bind (pBypPitch, pid::bypPitch); bind (pBypDyn, pid::bypDyn); bind (pBypSpace, pid::bypSpace);
    bind (pBypFinal, pid::bypFinal); bind (pCompMix, pid::compMix);
    bind (pRefTrig, pid::refTrig); bind (pRefSpread, pid::refSpread); bind (pRefReverb, pid::refReverb);
    bind (pRefWidth, pid::refWidth); bind (pRefAir, pid::refAir); bind (pRefDrive, pid::refDrive);
    bind (pEnEcho, pid::enEcho); bind (pEnBlue, pid::enBlue); bind (pEnStutter, pid::enStutter); bind (pEnTape, pid::enTape);
    bind (pEnDemon, pid::enDemon); bind (pEnRadio, pid::enRadio); bind (pTsMix, pid::tsMix); bind (pTsDepth, pid::tsDepth); bind (pStGrid, pid::stGrid); bind (pStPattern, pid::stPattern);
    bind (pDemonTrig, pid::demonTrig); bind (pDemonPitch, pid::demonPitch); bind (pDemonMix, pid::demonMix); bind (pDemonDrive, pid::demonDrive);
    bind (pTsTrig, pid::tsTrig); bind (pTsLen, pid::tsLen); bind (pTsCurve, pid::tsCurve);
    bind (pPanOn, pid::panOn); bind (pPanTrig, pid::panTrig); bind (pPanDiv, pid::panDiv); bind (pPanDepth, pid::panDepth);
    bind (pTuneKey, pid::tuneKey); bind (pTuneType, pid::tuneType); bind (pRetune, pid::tuneRetune); bind (pHuman, pid::tuneHumanize); bind (pRadioType, pid::radioType); bind (pRadioMix, pid::radioMix);
    bind (pRadioDrive, pid::radioDrive); bind (pRadioNoise, pid::radioNoise);
    bind (pUnmask, pid::unmask); bind (pSatMix, pid::satMix); bind (pDblMix, pid::dblMix); bind (pSpaceMix, pid::spaceMix); bind (pChain, pid::chainOrder);
    bind (pAdOn, pid::adOn); bind (pAdTrig, pid::adTrig); bind (pAdDiv, pid::adDiv); bind (pAdLevel, pid::adLevel); bind (pAdVerb, pid::adVerb);
    bind (pAdWidth, pid::adWidth); bind (pEnAdlib, pid::enAdlib);
    bind (pRider, pid::rider); bind (pRiderTarget, pid::riderTarget);
    engine.setEnabled (wrapperType == wrapperType_Standalone);

    loadPreset (0);
    undo.clearUndoHistory();
    abSlots[0] = apvts.copyState();
    abSlots[1] = apvts.copyState();
}

bool T2FMasterMixProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (out != layouts.getMainInputChannelSet()) return false;
    // sidechain : débranché, mono ou stéréo
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

juce::AudioProcessorParameter* T2FMasterMixProcessor::getBypassParameter() const
{
    return apvts.getParameter (pid::bypass);
}

//==============================================================================
int T2FMasterMixProcessor::computeLatency (bool live, int osIndex, bool ai) const
{
    // Live Monitor : aucun module à anticipation, suréchantillonnage 1x, limiteur sans anticipation → 0 échantillon
    if (live) return 0;
    juce::ignoreUnused (osIndex);
    int l = declick.getLatency() + limiterLookahead + denoiser.getLatency() + spectralCleaner.getLatency() + pitch.getLatency();
    l += saturation.getLatency();
    if (ai) l += aifx.getLatency();
    return l;
}

void T2FMasterMixProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = std::max (1, samplesPerBlock);

    declick.prepare (sr, maxBlock);
    denoiser.prepare (sr, maxBlock);
    spectralCleaner.prepare (sr);
    deesser.prepare (sr);
    clarity.prepare (sr);
    pitch.prepare (sr);
    saturation.prepare (sr, maxBlock);
    doubler.prepare (sr);
    comp.prepare (sr);
    dynamicEq.prepare (sr);
    air.prepare (sr);
    space.prepare (sr, maxBlock);
    aifx.prepare (sr, maxBlock);
    radio.prepare (sr);
    demon.prepare (sr);
    limiter.prepare (sr);
    inLoud.prepare (sr); preLoud.prepare (sr); outLoud.prepare (sr);
    inAnalyzer.prepare (sr); outAnalyzer.prepare (sr);

    liveActive = pLive.get() > 0.5f;
    osActive = liveActive ? 0 : (int) pOs.get();
    limiter.setSoftOnly (false);
    limiterLookahead = limiter.getLatency();
    limiter.setSoftOnly (liveActive);
    modeFade.reset (sr, 0.01); modeFade.setCurrentAndTargetValue (1.0f);
    refrainSm.reset (sr, 0.15); refrainSm.setCurrentAndTargetValue (0.0f);
    aiActive = pAiOn.get() > 0.5f || fxTrack.hasAiBlocks();
    saturation.setOversampling (osActive);
    fadeState = 0;

    // le délai du chemin direct doit couvrir la plus grande latence possible
    int maxLat = 0;
    for (int os = 0; os < 4; ++os)
    {
        saturation.setOversampling (os);
        maxLat = std::max (maxLat, computeLatency (false, os, true));
    }
    saturation.setOversampling (osActive);
    for (auto& d : dryDelay) d.prepare (maxLat + maxBlock + 16);
    for (auto* g : { &gbClean, &gbPitch, &gbSat, &gbComp, &gbEq, &gbSpace, &gbFinal, &mixDbl, &mixSpace }) g->prepare (sr, maxLat + maxBlock + 16);
    unmask.prepare (sr, maxLat + maxBlock + 16);
    rider.prepare (sr);
    engine.prepare (sr, maxBlock);
    activeOrderIdx = juce::jlimit (0, 119, juce::roundToInt (pChain.get()));
    activeOrder = t2f::chainFromIndex (activeOrderIdx);
    dryBuf.setSize (2, maxBlock, false, true, true);
    aiSide.setSize (1, maxBlock, false, true, true);

    totalLatency = computeLatency (liveActive, osActive, aiActive);
    setLatencySamples (totalLatency);

    bypassSm.reset (sr, 0.04); bypassSm.setCurrentAndTargetValue (pBypass.get() > 0.5f ? 1.0f : 0.0f);
    autoGainSm.reset (sr, 0.05); autoGainSm.setCurrentAndTargetValue (1.0f);
    autoGainDb = 0.0f;

    readParameters();
}

void T2FMasterMixProcessor::readParameters()
{
    const auto prof = dsp::getProfile ((int) pProfile.get());

    declick.setParams (pDeclickOn.get() > 0.5f, pDeclick.get() * 0.01f, pPlosive.get() * 0.01f, prof.plosiveFreq);
    denoiser.setParams (pDn.get() * 0.01f, pHeavy.get() > 0.5f);
    spectralCleaner.setParams (pDrv.get() * 0.01f * (pHeavy.get() > 0.5f ? 1.2f : 1.0f), pDrvDamp.get() * 0.01f,
                               pResL.get() * 0.01f, pResM.get() * 0.01f, pResH.get() * 0.01f);
    deesser.setParams (pDeess.get() * 0.01f, pDeessF.get());
    clarity.setParams (pClarity.get() * 0.01f, prof, pHarm.get() > 0.5f, denoiser.reduction);
    pitch.setScale ((int) pTuneKey.get(), t2f::tuneTypeMask ((int) pTuneType.get()));
    pitch.setStyle (pRetune.get() > 100.5f ? -1.0f : pRetune.get(), pHuman.get() * 0.01f);
    pitch.setParams (pTune.get() * 0.01f, (int) pScale.get(), pFormant.get(), prof.f0Min, prof.f0Max);
    // ---- couplet / refrain : dans une zone REFRAIN, la voix s'ouvre (plus large, plus d'espace, plus d'air)
    refrainSm.setTargetValue ((pRefTrig.get() > 0.5f || (trackBitsAi & 128) != 0) ? 1.0f : 0.0f);
    const float rf = refrainSm.skip (curBlock);
    auto clamp01 = [] (float v) { return juce::jlimit (0.0f, 1.0f, v); };
    saturation.setParams ((int) pSatMode.get(), clamp01 ((pSatDrive.get() + rf * pRefDrive.get()) * 0.01f));
    doubler.setParams ((int) std::round (pVoices.get()), clamp01 ((pSpread.get() + rf * pRefSpread.get()) * 0.01f), pDetune.get());
    comp.setParams (pCompAmt.get() * 0.01f, pRatio.get(), pAtk.get(), pRel.get());
    comp.setMix (pCompMix.get() * 0.01f);
    dynamicEq.setParams (pDeqDyn.get() > 0.5f, pDeqShelf.get() > 0.5f,
                         { pF1.get(), pF2.get(), pF3.get() }, { pG1.get(), pG2.get(), pG3.get() });
    air.setParams (clamp01 ((pAir.get() + rf * pRefAir.get()) * 0.01f));
    space.setParams (clamp01 ((pRevMix.get() + rf * pRefReverb.get()) * 0.01f), pSize.get() * 0.01f, pDelay.get() * 0.01f,
                     clamp01 ((pWidth.get() + rf * pRefWidth.get()) * 0.01f));
    limiter.setParams (pCeil.get(), pLimRel.get(), pLimDrive.get());
    // LED des cartes : un effet éteint ne joue ni ses blocs peints ni ses déclencheurs
    const int en = fxEnableMask();
    demon.setParams ((en & 256) != 0 && (pDemonTrig.get() > 0.5f || (trackBitsAi & 256) != 0), pDemonPitch.get(), pDemonMix.get() * 0.01f, pDemonDrive.get() * 0.01f);
    radio.setParams ((en & 16) != 0 && (pRadioOn.get() > 0.5f || pRadioTrig.get() > 0.5f || (trackBitsAi & 16) != 0), (int) pRadioType.get(), pRadioMix.get() * 0.01f, pRadioDrive.get() * 0.01f, pRadioNoise.get() * 0.01f);
    {
        t2f::dsp::AiFx::Settings a;
        a.on = pAiOn.get() > 0.5f; a.amount = pAiAmt.get() * 0.01f; a.rate = (int) pAiRate.get();
        if (! a.on && fxTrack.hasAiBlocks()) { a.on = true; a.rate = 4; }   // AI FX coupé : seulement les blocs de la PISTE FX
        a.bvOn = pBvOn.get() > 0.5f && pEnBlue.get() > 0.5f; a.bvMode = (int) pBvMode.get(); a.bvLen = (int) pBvLen.get();
        a.bvDecay = pBvDecay.get() * 0.01f; a.bvTone = pBvTone.get() * 0.01f; a.bvLevel = pBvLevel.get() * 0.01f;
        a.rvOn = pRvOn.get() > 0.5f && pEnBlue.get() > 0.5f; a.rvMode = (int) pRvMode.get(); a.rvLen = (int) pRvLen.get(); a.rvPos = (int) pRvPos.get();
        a.rvVerb = pRvVerb.get() * 0.01f; a.rvLevel = pRvLevel.get() * 0.01f;
        a.ecOn = pEcOn.get() > 0.5f && pEnEcho.get() > 0.5f; a.ecMode = (int) pEcMode.get(); a.ecStyle = (int) pEcStyle.get(); a.ecSync = pEcSync.get() > 0.5f;
        a.ecDiv = (int) pEcDiv.get(); a.ecMs = pEcMs.get(); a.ecFb = pEcFb.get() * 0.01f; a.ecLevel = pEcLevel.get() * 0.01f;
        a.ecPing = pEcPing.get() > 0.5f; a.ecLow = pEcLow.get(); a.ecHigh = pEcHigh.get(); a.ecDuck = pEcDuck.get() > 0.5f;
        a.stOn = pStOn.get() > 0.5f && pEnStutter.get() > 0.5f; a.stTarget = (int) pStTarget.get(); a.stDiv = (int) pStDiv.get();
        a.stRepeats = juce::roundToInt (pStRep.get()); a.stFb = pStFb.get() * 0.01f; a.stFx = (int) pStFx.get(); a.stLevel = pStLevel.get() * 0.01f;
        a.tsLen = (int) pTsLen.get(); a.tsCurve = pTsCurve.get() * 0.01f; a.tsMix = pTsMix.get() * 0.01f; a.tsDepth = pTsDepth.get() * 0.01f;
        a.stGrid = (int) pStGrid.get(); a.stPattern = juce::roundToInt (pStPattern.get());
        a.panOn = pPanOn.get() > 0.5f; a.panDiv = (int) pPanDiv.get(); a.panDepth = pPanDepth.get() * 0.01f;
        a.adOn = pAdOn.get() > 0.5f && pEnAdlib.get() > 0.5f; a.adDiv = (int) pAdDiv.get(); a.adLevel = pAdLevel.get() * 0.01f;
        a.adVerb = pAdVerb.get() * 0.01f; a.adWidth = pAdWidth.get() * 0.01f;
        aifx.setSettings (a);
        aifx.setTriggers (((pBvTrig.get() > 0.5f ? 1 : 0) | (pRvTrig.get() > 0.5f ? 2 : 0) | (pEcTrig.get() > 0.5f ? 4 : 0) | (pStTrig.get() > 0.5f ? 8 : 0)
                          | (pTsTrig.get() > 0.5f ? 32 : 0) | (pPanTrig.get() > 0.5f ? 64 : 0) | (pAdTrig.get() > 0.5f ? 512 : 0)
                          | (trackBitsAi & (15 | 32 | 64 | 512))) & en);
    }
    // essai terminé sans licence : le son passe sans traitement
    bypassSm.setTargetValue ((pBypass.get() > 0.5f || ! t2f::License::get().canProcess()) ? 1.0f : 0.0f);
}

//==============================================================================
void T2FMasterMixProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getMainBusNumInputChannels();   // la voix (le sidechain est à part)
    for (int c = numIn; c < getMainBusNumOutputChannels(); ++c) buffer.clear (c, 0, n);
    const int nch = std::min (2, numIn);
    if (nch == 0 || n == 0) return;

    if (n > maxBlock)
    {
        // l'hôte envoie un bloc plus grand que prévu : traitement par morceaux
        double qnPerSample = 0.0;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto bpm = pos->getBpm()) qnPerSample = *bpm / 60.0 / sr;
        for (int off = 0; off < n; off += maxBlock)
        {
            const int len = std::min (maxBlock, n - off);
            chunkPpqOffset = off * qnPerSample;
            juce::AudioBuffer<float> sub (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), off, len);   // sidechain compris
            juce::MidiBuffer m;
            processBlock (sub, m);
        }
        chunkPpqOffset = 0.0;
        return;
    }

    const auto cpuStart = juce::Time::getHighResolutionTicks();
    // ---- position de lecture du logiciel : la PISTE FX déclenche ses effets ici
    trackBits = 0; trackBitsAi = 0;
    bool hostPlaying = false; double ppqNow = 0.0;
    // logiciel autonome avec des fichiers : la voix importée remplace l'entrée micro, la prod part en sidechain
    double eBpm = 120.0, ePpq = 0.0; bool ePlay = false;
    engineBlock = engine.beginBlock (buffer.getArrayOfWritePointers(), nch, n, eBpm, ePpq, ePlay);
    juce::Optional<juce::AudioPlayHead::PositionInfo> posInfo;
    if (engineBlock)
    {
        juce::AudioPlayHead::PositionInfo pi; pi.setBpm (eBpm); pi.setIsPlaying (ePlay); pi.setPpqPosition (ePpq);
        pi.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        posInfo = pi;
    }
    else if (auto* ph = getPlayHead()) posInfo = ph->getPosition();
    if (posInfo.hasValue())
        if (auto pos = posInfo)
        {
            if (auto bpm = pos->getBpm()) { space.setTempo (*bpm); aifx.setTempo (*bpm); fxTrack.bpm = *bpm; }
            if (auto ts = pos->getTimeSignature()) { fxTrack.sigNum = ts->numerator; fxTrack.sigDen = ts->denominator; }
            hostPlaying = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition()) ppqNow = *ppq + chunkPpqOffset;
            else if (auto sec = pos->getTimeInSeconds()) ppqNow = *sec * fxTrack.bpm.load() / 60.0 + chunkPpqOffset;
            fxTrack.playing = hostPlaying;
            if (hostPlaying)
            {
                fxTrack.playPpq = ppqNow;
                trackBits = fxTrack.bitsAt (ppqNow);
                // le son qui arrive à la radio / l'AI FX a déjà traversé les modules d'avant :
                // on lit la piste à l'heure de CE son (sinon les effets tomberaient en retard)
                const int pre = liveActive ? 0 : std::max (0, totalLatency - limiterLookahead - (aiActive ? aifx.getLatency() : 0));
                trackBitsAi = fxTrack.bitsAt (ppqNow - pre * fxTrack.bpm.load() / 60.0 / sr);
            }
        }
    curBlock = n;
    readParameters();

    float* L = buffer.getWritePointer (0);
    float* R = nch > 1 ? buffer.getWritePointer (1) : nullptr;
    float* data[2] = { L, R };

    // ---- changement de mode (Live Monitor / sur-échantillonnage) : fondu, bascule, fondu
    const bool wantLive = pLive.get() > 0.5f;
    const int wantOs = wantLive ? 0 : (int) pOs.get();   // Live Monitor : suréchantillonnage forcé à 1x
    const bool wantAi = pAiOn.get() > 0.5f || fxTrack.hasAiBlocks();
    if (fadeState == 1 && ! modeFade.isSmoothing())   // le fondu de sortie est fini : on bascule en silence
    {
        const bool liveChanged = wantLive != liveActive;
        if (wantAi != aiActive || liveChanged) aifx.reset();
        liveActive = wantLive; osActive = wantOs; aiActive = wantAi;
        saturation.setOversampling (osActive);
        if (liveChanged) { spectralCleaner.reset(); pitch.reset(); denoiser.softReset(); }
        limiter.setSoftOnly (liveActive);
        if (liveChanged) declick.reset();
        for (auto& d : dryDelay) d.reset();
        for (auto* g : { &gbClean, &gbPitch, &gbSat, &gbComp, &gbEq, &gbSpace, &gbFinal, &mixDbl, &mixSpace }) g->reset();
        // nouvel ordre de chaîne : appliqué pendant le silence du fondu. Les modules à mémoire (débruitage, pitch,
        // suréchantillonnage…) contiennent encore le son de leur ancienne place : on reste muet le temps de les vider,
        // puis on remonte en 10 ms (aucun clic, juste un court creux)
        const int newOrder = juce::jlimit (0, 119, juce::roundToInt (pChain.get()));
        const bool orderChanged = newOrder != activeOrderIdx;
        activeOrderIdx = newOrder;
        activeOrder = t2f::chainFromIndex (activeOrderIdx);
        unmask.reset();
        totalLatency = computeLatency (liveActive, osActive, aiActive);
        setLatencySamples (totalLatency);
        if (orderChanged)
        {
            holdSamples = (liveActive ? 0 : declick.getLatency() + denoiser.getLatency() + spectralCleaner.getLatency() + pitch.getLatency())
                          + saturation.getLatency() + (int) (sr * 0.03);
            fadeState = 2;
        }
        else { modeFade.setTargetValue (1.0f); fadeState = 0; }
    }
    else if (fadeState == 2)
    {
        holdSamples -= n;
        if (holdSamples <= 0) { modeFade.setTargetValue (1.0f); fadeState = 0; }
    }
    else if (fadeState == 0 && (wantLive != liveActive || wantOs != osActive || wantAi != aiActive
                                || juce::jlimit (0, 119, juce::roundToInt (pChain.get())) != activeOrderIdx))
    {
        modeFade.setTargetValue (0.0f); fadeState = 1;
    }

    // ---- entrée : mesures et chemin direct retardé
    {
        float pk[2] { 0, 0 };
        for (int c = 0; c < nch; ++c)
        {
            auto& d = dryDelay[(size_t) c];
            float* dst = dryBuf.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                const float x = data[c][i];
                pk[c] = std::max (pk[c], std::abs (x));
                d.push (x);
                dst[i] = d.tap (totalLatency);
            }
        }
        for (int c = 0; c < 2; ++c) meters.inPeak[c].store (std::max (meters.inPeak[c].load(), pk[nch > 1 ? c : 0]));
        inLoud.process (L, R, n);
        if (hostPlaying) fxTrack.recordBlock (ppqNow, fxTrack.bpm.load() / 60.0 / sr, L, R, n);
        inScope.push (L, R, n);
        meters.inLufs.store (inLoud.shortTerm);
        inAnalyzer.process (L, R, n, pitch.detectedHz);
    }

    // ---- les 5 grands blocs, dans l'ordre choisi (ROUTING) : RESTORE, PITCH, SATURATION, COMPRESSEUR, EQ / AIR
    {
        const float* scPtr[2] { nullptr, nullptr };
        int scCh = 0;
        if (getBusCount (true) > 1)
            if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled())
            {
                const int first = bus->getChannelIndexInProcessBlockBuffer (0);
                scCh = std::min (2, bus->getNumberOfChannels());
                if (first + scCh > buffer.getNumChannels()) scCh = 0;
                for (int c = 0; c < scCh; ++c) scPtr[c] = buffer.getReadPointer (first + c);
            }
        if (engineBlock) { scCh = 2; scPtr[0] = engine.sidechain()[0]; scPtr[1] = engine.sidechain()[1]; }   // la prod importée
        sidechainConnected.store (scCh > 0);
        int latSoFar = 0;
        for (int k = 0; k < 5; ++k) runBlock (activeOrder[(size_t) k], buffer, data, nch, n, scCh > 0 ? scPtr : nullptr, scCh, latSoFar);
    }
    // voix sans réverb pour l'analyse des phrases de l'AI FX
    if (aiActive && ! liveActive)
    {
        float* sd = aiSide.getWritePointer (0);
        for (int i = 0; i < n; ++i) sd[i] = nch > 1 ? 0.5f * (data[0][i] + data[1][i]) : data[0][i];
    }
    // ---- D. ESPACE : doubleur → effets insérés (DEMON, RADIO) → réverb / délai
    gbSpace.capture (data, nch, n);
    mixDbl.capture (data, nch, n);
    doubler.process (data, nch, n);
    mixDbl.mix (data, nch, n, 0, false, pDblMix.get() * 0.01f);
    demon.process (data, nch, n);
    radio.process (data, nch, n);
    mixSpace.capture (data, nch, n);
    space.process (data, nch, n);
    mixSpace.mix (data, nch, n, 0, false, pSpaceMix.get() * 0.01f);
    gbSpace.mix (data, nch, n, 0, pBypSpace.get() > 0.5f);

    // ---- AUTO-GAIN : même loudness qu'en entrée (avant le limiteur)
    preLoud.process (L, R, n);
    if (pAutoGain.get() > 0.5f && pBypFinal.get() < 0.5f)
    {
        if (inLoud.shortTerm > -50.0f && preLoud.shortTerm > -70.0f)
        {
            // preLoud est mesuré avant le gain automatique
            const float target = juce::jlimit (-15.0f, 15.0f, inLoud.shortTerm - preLoud.shortTerm);
            const float k = 1.0f - std::exp (-(float) n / (float) (sr * 1.5));
            autoGainDb += k * (target - autoGainDb);
        }
    }
    else autoGainDb += (1.0f - std::exp (-(float) n / (float) (sr * 0.05))) * (0.0f - autoGainDb);   // retour à 0 dB en ~50 ms
    autoGainSm.setTargetValue (dsp::dbToGain (autoGainDb));
    for (int i = 0; i < n; ++i)
    {
        const float g = autoGainSm.getNextValue();
        for (int c = 0; c < nch; ++c) data[c][i] *= g;
    }

    // ---- AI FX (backverb, reverse, échos, stutter placés automatiquement)
    if (aiActive && ! liveActive) aifx.process (data, aiSide.getReadPointer (0), nch, n);

    // ---- E. FINITION : limiteur (l'auto-gain se coupe aussi avec ce bypass)
    gbFinal.capture (data, nch, n);
    limiter.process (data, nch, n);
    gbFinal.mix (data, nch, n, limiter.getLatency(), pBypFinal.get() > 0.5f);

    // ---- sortie : bypass et fondus
    {
        float pk[2] { 0, 0 };
        for (int i = 0; i < n; ++i)
        {
            const float b = bypassSm.getNextValue();
            const float f = modeFade.getNextValue();
            for (int c = 0; c < nch; ++c)
            {
                const float y = f * (data[c][i] * (1.0f - b) + dryBuf.getSample (c, i) * b);
                data[c][i] = y;
                pk[c] = std::max (pk[c], std::abs (y));
            }
        }
        for (int c = 0; c < 2; ++c) meters.outPeak[c].store (std::max (meters.outPeak[c].load(), pk[nch > 1 ? c : 0]));
    }

    // ---- mesures pour l'interface
    outLoud.process (L, R, n);
    outAnalyzer.process (L, R, n, 0.0f);
    scope.push (L, R, n);
    meters.outLufs.store (outLoud.shortTerm);
    meters.outLufsM.store (outLoud.momentary);
    meters.compGr.store (std::max (meters.compGr.load(), comp.grDb));
    meters.limGr.store (std::max (meters.limGr.load(), limiter.grDb));
    meters.deessDb.store (std::max (meters.deessDb.load(), deesser.reductionDb));
    meters.plosive.store (std::max (meters.plosive.load(), declick.plosiveReduction));
    meters.clicks.store (declick.clicksRepaired);
    meters.denoiseRed.store (liveActive ? 0.0f : denoiser.reduction);
    meters.vad.store (denoiser.vad);
    meters.derevRed.store (liveActive ? 0.0f : spectralCleaner.derevReduction);
    meters.resRed.store (liveActive ? 0.0f : spectralCleaner.resReduction);
    meters.purity.store (outAnalyzer.purity());
    meters.pitchHz.store (pitch.detectedHz);
    meters.autoGainDb.store (autoGainDb);
    const auto deq = dynamicEq.appliedDb();
    for (int b = 0; b < 3; ++b) meters.deqApplied[(size_t) b].store (deq[(size_t) b]);

    // charge processeur : temps de calcul / durée du bloc
    // logiciel autonome : la prod (alignée sur la voix traitée) est ajoutée, puis le limiteur de sécurité -1 dBTP
    if (engineBlock) engine.endBlock (data, nch, n, totalLatency);

    const double used = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - cpuStart);
    const float load = (float) (used / (n / sr));
    cpuLoad.store (0.9f * cpuLoad.load() + 0.1f * load);
}

//==============================================================================
void T2FMasterMixProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset, nullptr);
    state.setProperty ("ab", currentAB, nullptr);
    abSlots[currentAB] = apvts.copyState();
    juce::ValueTree ab ("ABSlots");
    for (auto& s : abSlots) ab.appendChild (s.createCopy(), nullptr);
    state.appendChild (ab, nullptr);
    state.appendChild (fxTrack.toTree(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void T2FMasterMixProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (! state.hasType (apvts.state.getType())) return;
        currentPreset = (int) state.getProperty ("preset", 0);
        currentAB = juce::jlimit (0, 1, (int) state.getProperty ("ab", 0));
        auto ft = state.getChildWithName ("FxTrack");
        fxTrack.fromTree (ft);
        if (ft.isValid()) state.removeChild (ft, nullptr);
        auto ab = state.getChildWithName ("ABSlots");
        if (ab.isValid())
        {
            for (int i = 0; i < 2 && i < ab.getNumChildren(); ++i) abSlots[i] = ab.getChild (i).createCopy();
            state.removeChild (ab, nullptr);
        }
        apvts.replaceState (state);
        undo.clearUndoHistory();
    }
}

//==============================================================================
void T2FMasterMixProcessor::selectAB (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == currentAB) return;
    abSlots[currentAB] = apvts.copyState();
    currentAB = slot;
    if (abSlots[slot].isValid())
    {
        auto s = abSlots[slot].createCopy();
        apvts.replaceState (s);
    }
}

//==============================================================================
void T2FMasterMixProcessor::startAssist()
{
    if (assistRunning) return;
    assistMessage = {};
    inAnalyzer.startLearning();
    assistStartMs = clock();
    assistRunning = true;
}

float T2FMasterMixProcessor::assistProgress() const
{
    if (! assistRunning) return 0.0f;
    return juce::jlimit (0.0f, 1.0f, (float) (clock() - assistStartMs) / (float) assistDurationMs);
}

void T2FMasterMixProcessor::finishAssistIfReady()
{
    if (! assistRunning || assistProgress() < 1.0f) return;
    inAnalyzer.stopLearning();
    assistRunning = false;
    const auto r = inAnalyzer.getReport();
    if (r.voicedSeconds < 1.0f)
    {
        assistMessage = juce::String::fromUTF8 ("Pas assez de voix entendue : lance la lecture et réessaie.");
        return;
    }
    applyAssistReport (r);
}

juce::AudioProcessorEditor* T2FMasterMixProcessor::createEditor()
{
    return new T2FMasterMixEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new T2FMasterMixProcessor();
}

//==============================================================================
// Un grand bloc de la chaîne. latSoFar : latence cumulée des blocs déjà passés (pour caler l'instru du sidechain)
void T2FMasterMixProcessor::runBlock (int block, juce::AudioBuffer<float>& buffer, float* const* data, int nch, int n,
                                      const float* const* sc, int scCh, int& latSoFar) noexcept
{
    const bool dynBypassed = pBypDyn.get() > 0.5f;   // le bouton CARACTÈRE coupe saturation, compresseur et EQ / air
    switch (block)
    {
        case 0:   // RESTORE : de-click, débruitage, nettoyage spectral, clarté
        {
            gbClean.capture (data, nch, n);
            int lat = 0;
            if (! liveActive)
            {
                declick.process (data, nch, n);
                denoiser.process (data, nch, n);
                spectralCleaner.process (data, nch, n);
                lat = declick.getLatency() + denoiser.getLatency() + spectralCleaner.getLatency();
            }
            // VOCAL RIDER : après le nettoyage (le bruit est parti), avant le compresseur et le limiteur
            rider.setParams (pRider.get() * 0.01f, pRiderTarget.get());
            rider.process (data, nch, n);
            clarity.process (data, nch, n);
            gbClean.mix (data, nch, n, lat, pBypClean.get() > 0.5f);
            latSoFar += lat;
            break;
        }
        case 1:   // PITCH & TUNE
        {
            gbPitch.capture (data, nch, n);
            if (! liveActive) pitch.process (data, nch, n);
            const int lat = liveActive ? 0 : pitch.getLatency();
            gbPitch.mix (data, nch, n, lat, pBypPitch.get() > 0.5f);
            latSoFar += lat;
            break;
        }
        case 2:   // TUBE & SATURATION (avec MIX)
        {
            gbSat.capture (data, nch, n);
            saturation.process (buffer, nch, n);
            gbSat.mix (data, nch, n, saturation.getLatency(), dynBypassed, pSatMix.get() * 0.01f);
            latSoFar += saturation.getLatency();
            break;
        }
        case 3:   // COMPRESSEUR OPTIQUE (MIX parallèle intégré) + DE-ESSER après lui
        {
            gbComp.capture (data, nch, n);
            {
                float pk = 0.0f;
                for (int c = 0; c < nch; ++c) for (int i = 0; i < n; ++i) pk = std::max (pk, std::abs (data[c][i]));
                meters.compInPeak.store (std::max (meters.compInPeak.load(), pk));
            }
            comp.process (data, nch, n);
            {
                float pk[2] { 0, 0 };
                for (int c = 0; c < nch; ++c) for (int i = 0; i < n; ++i) pk[c] = std::max (pk[c], std::abs (data[c][i]));
                for (int c = 0; c < 2; ++c) meters.compOutPeak[c].store (std::max (meters.compOutPeak[c].load(), pk[nch > 1 ? c : 0]));
            }
            deesser.process (data, nch, n);   // les « s » que la compression fait ressortir sont repris
            gbComp.mix (data, nch, n, 0, dynBypassed);
            break;
        }
        default:  // EQ DYNAMIQUE + UNMASK (sidechain) + AIR
        {
            gbEq.capture (data, nch, n);
            dynamicEq.process (data, nch, n);
            unmask.process (data, nch, n, sc, scCh, liveActive ? 0 : latSoFar, pUnmask.get() * 0.01f);
            air.process (data, nch, n);
            gbEq.mix (data, nch, n, 0, dynBypassed);
            break;
        }
    }
}

// LED des cartes de l'éditeur peint → masque des effets autorisés (bits de la piste FX)
int T2FMasterMixProcessor::fxEnableMask() const noexcept
{
    int m = 64 | 128;   // auto-pan et refrain : toujours actifs
    if (pEnBlue.get() > 0.5f)    m |= 1 | 2;
    if (pEnEcho.get() > 0.5f)    m |= 4;
    if (pEnStutter.get() > 0.5f) m |= 8;
    if (pEnRadio.get() > 0.5f)   m |= 16;
    if (pEnTape.get() > 0.5f)    m |= 32;
    if (pEnDemon.get() > 0.5f)   m |= 256;
    if (pEnAdlib.get() > 0.5f)   m |= 512;
    return m;
}
