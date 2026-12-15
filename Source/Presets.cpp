#include "PluginProcessor.h"

namespace
{
    using V = std::vector<std::pair<const char*, float>>;

    struct Preset { const char* name; V values; };

    // Chaque préréglage part des valeurs par défaut puis modifie ce qui lui est propre
    const std::vector<Preset>& factoryPresets()
    {
        static const std::vector<Preset> p
        {
            { "Lead Vocal - Pure Clarity & Lush Depth", {} },

            { "Rap Vocal - Punch & Presence",
              { { pid::voiceProfile, 3 }, { pid::dnAmount, 45 }, { pid::deessAmount, 50 }, { pid::clarity, 65 },
                { pid::satMode, 0 }, { pid::satDrive, 35 }, { pid::reverbMix, 8 }, { pid::spaceDelay, 22 },
                { pid::compAmount, 55 }, { pid::compRatio, 4.5f }, { pid::compAttack, 6 }, { pid::compRelease, 160 },
                { pid::deq2Gain, -1.5f }, { pid::deq3Gain, 3.0f }, { pid::air, 40 }, { pid::limDrive, 5 } } },

            { "Podcast / Speech - Broadcast Clean",
              { { pid::voiceProfile, 2 }, { pid::dnAmount, 80 }, { pid::drvAmount, 45 }, { pid::deessAmount, 45 },
                { pid::clarity, 70 }, { pid::satDrive, 10 }, { pid::reverbMix, 0 }, { pid::spaceDelay, 0 },
                { pid::compAmount, 60 }, { pid::compRatio, 3.5f }, { pid::air, 20 }, { pid::limDrive, 4 } } },

            { "Female Pop - Air & Shine",
              { { pid::voiceProfile, 1 }, { pid::deessFreq, 7800 }, { pid::deessAmount, 50 }, { pid::clarity, 60 },
                { pid::air, 70 }, { pid::deq3Gain, 3.5f }, { pid::reverbMix, 24 }, { pid::spaceSize, 60 },
                { pid::satMode, 2 }, { pid::satDrive, 20 }, { pid::compAmount, 45 } } },

            { "Male R&B - Warm Tube",
              { { pid::voiceProfile, 0 }, { pid::satMode, 0 }, { pid::satDrive, 45 }, { pid::clarity, 50 },
                { pid::deq1Gain, 2.0f }, { pid::deq1Freq, 220 }, { pid::reverbMix, 22 }, { pid::spaceDelay, 18 },
                { pid::compAmount, 45 }, { pid::compRelease, 400 }, { pid::air, 30 } } },

            { "Cinematic Voice - Wide Space",
              { { pid::voiceProfile, 4 }, { pid::reverbMix, 38 }, { pid::spaceSize, 85 }, { pid::spaceDelay, 30 },
                { pid::spaceWidth, 95 }, { pid::dblVoices, 2 }, { pid::dblSpread, 90 }, { pid::satMode, 1 },
                { pid::satDrive, 25 }, { pid::compAmount, 40 } } },

            { "Auto-Tune Hard (Trap)",
              { { pid::voiceProfile, 3 }, { pid::tuneScale, 1 }, { pid::tuneAmount, 100 }, { pid::reverbMix, 15 },
                { pid::spaceDelay, 25 }, { pid::satDrive, 30 }, { pid::compAmount, 55 }, { pid::air, 45 } } },

            { "Auto-Tune Natural",
              { { pid::tuneScale, 1 }, { pid::tuneAmount, 45 } } },

            { "Noisy Room Rescue",
              { { pid::dnAmount, 95 }, { pid::heavyCleanse, 1 }, { pid::drvAmount, 70 }, { pid::drvDamp, 65 },
                { pid::resLow, 55 }, { pid::resMid, 40 }, { pid::clarity, 70 }, { pid::reverbMix, 10 } } },

            { "Doubled Chorus Hook",
              { { pid::dblVoices, 4 }, { pid::dblSpread, 85 }, { pid::dblDetune, 14 }, { pid::reverbMix, 26 },
                { pid::spaceWidth, 90 }, { pid::compAmount, 45 }, { pid::air, 45 } } },

            { "Clean Natural (Light Touch)",
              { { pid::dnAmount, 30 }, { pid::drvAmount, 0 }, { pid::deessAmount, 25 }, { pid::resLow, 15 },
                { pid::resMid, 10 }, { pid::resHigh, 20 }, { pid::clarity, 35 }, { pid::satDrive, 10 },
                { pid::reverbMix, 10 }, { pid::compAmount, 25 }, { pid::air, 20 }, { pid::limDrive, 1 } } },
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

juce::StringArray T2FMasterMixProcessor::presetNames()
{
    juce::StringArray s;
    for (auto& p : factoryPresets()) s.add (p.name);
    return s;
}

int T2FMasterMixProcessor::getNumPrograms()                    { return (int) factoryPresets().size(); }
void T2FMasterMixProcessor::setCurrentProgram (int index)      { loadPreset (index); }
const juce::String T2FMasterMixProcessor::getProgramName (int i)
{
    return juce::isPositiveAndBelow (i, (int) factoryPresets().size()) ? juce::String (factoryPresets()[(size_t) i].name) : juce::String();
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
    float dn = snr > 55 ? 15.0f : snr > 42 ? 35.0f : snr > 30 ? 60.0f : 85.0f;
    setParam (apvts, pid::dnAmount, dn);
    setParam (apvts, pid::heavyCleanse, snr < 25.0f ? 1.0f : 0.0f);
    notes.add (snr > 55 ? juce::String::fromUTF8 ("très peu de bruit") : snr > 30 ? juce::String::fromUTF8 ("bruit modéré")
                        : juce::String::fromUTF8 ("bruit important"));

    // Réverbération de la pièce
    const float drv = r.tailDb > -12.0f ? 60.0f : r.tailDb > -20.0f ? 38.0f : r.tailDb > -28.0f ? 20.0f : 8.0f;
    setParam (apvts, pid::drvAmount, drv);
    if (drv >= 38.0f) notes.add (juce::String::fromUTF8 ("pièce qui résonne"));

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
