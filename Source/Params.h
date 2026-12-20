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
    inline constexpr auto tuneKey       = "tuneKey";
    inline constexpr auto tuneType      = "tuneType";
    inline constexpr auto tuneRetune    = "tuneRetune";
    inline constexpr auto tuneHumanize  = "tuneHumanize";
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

    // AI FX : effets automatiques placés par l'analyse des phrases
    inline constexpr auto aiOn          = "aiFxOn";
    inline constexpr auto aiAmount      = "aiFxAmount";
    inline constexpr auto aiRate        = "aiFxRate";
    inline constexpr auto bvOn          = "backverbOn";
    inline constexpr auto bvLength      = "backverbLength";
    inline constexpr auto bvDecay       = "backverbDecay";
    inline constexpr auto bvTone        = "backverbTone";
    inline constexpr auto bvLevel       = "backverbLevel";
    inline constexpr auto rvOn          = "reverseOn";
    inline constexpr auto rvMode        = "reverseMode";
    inline constexpr auto rvLength      = "reverseLength";
    inline constexpr auto rvPosition    = "reversePosition";
    inline constexpr auto rvReverb      = "reverseReverb";
    inline constexpr auto rvLevel       = "reverseLevel";
    inline constexpr auto ecOn          = "echoOn";
    inline constexpr auto ecMode        = "echoMode";
    inline constexpr auto ecSync        = "echoSync";
    inline constexpr auto ecDiv         = "echoDivision";
    inline constexpr auto ecTimeMs      = "echoTimeMs";
    inline constexpr auto ecFeedback    = "echoFeedback";
    inline constexpr auto ecLevel       = "echoLevel";
    inline constexpr auto ecPingPong    = "echoPingPong";
    inline constexpr auto ecLowCut      = "echoLowCut";
    inline constexpr auto ecHighCut     = "echoHighCut";
    inline constexpr auto ecDuck        = "echoDuck";
    inline constexpr auto ecStyle       = "echoStyle";
    inline constexpr auto bvMode        = "backverbMode";
    inline constexpr auto stOn          = "stutterOn";
    inline constexpr auto stTarget      = "stutterTarget";
    inline constexpr auto stDiv         = "stutterDivision";
    inline constexpr auto stRepeats     = "stutterRepeats";
    inline constexpr auto stDecay       = "stutterFeedback";
    inline constexpr auto stFx          = "stutterFx";
    inline constexpr auto stLevel       = "stutterLevel";
    // déclenchement manuel (automation) : l'effet tombe sur la phrase qui commence / finit dans la zone ON
    inline constexpr auto bvTrig        = "backverbTrigger";
    inline constexpr auto rvTrig        = "reverseTrigger";
    inline constexpr auto ecTrig        = "echoTrigger";
    inline constexpr auto stTrig        = "stutterTrigger";

    // RADIO (effet sur la voix)
    // bypass par grand module (v2.0)
    inline constexpr auto bypClean      = "bypassClean";
    inline constexpr auto bypPitch      = "bypassPitch";
    inline constexpr auto bypDyn        = "bypassCharacter";
    inline constexpr auto bypSpace      = "bypassSpace";
    inline constexpr auto bypFinal      = "bypassFinal";
    inline constexpr auto compMix       = "compMix";
    // TAPE STOP / AUTO-PAN (v2.0)
    inline constexpr auto tsTrig        = "tapeStopTrigger";
    inline constexpr auto tsLen         = "tapeStopLength";
    inline constexpr auto tsCurve       = "tapeStopCurve";
    inline constexpr auto panOn         = "autoPanOn";
    inline constexpr auto panTrig       = "autoPanTrigger";
    inline constexpr auto panDiv        = "autoPanDivision";
    inline constexpr auto panDepth      = "autoPanDepth";
    // MIXAGE ADAPTATIF COUPLET / REFRAIN (v2.0) : décalages appliqués dans les zones REFRAIN
    inline constexpr auto refTrig       = "refrainTrigger";
    inline constexpr auto refSpread     = "refrainSpread";
    inline constexpr auto refReverb     = "refrainReverb";
    inline constexpr auto refWidth      = "refrainWidth";
    inline constexpr auto refAir        = "refrainAir";
    inline constexpr auto refDrive      = "refrainDrive";
    // v2.0b : cartes de l'éditeur peint (LED = effet actif), DEMON, grille du stutter
    inline constexpr auto enEcho        = "fxEchoEnable";
    inline constexpr auto enBlue        = "fxReverseEnable";
    inline constexpr auto enStutter     = "fxStutterEnable";
    inline constexpr auto enTape        = "fxTapeStopEnable";
    inline constexpr auto enDemon       = "fxDemonEnable";
    inline constexpr auto enRadio       = "fxRadioEnable";
    inline constexpr auto tsMix         = "tapeStopMix";
    inline constexpr auto tsDepth       = "tapeStopDepth";
    inline constexpr auto stGrid        = "stutterGrid";
    inline constexpr auto stPattern     = "stutterPattern";
    inline constexpr auto demonTrig     = "demonTrigger";
    inline constexpr auto demonPitch    = "demonPitch";
    inline constexpr auto demonMix      = "demonMix";
    inline constexpr auto demonDrive    = "demonDrive";
    inline constexpr auto radioOn       = "radioOn";
    inline constexpr auto radioTrig     = "radioTrigger";
    inline constexpr auto radioType     = "radioType";
    inline constexpr auto radioMix      = "radioMix";
    inline constexpr auto radioDrive    = "radioDrive";
    inline constexpr auto radioNoise    = "radioNoise";
    // v2.0c : sidechain d'instru (UNMASK), MIX par module, ordre de chaîne, AD-LIB
    inline constexpr auto unmask        = "unmaskAmount";
    inline constexpr auto satMix        = "saturationMix";
    inline constexpr auto dblMix        = "doublerMix";
    inline constexpr auto spaceMix      = "spaceMix";
    inline constexpr auto chainOrder    = "chainOrder";
    inline constexpr auto adOn          = "adlibOn";
    inline constexpr auto adTrig        = "adlibTrigger";
    inline constexpr auto adDiv         = "adlibDivision";
    inline constexpr auto adLevel       = "adlibLevel";
    inline constexpr auto adVerb        = "adlibReverb";
    inline constexpr auto adWidth       = "adlibWidth";
    inline constexpr auto enAdlib       = "fxAdlibEnable";
    inline constexpr auto rider         = "riderAmount";     // Vocal Rider (auto-leveler)
    inline constexpr auto riderTarget   = "riderTarget";
}

