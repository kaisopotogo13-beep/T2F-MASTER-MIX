// Vérification de TOUS les potards :  --sweep voix.wav
//  A) chaque paramètre, changé dès le début, modifie-t-il le son ?
//  B) changé en pleine lecture, au bout de combien de temps le son change-t-il ?
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/PluginProcessor.h"
#include <cstdio>

namespace
{
    struct Head : juce::AudioPlayHead
    {
        double bpm = 123.0, sr = 48000.0; long long pos = 0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo i; i.setBpm (bpm); i.setIsPlaying (true);
            i.setPpqPosition (pos / sr * bpm / 60.0); i.setTimeInSamples (pos);
            i.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            return i;
        }
    };

    struct Change { juce::String id; float norm; int at; };

    juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& in, double sr, const juce::Array<Change>& changes)
    {
        static Head head; head.sr = sr;
        T2FMasterMixProcessor p;
        p.setPlayConfigDetails (2, 2, sr, 256);
        p.setPlayHead (&head);
        auto setN = [&] (const juce::String& id, float n) { if (auto* prm = p.apvts.getParameter (id)) prm->setValueNotifyingHost (n); };
        auto set = [&] (const juce::String& id, float v) { if (auto* prm = p.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
        // configuration de base : tous les modules au travail
        p.setCurrentProgram (11);
        set (pid::tuneScale, 5); set (pid::aiOn, 1); set (pid::aiRate, 1); set (pid::dblVoices, 2);
        set (pid::ecOn, 1); set (pid::rvOn, 1); set (pid::stOn, 1); set (pid::bvOn, 1); set (pid::panOn, 1);
        p.fxTrack.setBlocks ({ { 7, 0, 16 }, { 2, 1, 2 }, { 0, 3, 3.5 }, { 8, 4, 5 }, { 3, 6, 7 }, { 1, 8, 8.5 }, { 5, 9.5, 10.5 }, { 4, 11, 12 }, { 6, 12, 14 } });
        for (auto& c : changes) if (c.at <= 0) setN (c.id, c.norm);
        p.prepareToPlay (sr, 256);
        const int L = p.getLatencySamples(), n = in.getNumSamples();
        juce::AudioBuffer<float> out (2, n); out.clear();
        juce::AudioBuffer<float> blk (2, 256); juce::MidiBuffer m;
        for (int off = 0; off < n + L; off += 256)
        {
            for (auto& c : changes) if (c.at > 0 && off <= c.at && c.at < off + 256) setN (c.id, c.norm);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 256; ++i) blk.setSample (ch, i, off + i < n ? in.getSample (ch, off + i) : 0.0f);
            head.pos = off;
            p.processBlock (blk, m);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 256; ++i) { const int o = off + i - L; if (o >= 0 && o < n) out.setSample (ch, o, blk.getSample (ch, i)); }
        }
        return out;
    }

    double diffDb (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from = 0)
    {
        double e = 0, r = 0;
        for (int ch = 0; ch < 2; ++ch) for (int i = from; i < a.getNumSamples(); ++i) { const double d = a.getSample (ch, i) - b.getSample (ch, i); e += d * d; r += (double) b.getSample (ch, i) * b.getSample (ch, i); }
        return 10.0 * std::log10 ((e + 1e-20) / (r + 1e-20));
    }
    int firstDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from)
    {
        for (int i = std::max (0, from - 48000); i < a.getNumSamples(); ++i)
            for (int ch = 0; ch < 2; ++ch) if (std::abs (a.getSample (ch, i) - b.getSample (ch, i)) > 1.0e-4f) return i;
        return -1;
    }
}

int sweepMain (const char* path)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (juce::String::fromUTF8 (path))));
    if (rd == nullptr) return 1;
    const double sr = rd->sampleRate;
    juce::AudioBuffer<float> in (2, (int) rd->lengthInSamples);
    rd->read (&in, 0, in.getNumSamples(), 0, true, true);

    const auto base = render (in, sr, {});
    T2FMasterMixProcessor ref;
    const int half = in.getNumSamples() / 2;
    int dead = 0, total = 0;
    for (auto* prm : ref.getParameters())
    {
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm);
        if (rp == nullptr) continue;
        const auto id = rp->getParameterID();
        if (id == pid::bypass) continue;
        ++total;
        const float def = rp->getDefaultValue();
        const float to = def < 0.5f ? 1.0f : 0.0f;
        const auto a = render (in, sr, { { id, to, 0 } });
        const double dA = diffDb (a, base);
        const auto b = render (in, sr, { { id, to, half } });
        const int fd = firstDiff (b, base, half);
        const double reactMs = fd < 0 ? -1.0 : std::max (0.0, (fd - half) * 1000.0 / sr);
        const bool works = dA > -70.0;
        if (! works) ++dead;
        std::printf ("%-24s %-6s change %7.1f dB   reaction %7.1f ms\n", id.toRawUTF8(), works ? "OK" : "AUCUN", dA, reactMs);
    }
    std::printf ("=== %d paramètres, %d sans effet audible dans ce test\n", total, dead);
    return 0;
}
