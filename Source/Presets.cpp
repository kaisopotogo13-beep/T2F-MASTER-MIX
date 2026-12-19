#include "PluginProcessor.h"

namespace
{
    using V = std::vector<std::pair<const char*, float>>;

    struct Preset { const char* category; const char* name; V values; };

    // Chaque préréglage part des valeurs par défaut puis modifie ce qui lui est propre
    const std::vector<Preset>& factoryPresets()
    {
        static const std::vector<Preset> p
        {
            { "Essentiels", "Lead Vocal - Pure Clarity & Lush Depth", {} },

            { "Rap & Hip-Hop", "Rap Vocal - Punch & Presence",
              { { pid::voiceProfile, 3 }, { pid::deessAmount, 50 }, { pid::clarity, 55 },
                { pid::satMode, 0 }, { pid::satDrive, 28 }, { pid::reverbMix, 8 }, { pid::spaceDelay, 19 },
                { pid::compAmount, 45 }, { pid::compRatio, 3.5f }, { pid::compAttack, 6 }, { pid::compRelease, 160 },
                { pid::deq2Gain, -1.5f }, { pid::deq3Gain, 3 }, { pid::air, 40 }, { pid::limDrive, 3 } } },

            { "Parole & Réparation", "Podcast / Speech - Broadcast Clean",
              { { pid::voiceProfile, 2 }, { pid::dnAmount, 80 }, { pid::drvAmount, 45 }, { pid::deessAmount, 45 },
                { pid::clarity, 55 }, { pid::satDrive, 10 }, { pid::reverbMix, 0 }, { pid::spaceDelay, 0 },
                { pid::compAmount, 45 }, { pid::compRatio, 3.5f }, { pid::air, 20 }, { pid::limDrive, 3 } } },

            { "R&B, Pop & Chant", "Female Pop - Air & Shine",
              { { pid::voiceProfile, 1 }, { pid::deessFreq, 7800 }, { pid::deessAmount, 50 }, { pid::clarity, 55 },
                { pid::air, 45 }, { pid::deq3Gain, 3.5f }, { pid::reverbMix, 22 }, { pid::spaceSize, 60 },
                { pid::satMode, 2 }, { pid::satDrive, 20 }, { pid::compAmount, 45 } } },

            { "R&B, Pop & Chant", "Male R&B - Warm Tube",
              { { pid::voiceProfile, 0 }, { pid::satMode, 0 }, { pid::satDrive, 28 }, { pid::clarity, 50 },
                { pid::deq1Gain, 2 }, { pid::deq1Freq, 220 }, { pid::reverbMix, 21 }, { pid::spaceDelay, 16 },
                { pid::compAmount, 45 }, { pid::compRelease, 400 }, { pid::air, 30 } } },

            { "Créatif", "Cinematic Voice - Wide Space",
              { { pid::voiceProfile, 4 }, { pid::reverbMix, 38 }, { pid::spaceSize, 85 }, { pid::spaceDelay, 30 },
                { pid::spaceWidth, 95 }, { pid::dblVoices, 2 }, { pid::dblSpread, 90 }, { pid::satMode, 1 },
                { pid::satDrive, 25 }, { pid::compAmount, 40 } } },

            { "Rap & Hip-Hop", "Auto-Tune Hard (Trap)",
              { { pid::voiceProfile, 3 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 100 }, { pid::reverbMix, 14 },
                { pid::spaceDelay, 22 }, { pid::satDrive, 28 }, { pid::compAmount, 45 }, { pid::air, 45 } } },

            { "Essentiels", "Auto-Tune Natural",
              { { pid::tuneScale, 1 }, { pid::tuneAmount, 45 } } },

            { "Parole & Réparation", "Noisy Room Rescue",
              { { pid::dnAmount, 95 }, { pid::heavyCleanse, 1 }, { pid::drvAmount, 70 }, { pid::drvDamp, 65 },
                { pid::resLow, 30 }, { pid::resMid, 25 }, { pid::clarity, 55 }, { pid::reverbMix, 10 } } },

            { "Essentiels", "Doubled Chorus Hook",
              { { pid::dblVoices, 4 }, { pid::dblSpread, 85 }, { pid::dblDetune, 14 }, { pid::reverbMix, 26 },
                { pid::spaceWidth, 90 }, { pid::compAmount, 45 }, { pid::air, 45 } } },

            { "Essentiels", "Clean Natural (Light Touch)",
              { { pid::deessAmount, 25 }, { pid::resLow, 15 },
                { pid::resMid, 10 }, { pid::resHigh, 20 }, { pid::clarity, 35 }, { pid::satDrive, 10 },
                { pid::reverbMix, 10 }, { pid::compAmount, 25 }, { pid::air, 20 }, { pid::limDrive, 1 } } },
            // ---------- Rap & Hip-Hop
            { "Rap & Hip-Hop", "Drill - Dark & Aggressive",
              { { pid::voiceProfile, 3 }, { pid::deessAmount, 50 }, { pid::clarity, 55 },
                { pid::resLow, 30 }, { pid::satMode, 0 }, { pid::satDrive, 28 },
                { pid::compAmount, 45 }, { pid::compRatio, 3.5f }, { pid::compAttack, 4 }, { pid::compRelease, 120 },
                { pid::deq1Freq, 300 }, { pid::deq1Gain, -2.0f }, { pid::deq2Freq, 2600 }, { pid::deq2Gain, 2 },
                { pid::air, 35 }, { pid::reverbMix, 6 }, { pid::spaceSize, 30 }, { pid::spaceDelay, 18 }, { pid::limDrive, 3 } } },

            { "Rap & Hip-Hop", "Drill - Melodic Auto-Tune",
              { { pid::voiceProfile, 3 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 85 }, { pid::clarity, 55 },
                { pid::satDrive, 28 }, { pid::compAmount, 45 }, { pid::compRatio, 3.5f }, { pid::compAttack, 5 },
                { pid::deq1Freq, 280 }, { pid::deq1Gain, -2.0f }, { pid::air, 45 },
                { pid::reverbMix, 13 }, { pid::spaceSize, 45 }, { pid::spaceDelay, 24 }, { pid::limDrive, 3 } } },

            { "Rap & Hip-Hop", "Trap - Melodic Auto-Tune",
              { { pid::voiceProfile, 3 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 75 }, { pid::dblVoices, 2 },
                { pid::dblSpread, 70 }, { pid::dblDetune, 8 }, { pid::satDrive, 25 }, { pid::compAmount, 45 },
                { pid::air, 45 }, { pid::deq3Gain, 3 }, { pid::reverbMix, 19 }, { pid::spaceSize, 55 },
                { pid::spaceDelay, 22 }, { pid::limDrive, 3 } } },

            { "Rap & Hip-Hop", "Boom Bap - Old School Warm",
              { { pid::voiceProfile, 3 }, { pid::satMode, 1 }, { pid::satDrive, 28 }, { pid::clarity, 55 },
                { pid::compAmount, 45 }, { pid::compRatio, 3.5f }, { pid::compAttack, 10 }, { pid::compRelease, 220 },
                { pid::deq1Freq, 180 }, { pid::deq1Gain, 1.5f }, { pid::deq3Gain, -1.0f }, { pid::air, 15 },
                { pid::reverbMix, 10 }, { pid::spaceSize, 30 }, { pid::spaceDelay, 10 }, { pid::limDrive, 3 } } },

            { "Rap & Hip-Hop", "Rap FR - Voix Devant",
              { { pid::voiceProfile, 3 }, { pid::deessAmount, 50 }, { pid::clarity, 55 },
                { pid::satDrive, 28 }, { pid::compAmount, 45 }, { pid::compRatio, 3.5f }, { pid::compAttack, 6 },
                { pid::compRelease, 150 }, { pid::deq2Freq, 3000 }, { pid::deq2Gain, 2.5f }, { pid::air, 40 },
                { pid::reverbMix, 5 }, { pid::spaceDelay, 11 }, { pid::limDrive, 3 } } },

            { "Rap & Hip-Hop", "Adlibs - Wide & Delayed",
              { { pid::voiceProfile, 3 }, { pid::dblVoices, 2 }, { pid::dblSpread, 100 }, { pid::dblDetune, 10 },
                { pid::spaceWidth, 100 }, { pid::spaceDelay, 30 }, { pid::reverbMix, 24 }, { pid::spaceSize, 50 },
                { pid::deq1Freq, 250 }, { pid::deq1Gain, -4.0f }, { pid::compAmount, 45 }, { pid::air, 45 } } },

            // ---------- Rap FR
            { "Rap FR", "Rap FR - Drill Sombre",
              { { pid::voiceProfile, 3 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 40 }, { pid::deessAmount, 50 },
                { pid::clarity, 55 }, { pid::satMode, 0 }, { pid::satDrive, 28 },
                { pid::compAmount, 45 }, { pid::compRatio, 3.5f }, { pid::compAttack, 4 }, { pid::compRelease, 120 },
                { pid::deq1Freq, 300 }, { pid::deq1Gain, -2.0f }, { pid::deq2Freq, 2800 }, { pid::deq2Gain, 2.5f },
                { pid::air, 30 }, { pid::reverbMix, 5 }, { pid::spaceSize, 25 }, { pid::spaceDelay, 16 }, { pid::limDrive, 3 } } },

            { "Rap FR", "Rap FR - Afro Mélodique",
              { { pid::voiceProfile, 3 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 80 }, { pid::dblVoices, 2 },
                { pid::dblSpread, 75 }, { pid::dblDetune, 7 }, { pid::satMode, 2 }, { pid::satDrive, 25 },
                { pid::compAmount, 45 }, { pid::air, 45 }, { pid::deq3Gain, 3 }, { pid::reverbMix, 21 },
                { pid::spaceSize, 50 }, { pid::spaceDelay, 22 }, { pid::spaceWidth, 85 }, { pid::limDrive, 3 } } },

            { "Rap FR", "Rap FR - Marseille Auto-Tune",
              { { pid::voiceProfile, 3 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 72 }, { pid::dblVoices, 1 },
                { pid::dblSpread, 60 }, { pid::satMode, 0 }, { pid::satDrive, 25 }, { pid::compAmount, 45 },
                { pid::compRatio, 3.5f }, { pid::air, 45 }, { pid::deq1Freq, 250 }, { pid::deq1Gain, -2.0f },
                { pid::deq3Gain, 3.5f }, { pid::reverbMix, 18 }, { pid::spaceSize, 45 }, { pid::spaceDelay, 30 }, { pid::limDrive, 3 } } },

            { "Rap FR", "Rap FR - Mélodique Street",
              { { pid::voiceProfile, 3 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 70 }, { pid::dblVoices, 1 },
                { pid::dblSpread, 55 }, { pid::satDrive, 28 }, { pid::compAmount, 45 }, { pid::compRatio, 3.5f },
                { pid::air, 45 }, { pid::reverbMix, 14 }, { pid::spaceDelay, 22 }, { pid::limDrive, 3 } } },

            { "Rap FR", "Drill FR - Grave & Lente",
              { { pid::voiceProfile, 3 }, { pid::formant, -1.5f }, { pid::tuneScale, 1 }, { pid::tuneAmount, 50 },
                { pid::satMode, 0 }, { pid::satDrive, 28 }, { pid::compAmount, 45 }, { pid::compRatio, 3.5f },
                { pid::deq1Freq, 150 }, { pid::deq1Gain, 1.5f }, { pid::air, 25 }, { pid::reverbMix, 8 },
                { pid::spaceDelay, 19 }, { pid::limDrive, 3 } } },

            { "Rap FR", "Rap FR - Sombre & Intime",
              { { pid::voiceProfile, 3 }, { pid::clarity, 55 }, { pid::satMode, 1 }, { pid::satDrive, 28 },
                { pid::compAmount, 45 }, { pid::compRatio, 3.5f }, { pid::compRelease, 300 }, { pid::air, 20 },
                { pid::deq3Gain, -1.0f }, { pid::reverbMix, 19 }, { pid::spaceSize, 40 }, { pid::spaceDelay, 10 } } },

            { "Rap FR", "Cloud Rap - Planant",
              { { pid::voiceProfile, 3 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 80 }, { pid::dblVoices, 2 },
                { pid::dblSpread, 90 }, { pid::dblDetune, 12 }, { pid::satMode, 2 }, { pid::satDrive, 20 },
                { pid::air, 45 }, { pid::reverbMix, 43 }, { pid::spaceSize, 85 }, { pid::spaceDelay, 30 }, { pid::spaceWidth, 100 } } },

            // ---------- Afro & Dancehall
            { "Afro & Dancehall", "Afrobeats - Silky Lead",
              { { pid::tuneScale, 1 }, { pid::tuneAmount, 55 }, { pid::satMode, 2 }, { pid::satDrive, 28 },
                { pid::clarity, 55 }, { pid::compAmount, 45 }, { pid::compRelease, 300 }, { pid::air, 45 },
                { pid::reverbMix, 24 }, { pid::spaceSize, 55 }, { pid::spaceDelay, 19 }, { pid::spaceWidth, 80 } } },

            { "Afro & Dancehall", "Afro Trap - Bounce",
              { { pid::voiceProfile, 3 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 65 }, { pid::dblVoices, 1 },
                { pid::dblSpread, 60 }, { pid::satDrive, 28 }, { pid::compAmount, 45 }, { pid::compRatio, 3.5f },
                { pid::air, 40 }, { pid::reverbMix, 14 }, { pid::spaceDelay, 26 }, { pid::limDrive, 3 } } },

            { "Afro & Dancehall", "Dancehall - Bright & Punchy",
              { { pid::voiceProfile, 3 }, { pid::satMode, 0 }, { pid::satDrive, 28 }, { pid::clarity, 55 },
                { pid::compAmount, 45 }, { pid::compRatio, 3.5f }, { pid::compAttack, 5 }, { pid::air, 45 },
                { pid::deq3Gain, 3 }, { pid::reverbMix, 11 }, { pid::spaceDelay, 22 }, { pid::limDrive, 3 } } },

            // ---------- R&B, Pop & Chant
            { "R&B, Pop & Chant", "R&B - Silky Harmonies",
              { { pid::voiceProfile, 1 }, { pid::dblVoices, 2 }, { pid::dblSpread, 80 }, { pid::dblDetune, 6 },
                { pid::satMode, 2 }, { pid::satDrive, 20 }, { pid::compAmount, 45 }, { pid::air, 45 },
                { pid::reverbMix, 29 }, { pid::spaceSize, 65 }, { pid::spaceDelay, 13 }, { pid::spaceWidth, 85 } } },

            { "R&B, Pop & Chant", "Ballad - Big Hall",
              { { pid::clarity, 50 }, { pid::compAmount, 40 }, { pid::compRelease, 500 }, { pid::air, 40 },
                { pid::reverbMix, 38 }, { pid::spaceSize, 90 }, { pid::spaceDelay, 13 }, { pid::spaceWidth, 90 },
                { pid::satMode, 2 }, { pid::satDrive, 15 } } },

            { "R&B, Pop & Chant", "Backing Vocals - Soft & Wide",
              { { pid::deessAmount, 50 }, { pid::compAmount, 45 }, { pid::deq1Freq, 300 }, { pid::deq1Gain, -3.0f },
                { pid::air, 40 }, { pid::dblVoices, 2 }, { pid::dblSpread, 95 }, { pid::spaceWidth, 100 },
                { pid::reverbMix, 29 }, { pid::spaceSize, 60 }, { pid::limDrive, 2 } } },

            { "R&B, Pop & Chant", "Gospel / Soul - Live Warmth",
              { { pid::satMode, 0 }, { pid::satDrive, 28 }, { pid::compAmount, 45 }, { pid::compRelease, 350 },
                { pid::clarity, 55 }, { pid::air, 35 }, { pid::reverbMix, 27 }, { pid::spaceSize, 75 }, { pid::spaceDelay, 10 } } },

            // ---------- Créatif
            { "Créatif", "Chiptune - 8-Bit Robot",
              { { pid::tuneScale, 1 }, { pid::tuneAmount, 100 }, { pid::formant, 3 }, { pid::satMode, 1 },
                { pid::satDrive, 60 }, { pid::clarity, 55 }, { pid::compAmount, 55 }, { pid::reverbMix, 10 },
                { pid::spaceSize, 20 }, { pid::spaceDelay, 35 }, { pid::air, 30 } } },

            { "Créatif", "Monster Voice (Formant -)",
              { { pid::formant, -6.0f }, { pid::satMode, 0 }, { pid::satDrive, 50 }, { pid::compAmount, 50 },
                { pid::reverbMix, 20 }, { pid::spaceSize, 60 } } },

            { "Créatif", "Chipmunk Voice (Formant +)",
              { { pid::formant, 7 }, { pid::compAmount, 40 }, { pid::air, 30 }, { pid::reverbMix, 12 } } },

            { "Créatif", "Dream Space - Ethereal",
              { { pid::dblVoices, 3 }, { pid::dblSpread, 100 }, { pid::dblDetune, 18 }, { pid::reverbMix, 55 },
                { pid::spaceSize, 100 }, { pid::spaceDelay, 45 }, { pid::spaceWidth, 100 }, { pid::air, 45 } } },

            // ---------- Parole & Réparation
            { "Parole & Réparation", "Voice-Over - Deep Radio",
              { { pid::voiceProfile, 2 }, { pid::dnAmount, 70 }, { pid::clarity, 55 }, { pid::satMode, 0 },
                { pid::satDrive, 25 }, { pid::compAmount, 45 }, { pid::compRatio, 3.5f }, { pid::deq1Freq, 120 },
                { pid::deq1Gain, 2 }, { pid::reverbMix, 0 }, { pid::spaceDelay, 0 }, { pid::limDrive, 3 } } },

            { "Parole & Réparation", "Phone Recording Rescue",
              { { pid::dnAmount, 90 }, { pid::heavyCleanse, 1 }, { pid::drvAmount, 50 }, { pid::resLow, 30 },
                { pid::resMid, 25 }, { pid::resHigh, 30 }, { pid::clarity, 55 }, { pid::air, 45 },
                { pid::reverbMix, 8 }, { pid::spaceDelay, 0 } } },

            { "Parole & Réparation", "Whisper / ASMR",
              { { pid::voiceProfile, 2 }, { pid::dnAmount, 85 }, { pid::deessAmount, 50 }, { pid::declickSens, 70 },
                { pid::compAmount, 45 }, { pid::air, 45 }, { pid::reverbMix, 8 }, { pid::spaceDelay, 0 } } },

            { "Parole & Réparation", "Live Stage Vocal",
              { { pid::clarity, 55 }, { pid::compAmount, 45 }, { pid::reverbMix, 18 },
                { pid::spaceDelay, 8 }, { pid::limDrive, 3 } } },

            // ---- v2.0c : 8 PRESETS D'USINE calibrés (ajoutés à la fin : les numéros des anciens presets ne bougent pas,
            //      le menu les affiche en premier)
            { "USINE", "Rap Front & Punchy",
              { { pid::liveMonitor, 0 }, { pid::voiceProfile, 3 }, { pid::deessAmount, 30 }, { pid::clarity, 55 }, { pid::resMid, 25 }, { pid::resHigh, 30 },
                { pid::satMode, 0 }, { pid::satDrive, 18 }, { pid::reverbMix, 0 }, { pid::spaceDelay, 0 },
                { pid::compAmount, 55 }, { pid::compRatio, 4 }, { pid::compAttack, 3 }, { pid::compRelease, 90 },
                { pid::deq2Freq, 3000 }, { pid::deq2Gain, 3 }, { pid::deq3Gain, 1.5f }, { pid::air, 30 }, { pid::limDrive, 3 } } },

            { "USINE", "Trap Auto-Tune & Space",
              { { pid::liveMonitor, 0 }, { pid::voiceProfile, 3 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 100 }, { pid::tuneRetune, 7 }, { pid::tuneHumanize, 0 },
                { pid::satMode, 0 }, { pid::satDrive, 22 }, { pid::satMix, 70 }, { pid::dblVoices, 2 }, { pid::dblSpread, 40 }, { pid::dblMix, 55 },
                { pid::deessAmount, 45 }, { pid::compAmount, 50 }, { pid::compRatio, 4 }, { pid::compAttack, 5 }, { pid::compRelease, 140 },
                { pid::reverbMix, 14 }, { pid::spaceSize, 45 }, { pid::spaceDelay, 30 }, { pid::air, 40 }, { pid::limDrive, 3 } } },

            { "USINE", "R&B / Pop Silk",
              { { pid::liveMonitor, 0 }, { pid::voiceProfile, 0 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 85 }, { pid::tuneRetune, 12 }, { pid::tuneHumanize, 25 },
                { pid::satMode, 2 }, { pid::satDrive, 16 }, { pid::deessAmount, 45 }, { pid::compAmount, 45 }, { pid::compRelease, 300 },
                { pid::air, 62 }, { pid::deq3Gain, 3.5f }, { pid::reverbMix, 30 }, { pid::spaceSize, 78 }, { pid::spaceDelay, 14 },
                { pid::spaceWidth, 85 }, { pid::dblVoices, 1 }, { pid::dblSpread, 50 }, { pid::dblMix, 45 } } },

            { "USINE", "Afro Warm & Groovy",
              { { pid::liveMonitor, 0 }, { pid::voiceProfile, 0 }, { pid::satMode, 1 }, { pid::satDrive, 26 }, { pid::clarity, 45 },
                { pid::compAmount, 35 }, { pid::compRatio, 2.5f }, { pid::compAttack, 15 }, { pid::compRelease, 260 },
                { pid::deq1Freq, 220 }, { pid::deq1Gain, 1.5f }, { pid::air, 35 },
                { pid::reverbMix, 12 }, { pid::spaceSize, 40 }, { pid::spaceDelay, 26 }, { pid::spaceWidth, 80 } } },

            { "USINE", "Drill Dark & Aggressive",
              { { pid::liveMonitor, 0 }, { pid::voiceProfile, 3 }, { pid::clarity, 60 }, { pid::resLow, 45 }, { pid::resMid, 45 }, { pid::resHigh, 45 },
                { pid::deq1Freq, 120 }, { pid::deq1Gain, -6 }, { pid::satMode, 0 }, { pid::satDrive, 48 },
                { pid::compAmount, 65 }, { pid::compRatio, 6 }, { pid::compAttack, 2 }, { pid::compRelease, 110 }, { pid::compMix, 60 },
                { pid::deessAmount, 45 }, { pid::reverbMix, 6 }, { pid::spaceDelay, 10 }, { pid::air, 25 }, { pid::limDrive, 4 } } },

            { "USINE", "Podcast / Voix Off Broadcast",
              { { pid::liveMonitor, 0 }, { pid::voiceProfile, 2 }, { pid::dnAmount, 70 }, { pid::drvAmount, 50 }, { pid::plosiveSens, 85 }, { pid::declickSens, 60 },
                { pid::deq1Freq, 200 }, { pid::deq1Gain, 2 }, { pid::clarity, 50 }, { pid::satMode, 2 }, { pid::satDrive, 8 },
                { pid::deessAmount, 45 }, { pid::compAmount, 50 }, { pid::compRatio, 3.5f }, { pid::reverbMix, 0 }, { pid::spaceDelay, 0 },
                { pid::air, 20 }, { pid::limDrive, 4 }, { pid::limCeiling, -1 } } },

            { "USINE", "Live Record (Zero Latency)",
              { { pid::liveMonitor, 1 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 70 }, { pid::tuneRetune, 20 },
                { pid::compAmount, 40 }, { pid::compAttack, 8 }, { pid::reverbMix, 15 }, { pid::spaceDelay, 0 }, { pid::limDrive, 2 } } },

            { "USINE", "Init / Clean Slate",
              { { pid::liveMonitor, 0 }, { pid::deessAmount, 0 }, { pid::declickOn, 0 }, { pid::resLow, 0 }, { pid::resMid, 0 }, { pid::resHigh, 0 }, { pid::clarity, 0 },
                { pid::tuneAmount, 0 }, { pid::satDrive, 0 }, { pid::reverbMix, 0 }, { pid::spaceDelay, 0 }, { pid::air, 0 },
                { pid::compAmount, 0 }, { pid::deqDynamic, 0 }, { pid::deq2Gain, 0 }, { pid::deq3Gain, 0 }, { pid::limDrive, 0 } } },
        };
        return p;
    }

