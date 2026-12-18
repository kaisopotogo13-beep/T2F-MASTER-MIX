// Rendu hors-ligne d'un fichier à travers le plugin, avec réglages en ligne de commande
//   --render in.wav out.wav [neutral] id=valeur ...
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/PluginProcessor.h"
#include <cstdio>
#include <cstdlib>

namespace
{
    struct FixedTempo : juce::AudioPlayHead
    {
        double bpm = 120.0, sr = 48000.0; long long pos = 0; bool play = false;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo i; i.setBpm (bpm);
            if (play) { i.setIsPlaying (true); i.setPpqPosition (pos / sr * bpm / 60.0); i.setTimeInSamples (pos); i.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 }); }
            return i;
        }
    };
}

int renderMain (int argc, char** argv)
{
    static FixedTempo head;
    if (auto* b = std::getenv ("T2F_BPM")) head.bpm = std::atof (b);
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (argv[2])));
    if (rd == nullptr) return 1;
    const double sr = rd->sampleRate;
    const int n = (int) rd->lengthInSamples;
    juce::AudioBuffer<float> buf (2, n);
    rd->read (&buf, 0, n, 0, true, true);

    T2FMasterMixProcessor p;
    p.setPlayConfigDetails (2, 2, sr, 512);
    p.setPlayHead (&head);
    auto set = [&] (const juce::String& id, float v)
    {
        if (auto* prm = p.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
        else std::printf ("paramètre inconnu %s\n", id.toRawUTF8());
    };
    for (int i = 4; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "neutral")
        {
            for (auto id : { pid::dnAmount, pid::deessAmount, pid::drvAmount, pid::resLow, pid::resMid, pid::resHigh, pid::clarity,
                             pid::tuneScale, pid::formant, pid::satDrive, pid::reverbMix, pid::spaceDelay, pid::dblVoices, pid::air,
                             pid::compAmount, pid::deq1Gain, pid::deq2Gain, pid::deq3Gain, pid::limDrive, pid::autoGain,
                             pid::harmonicRec, pid::declickOn })
                set (id, 0.0f);
        }
        else if (a.startsWith ("preset=")) p.loadPreset (a.fromFirstOccurrenceOf ("=", false, false).getIntValue());
        else if (a.contains ("=")) set (a.upToFirstOccurrenceOf ("=", false, false), a.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    }
    if (std::getenv ("T2F_DUMP"))
        for (auto* prm : p.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                if (std::abs (r->getValue() - r->getDefaultValue()) > 1e-4f)
                    std::printf ("%s = %s\n", r->getParameterID().toRawUTF8(), r->getCurrentValueAsText().toRawUTF8());
    // PISTE FX de test : T2F_TRACK="type:debut:fin,..." (en noires) ; la lecture avance comme dans un logiciel
    if (auto* tr = std::getenv ("T2F_TRACK"))
    {
        std::vector<t2f::FxBlock> v;
        for (auto& item : juce::StringArray::fromTokens (tr, ",", ""))
        {
            auto f = juce::StringArray::fromTokens (item, ":", "");
            if (f.size() == 3) v.push_back ({ f[0].getIntValue(), f[1].getDoubleValue(), f[2].getDoubleValue() });
        }
        p.fxTrack.setBlocks (v);
        head.play = true; head.sr = sr;
    }
    p.prepareToPlay (sr, 512);
    const int L = p.getLatencySamples();
    juce::AudioBuffer<float> out (2, n); out.clear();
    juce::AudioBuffer<float> blk (2, 512);
    juce::MidiBuffer m;
    for (int off = 0; off < n + L; off += 512)
    {
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) blk.setSample (c, i, off + i < n ? buf.getSample (c, off + i) : 0.0f);
        head.pos = off;
        p.processBlock (blk, m);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { const int o = off + i - L; if (o >= 0 && o < n) out.setSample (c, o, blk.getSample (c, i)); }
    }
    std::printf ("clicks=%d  compGR=%.1f limGR=%.1f\n", p.meters.clicks.load(), p.meters.compGr.load(), p.meters.limGr.load());
    juce::File of (argv[3]); of.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (of), sr, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (out, 0, n);
    return 0;
}
