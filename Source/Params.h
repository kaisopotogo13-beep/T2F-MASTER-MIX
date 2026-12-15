#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Identifiants de tous les paramètres du plugin
namespace pid
{
    // Général
    inline constexpr auto bypass        = "bypass";
    inline constexpr auto voiceProfile  = "voiceProfile";
    inline constexpr auto heavyCleanse  = "heavyCleanse";
    inline constexpr auto harmonicRec   = "harmonicRecovery";
    inline constexpr auto liveMonitor   = "liveMonitor";

    // Clean & Restore
    inline constexpr auto dnAmount      = "denoiseAmount";
    inline constexpr auto deessAmount   = "deessAmount";
    inline constexpr auto deessFreq     = "deessFreq";
    inline constexpr auto drvAmount     = "dereverbAmount";
    inline constexpr auto drvDamp       = "dereverbDamping";
    inline constexpr auto declickOn     = "declickOn";
    inline constexpr auto declickSens   = "declickSens";
    inline constexpr auto plosiveSens   = "plosiveSens";
    inline constexpr auto resLow        = "resonanceLow";
    inline constexpr auto resMid        = "resonanceMid";
    inline constexpr auto resHigh       = "resonanceHigh";
    inline constexpr auto clarity       = "clarity";

    // Vocal FX
    inline constexpr auto tuneAmount    = "tuneAmount";
    inline constexpr auto tuneScale     = "tuneScale";
    inline constexpr auto formant       = "formant";
    inline constexpr auto satMode       = "satMode";
    inline constexpr auto satDrive      = "satDrive";
    inline constexpr auto reverbMix     = "reverbMix";
    inline constexpr auto spaceSize     = "spaceSize";
    inline constexpr auto spaceDelay    = "spaceDelay";
    inline constexpr auto spaceWidth    = "spaceWidth";
    inline constexpr auto dblVoices     = "doublerVoices";
    inline constexpr auto dblSpread     = "doublerSpread";
    inline constexpr auto dblDetune     = "doublerDetune";
    inline constexpr auto air           = "air";

    // Master
    inline constexpr auto compAmount    = "compAmount";
    inline constexpr auto compRatio     = "compRatio";
    inline constexpr auto compAttack    = "compAttack";
    inline constexpr auto compRelease   = "compRelease";
    inline constexpr auto deqDynamic    = "deqDynamic";
    inline constexpr auto deq3Shelf     = "deq3Shelf";
    inline constexpr auto deq1Freq      = "deq1Freq";
    inline constexpr auto deq1Gain      = "deq1Gain";
    inline constexpr auto deq2Freq      = "deq2Freq";
    inline constexpr auto deq2Gain      = "deq2Gain";
    inline constexpr auto deq3Freq      = "deq3Freq";
    inline constexpr auto deq3Gain      = "deq3Gain";
    inline constexpr auto limCeiling    = "limCeiling";
    inline constexpr auto limRelease    = "limRelease";
    inline constexpr auto limDrive      = "limDrive";
    inline constexpr auto oversampling  = "oversampling";
    inline constexpr auto autoGain      = "autoGain";
}

namespace t2f
{
    inline const juce::StringArray voiceProfiles { "MALE", "FEMALE", "SPEECH", "RAP", "CINEMATIC", "CUSTOM" };
    inline const juce::StringArray satModes      { "Tube", "Tape", "Warmth" };
    inline const juce::StringArray osChoices     { "1X", "2X", "4X", "8X" };

    // Gammes de l'Auto-Pitch : Off, Chromatique, puis 12 majeures et 12 mineures
    inline juce::StringArray scaleNames()
    {
        juce::StringArray s { "OFF", "CHROMATIC" };
        const char* notes[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        for (auto* n : notes) s.add (juce::String (n) + " MAJ");
        for (auto* n : notes) s.add (juce::String (n) + " MIN");
        return s;
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}