namespace t2f
{
    inline const juce::StringArray voiceProfiles { "MALE", "FEMALE", "SPEECH", "RAP", "CINEMATIC", "CUSTOM" };
    inline const juce::StringArray satModes      { "Tube", "Tape", "Warmth" };
    inline const juce::StringArray osChoices     { "1X", "2X", "4X", "8X" };

    // AI FX
    inline juce::StringArray aiRates()     { return { "Auto (IA)", juce::String::fromUTF8 ("Toutes les phrases"), "1 phrase sur 2", "1 phrase sur 4", juce::String::fromUTF8 ("Manuel (déclencheurs)") }; }
    inline juce::StringArray radioTypes()  { return { "Radio", juce::String::fromUTF8 ("Téléphone"), juce::String::fromUTF8 ("Mégaphone"), "Talkie-walkie" }; }
    inline juce::StringArray bvModes()     { return { "Classique", juce::String::fromUTF8 ("Doux (montée lente)"), "Shimmer (+1 octave)", "Sombre", juce::String::fromUTF8 ("Gaté (coupé net)") }; }
    inline juce::StringArray rvModes()     { return { juce::String::fromUTF8 ("Écho inversé (après)"), "Remplacer le dernier mot", juce::String::fromUTF8 ("Montée avant la phrase") }; }
    inline juce::StringArray rvLengths()   { return { "Mot entier", "1/16", "1/8", "1/4", "1/2" }; }
    inline constexpr float rvBeats[]       { 0.0f, 0.25f, 0.5f, 1.0f, 2.0f };
    inline juce::StringArray rvPositions() { return { juce::String::fromUTF8 ("Juste après"), juce::String::fromUTF8 ("Après 1/16"), juce::String::fromUTF8 ("Après 1/8"), juce::String::fromUTF8 ("Après 1/4") }; }
    inline constexpr float rvPosBeats[]    { 0.0f, 0.25f, 0.5f, 1.0f };
    inline juce::StringArray ecModes()     { return { "Dernier mot", "Fin de phrase", "Continu" }; }
    inline juce::StringArray ecDivisions() { return { "1/1", juce::String::fromUTF8 ("1/2 pointée"), "1/2", "1/2 triolet", juce::String::fromUTF8 ("1/4 pointée"), "1/4", "1/4 triolet",
                                                      juce::String::fromUTF8 ("1/8 pointée"), "1/8", "1/8 triolet", juce::String::fromUTF8 ("1/16 pointée"), "1/16", "1/16 triolet", "1/32" }; }
    inline juce::StringArray ecStyles()    { return { juce::String::fromUTF8 ("Numérique (propre)"), "Tape (chaud)", juce::String::fromUTF8 ("Radio (filtré)"), "Lo-fi (sale)" }; }
    inline juce::StringArray stTargets()   { return { "Dernier mot", "Premier mot (avant la phrase)", "Les deux" }; }
    inline juce::StringArray stDivisions() { return { "1/4", juce::String::fromUTF8 ("1/8 pointée"), "1/8", "1/8 triolet", "1/16", "1/16 triolet", "1/32", "1/64" }; }
    inline constexpr float stDivBeats[]    { 1.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f, 0.0625f };
    inline juce::StringArray stFxs()       { return { "Classique", "Pitch qui monte", "Pitch qui descend", "Filtre qui s'ouvre", "Filtre qui se ferme", "Tape stop", juce::String::fromUTF8 ("Reverse alterné"), juce::String::fromUTF8 ("Roll progressif G/D"), juce::String::fromUTF8 ("Glitch (CD rayé)") }; }
    inline constexpr float ecDivBeats[]    { 4.0f, 3.0f, 2.0f, 4.0f / 3.0f, 1.5f, 1.0f, 2.0f / 3.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.375f, 0.25f, 1.0f / 6.0f, 0.125f };

