#include "Params.h"

namespace
{
    using namespace juce;

    String fmtPct   (float v, int) { return String (roundToInt (v)) + " %"; }
    String fmtDb    (float v, int) { return (v > 0.049f ? "+" : "") + String (v, 1) + " dB"; }
    String fmtHz    (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz"
                                                         : String (roundToInt (v)) + " Hz"; }
    String fmtMs    (float v, int) { return v < 10.0f ? String (v, 1) + " ms" : String (roundToInt (v)) + " ms"; }
    String fmtRatio (float v, int) { return String (v, 1) + ":1"; }
    String fmtSemi  (float v, int) { return (v > 0.049f ? "+" : "") + String (v, 1) + " st"; }
    String fmtCents (float v, int) { return String (roundToInt (v)) + " ct"; }
    String fmtVoices(float v, int) { const int n = roundToInt (v); return n == 0 ? String ("OFF") : String (n) + (n > 1 ? " voix" : " voix"); }

    float parseHz (const String& t) { const float v = t.getFloatValue(); return t.containsIgnoreCase ("k") ? v * 1000.0f : v; }

    NormalisableRange<float> skewed (float lo, float hi, float centre, float step = 0.0f)
    {
        NormalisableRange<float> r (lo, hi, step);
        r.setSkewForCentre (centre);
        return r;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout t2f::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto F = [&] (const char* id, const String& name, NormalisableRange<float> r, float def,
                  std::function<String (float, int)> fmt, bool hz = false)
    {
        auto a = AudioParameterFloatAttributes().withStringFromValueFunction (std::move (fmt));
        if (hz) a = a.withValueFromStringFunction (parseHz);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, a));
    };
    auto B = [&] (const char* id, const String& name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };
    auto C = [&] (const char* id, const String& name, const StringArray& choices, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, choices, def));
    };
    const NormalisableRange<float> pct (0.0f, 100.0f, 0.1f);

    // Général
    B (pid::bypass,       "Bypass", false);
    C (pid::voiceProfile, "Voice Profile", voiceProfiles, 0);
    B (pid::heavyCleanse, "Heavy Cleanse", false);
    B (pid::harmonicRec,  "Harmonic Recovery", false);
    B (pid::liveMonitor,  "Live Monitor", false);

    // Clean & Restore
    F (pid::dnAmount,    "Neural De-Noise",     pct, 0.0f, fmtPct);
    F (pid::deessAmount, "De-Ess Sibilance",    pct, 35.0f, fmtPct);
    F (pid::deessFreq,   "De-Ess Frequency",    skewed (3000.0f, 12000.0f, 6000.0f), 6500.0f, fmtHz, true);
    F (pid::drvAmount,   "De-Reverb Room Echo", pct, 0.0f, fmtPct);
    F (pid::drvDamp,     "De-Reverb Dampening", pct, 50.0f, fmtPct);
    B (pid::declickOn,   "De-Click On", true);
    F (pid::declickSens, "De-Click Sensitivity", pct, 45.0f, fmtPct);
    F (pid::plosiveSens, "Plosive Sensitivity",  pct, 55.0f, fmtPct);
    F (pid::resLow,      "Resonance Low",  pct, 15.0f, fmtPct);
    F (pid::resMid,      "Resonance Mid",  pct, 10.0f, fmtPct);
    F (pid::resHigh,     "Resonance High", pct, 20.0f, fmtPct);
    F (pid::clarity,     "Clarity", pct, 40.0f, fmtPct);

    // Vocal FX
    F (pid::tuneAmount,  "Auto-Pitch Speed", pct, 50.0f, fmtPct);
    C (pid::tuneScale,   "Auto-Pitch Scale", scaleNames(), 0);
    C (pid::tuneKey,     juce::String::fromUTF8 ("Auto-Pitch Tonalité"), keyNames(), 0);
    C (pid::tuneType,    "Auto-Pitch Gamme", tuneTypes(), 1);
    F (pid::tuneRetune,  "Auto-Pitch Retune Speed", juce::NormalisableRange<float> (0.0f, 101.0f, 1.0f), 101.0f,
       [] (float v, int) { return v > 100.5f ? juce::String ("AUTO") : juce::String (juce::roundToInt (v)) + " ms"; });
    F (pid::tuneHumanize,"Auto-Pitch Humanize", pct, 0.0f, fmtPct);
    F (pid::formant,     "Formant Shift", NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f, fmtSemi);
    C (pid::satMode,     "Saturation Mode", satModes, 0);
    F (pid::satDrive,    "Saturation Drive", pct, 15.0f, fmtPct);
    F (pid::reverbMix,   "Lush Reverb", pct, 16.0f, fmtPct);
    F (pid::spaceSize,   "Dimension Size", pct, 50.0f, fmtPct);
    F (pid::spaceDelay,  "Dimension Delay", pct, 12.0f, fmtPct);
    F (pid::spaceWidth,  "Space Width", pct, 70.0f, fmtPct);
    F (pid::dblVoices,   "Doubler Voices", NormalisableRange<float> (0.0f, 4.0f, 1.0f), 0.0f, fmtVoices);
    F (pid::dblSpread,   "Doubler Stereo Spread", pct, 60.0f, fmtPct);
    F (pid::dblDetune,   "Doubler Detune", NormalisableRange<float> (0.0f, 30.0f, 0.1f), 10.0f, fmtCents);
    F (pid::air,         "Air & Shine", pct, 30.0f, fmtPct);

    // Master
    F (pid::compAmount,  "Opto Amount", pct, 30.0f, fmtPct);
    F (pid::compRatio,   "Opto Ratio",  skewed (1.5f, 10.0f, 3.5f), 3.0f, fmtRatio);
    F (pid::compAttack,  "Opto Attack", skewed (1.0f, 50.0f, 10.0f), 10.0f, fmtMs);
    F (pid::compRelease, "Opto Release", skewed (50.0f, 1500.0f, 300.0f), 250.0f, fmtMs);
    B (pid::deqDynamic,  "Dynamic EQ Mode", true);
    B (pid::deq3Shelf,   "Air Band Shelf", true);
    F (pid::deq1Freq,    "DynEQ Band 1 Freq", skewed (60.0f, 1200.0f, 280.0f), 280.0f, fmtHz, true);
    F (pid::deq1Gain,    "DynEQ Band 1 Gain", NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f, fmtDb);
    F (pid::deq2Freq,    "DynEQ Band 2 Freq", skewed (400.0f, 8000.0f, 2000.0f), 1800.0f, fmtHz, true);
    F (pid::deq2Gain,    "DynEQ Band 2 Gain", NormalisableRange<float> (-12.0f, 12.0f, 0.01f), -1.5f, fmtDb);
    F (pid::deq3Freq,    "DynEQ Air Freq", skewed (4000.0f, 18000.0f, 10000.0f), 11000.0f, fmtHz, true);
    F (pid::deq3Gain,    "DynEQ Air Gain", NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 2.0f, fmtDb);
    F (pid::limCeiling,  "Limiter Ceiling", NormalisableRange<float> (-12.0f, 0.0f, 0.01f), -0.3f, fmtDb);
    F (pid::limRelease,  "Limiter Release", skewed (1.0f, 500.0f, 80.0f), 120.0f, fmtMs);
    F (pid::limDrive,    "Limiter Loudness", NormalisableRange<float> (0.0f, 18.0f, 0.01f), 2.0f, fmtDb);
    C (pid::oversampling,"Oversampling", osChoices, 2);
    B (pid::autoGain,    "Auto-Gain", true);

    // ---- AI FX
    B (pid::aiOn,        "AI FX", false);
    F (pid::aiAmount,    juce::String::fromUTF8 ("AI FX Intensité"), pct, 50.0f, fmtPct);
    C (pid::aiRate,      juce::String::fromUTF8 ("AI FX Fréquence"), aiRates(), 0);
    B (pid::bvOn,        "Backverb", true);
    C (pid::bvMode,      "Backverb Mode", bvModes(), 0);
    C (pid::bvLength,    "Backverb Longueur", ecDivisions(), 5);
    F (pid::bvDecay,     "Backverb Taille", pct, 55.0f, fmtPct);
    F (pid::bvTone,      "Backverb Couleur", pct, 50.0f, fmtPct);
    F (pid::bvLevel,     "Backverb Niveau", pct, 75.0f, fmtPct);
    B (pid::rvOn,        "Reverse", false);
    C (pid::rvMode,      "Reverse Mode", rvModes(), 0);
    C (pid::rvLength,    "Reverse Longueur", rvLengths(), 0);
    C (pid::rvPosition,  "Reverse Position", rvPositions(), 0);
    F (pid::rvReverb,    juce::String::fromUTF8 ("Reverse Réverb"), pct, 35.0f, fmtPct);
    F (pid::rvLevel,     "Reverse Niveau", pct, 45.0f, fmtPct);
    B (pid::ecOn,        juce::String::fromUTF8 ("Écho"), true);
    C (pid::ecMode,      juce::String::fromUTF8 ("Écho Mode"), ecModes(), 0);
    B (pid::ecSync,      juce::String::fromUTF8 ("Écho Sync tempo"), true);
    C (pid::ecDiv,       juce::String::fromUTF8 ("Écho Division"), ecDivisions(), 7);
    F (pid::ecTimeMs,    juce::String::fromUTF8 ("Écho Temps libre"), skewed (10.0f, 2000.0f, 300.0f), 375.0f, fmtMs);
    F (pid::ecFeedback,  juce::String::fromUTF8 ("Écho Feedback"), NormalisableRange<float> (0.0f, 95.0f, 0.1f), 40.0f, fmtPct);
    F (pid::ecLevel,     juce::String::fromUTF8 ("Écho Niveau"), pct, 85.0f, fmtPct);
    B (pid::ecPingPong,  juce::String::fromUTF8 ("Écho Ping-Pong"), true);
    F (pid::ecLowCut,    juce::String::fromUTF8 ("Écho Coupe-bas"), skewed (20.0f, 2000.0f, 300.0f), 300.0f, fmtHz, true);
    F (pid::ecHighCut,   juce::String::fromUTF8 ("Écho Coupe-haut"), skewed (1000.0f, 20000.0f, 6000.0f), 6500.0f, fmtHz, true);
    B (pid::ecDuck,      juce::String::fromUTF8 ("Écho Ducking"), true);
    C (pid::ecStyle,     juce::String::fromUTF8 ("Écho Style"), ecStyles(), 0);
    B (pid::stOn,        "Stutter", false);
    C (pid::stTarget,    "Stutter Cible", stTargets(), 0);
    C (pid::stDiv,       "Stutter Division", stDivisions(), 4);
    F (pid::stRepeats,   juce::String::fromUTF8 ("Stutter Répétitions"), NormalisableRange<float> (2.0f, 16.0f, 1.0f), 4.0f,
       [] (float v, int) { return String (roundToInt (v)) + " x"; });
    F (pid::stDecay,     "Stutter Feedback", pct, 65.0f, fmtPct);
    C (pid::stFx,        "Stutter FX", stFxs(), 0);
    F (pid::stLevel,     "Stutter Niveau", pct, 60.0f, fmtPct);
    B (pid::bvTrig,      juce::String::fromUTF8 ("Backverb Déclencher"), false);
    B (pid::rvTrig,      juce::String::fromUTF8 ("Reverse Déclencher"), false);
    B (pid::ecTrig,      juce::String::fromUTF8 ("Écho Déclencher"), false);
    B (pid::stTrig,      juce::String::fromUTF8 ("Stutter Déclencher"), false);

    // ---- RADIO
    B (pid::bypClean,    "Clean & Restore Bypass", false);
    B (pid::bypPitch,    "Pitch & Tune Bypass", false);
    B (pid::bypDyn,      juce::String::fromUTF8 ("Caractère & Dynamique Bypass"), false);
    B (pid::bypSpace,    "Espace & Doubler Bypass", false);
    B (pid::bypFinal,    "Auto-Gain & Limiter Bypass", false);
    F (pid::compMix,     "Compresseur Mix", pct, 100.0f, fmtPct);
    B (pid::tsTrig,      juce::String::fromUTF8 ("Tape Stop Déclencher"), false);
    C (pid::tsLen,       "Tape Stop Longueur", tsLengths(), 5);
    F (pid::tsCurve,     "Tape Stop Courbe", pct, 50.0f, fmtPct);
    B (pid::panOn,       "Auto-Pan (fins de phrases)", false);
    B (pid::panTrig,     juce::String::fromUTF8 ("Auto-Pan Déclencher"), false);
    C (pid::panDiv,      "Auto-Pan Division", panDivs(), 1);
    F (pid::panDepth,    "Auto-Pan Profondeur", pct, 70.0f, fmtPct);
    B (pid::refTrig,     "Refrain (zone)", false);
    F (pid::refSpread,   "Refrain + Doubler Spread", pct, 30.0f, fmtPct);
    F (pid::refReverb,   juce::String::fromUTF8 ("Refrain + Réverb"), pct, 10.0f, fmtPct);
    F (pid::refWidth,    "Refrain + Space Width", pct, 25.0f, fmtPct);
    F (pid::refAir,      "Refrain + Air & Shine", pct, 20.0f, fmtPct);
    F (pid::refDrive,    "Refrain + Saturation", pct, 15.0f, fmtPct);
    B (pid::enEcho,      juce::String::fromUTF8 ("Écho actif"), true);
    B (pid::enBlue,      "Reverse / Backverb actif", true);
    B (pid::enStutter,   "Stutter actif", true);
    B (pid::enTape,      "Tape Stop actif", true);
    B (pid::enDemon,     "Demon actif", true);
    B (pid::enRadio,     "Radio actif", true);
    F (pid::tsMix,       "Tape Stop Mix", pct, 100.0f, fmtPct);
    F (pid::tsDepth,     "Tape Stop Profondeur", pct, 100.0f, fmtPct);
    C (pid::stGrid,      "Stutter Grille", stGrids(), 2);
    F (pid::stPattern,   "Stutter Motif", juce::NormalisableRange<float> (0.0f, 255.0f, 1.0f), 255.0f,
       [] (float v, int) { juce::String s; for (int k = 0; k < 8; ++k) s << ((((int) v >> k) & 1) ? "x" : "-"); return s; });
    B (pid::demonTrig,   juce::String::fromUTF8 ("Demon Déclencher"), false);
    F (pid::demonPitch,  "Demon Hauteur", juce::NormalisableRange<float> (-24.0f, 0.0f, 1.0f), -12.0f,
       [] (float v, int) { return juce::String (juce::roundToInt (v)) + " st"; });
    F (pid::demonMix,    "Demon Mix", pct, 100.0f, fmtPct);
    F (pid::demonDrive,  "Demon Saturation", pct, 30.0f, fmtPct);
    B (pid::radioOn,     "Radio", false);
    B (pid::radioTrig,   juce::String::fromUTF8 ("Radio Déclencher"), false);
    C (pid::radioType,   "Radio Type", radioTypes(), 0);
    F (pid::radioMix,    "Radio Dosage", pct, 100.0f, fmtPct);
    F (pid::radioDrive,  "Radio Saturation", pct, 50.0f, fmtPct);
    F (pid::radioNoise,  "Radio Bruit", pct, 30.0f, fmtPct);

    // ---- v2.0c
    F (pid::unmask,      "Unmask (sidechain instru)", pct, 0.0f, fmtPct);
    F (pid::satMix,      "Saturation Mix", pct, 100.0f, fmtPct);
    F (pid::dblMix,      "Doubleur Mix", pct, 100.0f, fmtPct);
    F (pid::spaceMix,    "Espace Vocal Mix", pct, 100.0f, fmtPct);
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { pid::chainOrder, 1 }, juce::String::fromUTF8 ("Ordre de la chaîne"), 0, 119, 0,
        AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int)
        {
            const auto o = t2f::chainFromIndex (v); juce::StringArray s;
            for (int b : o) s.add (t2f::chainBlockName (b));
            return s.joinIntoString (" > ");
        })));
    B (pid::adOn,        "Ad-lib (fins de phrases)", false);
    B (pid::adTrig,      juce::String::fromUTF8 ("Ad-lib Déclencher"), false);
    C (pid::adDiv,       juce::String::fromUTF8 ("Ad-lib Retard"), adDivs(), 0);
    F (pid::adLevel,     "Ad-lib Niveau", pct, 70.0f, fmtPct);
    F (pid::adVerb,      juce::String::fromUTF8 ("Ad-lib Réverb"), pct, 35.0f, fmtPct);
    F (pid::adWidth,     "Ad-lib Gauche / Droite", pct, 65.0f, fmtPct);
    B (pid::enAdlib,     "Ad-lib actif", true);
    F (pid::rider,       "Vocal Rider (Leveler)", pct, 0.0f, fmtPct);
    F (pid::riderTarget, "Vocal Rider Cible", NormalisableRange<float> (-30.0f, -10.0f, 0.1f), -18.0f, [] (float v, int) { return juce::String (v, 1) + " dB"; });

    return layout;
}