    void setParam (juce::AudioProcessorValueTreeState& s, const juce::String& id, float realValue)
    {
        if (auto* prm = s.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (realValue));
            prm->endChangeGesture();
        }
    }
}

juce::String T2FMasterMixProcessor::presetCategory (int i)
{
    return juce::isPositiveAndBelow (i, (int) factoryPresets().size()) ? juce::String::fromUTF8 (factoryPresets()[(size_t) i].category) : juce::String();
}

juce::StringArray T2FMasterMixProcessor::presetNames()
{
    juce::StringArray s;
    for (auto& p : factoryPresets()) s.add (juce::String::fromUTF8 (p.name));
    return s;
}

int T2FMasterMixProcessor::getNumPrograms()                    { return (int) factoryPresets().size(); }
void T2FMasterMixProcessor::setCurrentProgram (int index)      { loadPreset (index); }
const juce::String T2FMasterMixProcessor::getProgramName (int i)
{
    return juce::isPositiveAndBelow (i, (int) factoryPresets().size()) ? juce::String::fromUTF8 (factoryPresets()[(size_t) i].name) : juce::String();
}

void T2FMasterMixProcessor::loadPreset (int index)
{
    const auto& all = factoryPresets();
    if (! juce::isPositiveAndBelow (index, (int) all.size())) return;
    currentPreset = index;
    undo.beginNewTransaction ("Preset");

    // les réglages globaux (bypass, live, sur-échantillonnage, auto-gain) ne changent pas
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            const auto id = r->getParameterID();
            if (id == pid::bypass || id == pid::liveMonitor || id == pid::oversampling || id == pid::autoGain) continue;
            // le module AI FX garde ses réglages quand on change de preset
            if (id.startsWith ("aiFx") || id.startsWith ("backverb") || id.startsWith ("reverse") || id.startsWith ("echo") || id.startsWith ("stutter") || id.startsWith ("radio")
                || id.startsWith ("adlib")) continue;
            r->beginChangeGesture();
            r->setValueNotifyingHost (r->getDefaultValue());
            r->endChangeGesture();
        }
    for (auto& kv : all[(size_t) index].values) setParam (apvts, kv.first, kv.second);
    undo.beginNewTransaction();
}