    // Gammes de l'Auto-Pitch : Off, Chromatique, puis 12 majeures et 12 mineures
    inline juce::StringArray scaleNames()
    {
        juce::StringArray s { "OFF", "CHROMATIC" };
        const char* notes[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        for (auto* n : notes) s.add (juce::String (n) + " MAJ");
        for (auto* n : notes) s.add (juce::String (n) + " MIN");
        s.add ("KEY + SCALE");   // 26 : tonalité + gamme libres (v2.0)
        return s;
    }
    inline juce::StringArray tsLengths()  { return { "1/4 temps", "1/2 temps", "1 temps", "2 temps", "1 mesure", "Tout le bloc" }; }
    inline juce::StringArray adDivs()     { return { "1/8", "1/4" }; }
    // ordre des 5 grands blocs : 0 RESTORE, 1 PITCH, 2 SATURATION, 3 COMPRESSEUR, 4 EQ / AIR
    // codé en un seul nombre 0..119 (permutation) : automatisable, jamais d'ordre invalide
    inline std::array<int, 5> chainFromIndex (int idx)
    {
        idx = juce::jlimit (0, 119, idx);
        std::array<int, 5> left { 0, 1, 2, 3, 4 }, out {};
        int n = 5, f = 24;
        for (int k = 0; k < 5; ++k)
        {
            const int q = idx / f; idx %= f;
            out[(size_t) k] = left[(size_t) q];
            for (int j = q; j < n - 1; ++j) left[(size_t) j] = left[(size_t) j + 1];
            --n; if (n > 0) f /= n;
        }
        return out;
    }
    inline int chainToIndex (const std::array<int, 5>& order)
    {
        std::array<int, 5> left { 0, 1, 2, 3, 4 };
        int n = 5, f = 24, idx = 0;
        for (int k = 0; k < 5; ++k)
        {
            int q = 0; while (q < n && left[(size_t) q] != order[(size_t) k]) ++q;
            if (q >= n) return 0;
            idx += q * f;
            for (int j = q; j < n - 1; ++j) left[(size_t) j] = left[(size_t) j + 1];
            --n; if (n > 0) f /= n;
        }
        return idx;
    }
    inline juce::String chainBlockName (int b)
    {
        static const char* n[5] = { "RESTORE", "PITCH", "SATURATION", "COMP", "EQ / AIR" };
        return n[juce::jlimit (0, 4, b)];
    }
    inline juce::StringArray stGrids()    { return { "1/4", "1/8", "1/16", "1/32", "1/8 T" }; }   // 1/8 T : triolet, 3 par temps
    inline juce::StringArray panDivs()    { return { "1/2", "1/4", "1/8", "1/16" }; }
    inline juce::StringArray keyNames()   { return { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }; }
    inline juce::StringArray tuneTypes()  { return { "Majeure", "Mineure", "Mineure harmonique", "Penta majeure", "Penta mineure", "Blues", "Dorien", "Phrygien", "Chromatique" }; }
    inline juce::StringArray tuneTypesShort() { return { "MAJ", "MIN", "HARM", "PENTA", "PENTA m", "BLUES", "DOR", "PHRY", "CHROM" }; }
    inline int tuneTypeMask (int type)
    {
        static const int masks[9] = {
            (1<<0)|(1<<2)|(1<<4)|(1<<5)|(1<<7)|(1<<9)|(1<<11),    // majeure
            (1<<0)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<8)|(1<<10),    // mineure
            (1<<0)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<8)|(1<<11),    // mineure harmonique
            (1<<0)|(1<<2)|(1<<4)|(1<<7)|(1<<9),                   // penta majeure
            (1<<0)|(1<<3)|(1<<5)|(1<<7)|(1<<10),                  // penta mineure
            (1<<0)|(1<<3)|(1<<5)|(1<<6)|(1<<7)|(1<<10),           // blues
            (1<<0)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<9)|(1<<10),    // dorien
            (1<<0)|(1<<1)|(1<<3)|(1<<5)|(1<<7)|(1<<8)|(1<<10),    // phrygien
            0xfff };
        return masks[juce::jlimit (0, 8, type)];
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}