//==============================================================================
// AI ASSIST : transforme l'analyse de la voix en réglages
void T2FMasterMixProcessor::applyAssistReport (const t2f::dsp::VoiceAnalyzer::Report& r)
{
    undo.beginNewTransaction ("AI Assist");
    juce::StringArray notes;

    // Profil de voix (seulement entre homme / femme si l'un des deux est choisi)
    const int prof = (int) pProfile.get();
    int newProf = prof;
    if ((prof == 0 || prof == 1) && r.pitchHz > 0.0f)
    {
        newProf = r.pitchHz < 165.0f ? 0 : 1;
        setParam (apvts, pid::voiceProfile, (float) newProf);
        notes.add (newProf == 0 ? juce::String::fromUTF8 ("voix grave") : juce::String::fromUTF8 ("voix aiguë"));
    }

    // Bruit de fond
    const float snr = r.snrDb;
    float dn = snr > 50 ? 0.0f : snr > 40 ? 20.0f : snr > 30 ? 45.0f : 75.0f;
    setParam (apvts, pid::dnAmount, dn);
    setParam (apvts, pid::heavyCleanse, snr < 25.0f ? 1.0f : 0.0f);
    notes.add (snr > 55 ? juce::String::fromUTF8 ("très peu de bruit") : snr > 30 ? juce::String::fromUTF8 ("bruit modéré")
                        : juce::String::fromUTF8 ("bruit important"));

    // Réverbération de la pièce
    const float drv = r.tailDb > -12.0f ? 45.0f : r.tailDb > -20.0f ? 25.0f : 0.0f;
    setParam (apvts, pid::drvAmount, drv);
    if (drv >= 25.0f) notes.add (juce::String::fromUTF8 ("pièce qui résonne"));

    // Sifflantes
    const float ds = r.sibilanceRatio > 0.12f ? 65.0f : r.sibilanceRatio > 0.06f ? 45.0f : 25.0f;
    setParam (apvts, pid::deessAmount, ds);
    setParam (apvts, pid::deessFreq, newProf == 1 ? 7500.0f : 6200.0f);
    if (ds >= 65.0f) notes.add (juce::String::fromUTF8 ("sifflantes fortes"));

    // Boue et présence
    setParam (apvts, pid::clarity, r.mudRatio > 0.30f ? 72.0f : r.mudRatio > 0.18f ? 58.0f : 45.0f);
    if (r.mudRatio > 0.30f) notes.add (juce::String::fromUTF8 ("bas-médiums chargés"));
    setParam (apvts, pid::resMid, r.presenceRatio > 0.22f ? 45.0f : 25.0f);
    setParam (apvts, pid::resHigh, r.presenceRatio > 0.22f ? 55.0f : 40.0f);

    // Air
    setParam (apvts, pid::air, r.airRatio < 0.004f ? 60.0f : r.airRatio < 0.012f ? 40.0f : 22.0f);

    // Dynamique (écart crête / niveau moyen)
    const float crest = r.peakDb - r.voiceDb;
    setParam (apvts, pid::compAmount, crest > 20.0f ? 58.0f : crest > 14.0f ? 45.0f : 32.0f);
    setParam (apvts, pid::compRatio, crest > 20.0f ? 4.0f : 3.0f);

    undo.beginNewTransaction();
    assistMessage = juce::String::fromUTF8 ("AI Assist : ") + notes.joinIntoString (", ") + ".";
}
