#include <cstdlib>
// Capture de l'interface (sans écran) pour vérification visuelle
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>
#include "../Source/PluginEditor.h"

int snapshotMain (const char* path, float scale)
{
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    p->setPlayConfigDetails (2, 2, 48000, 512);
    p->prepareToPlay (48000, 512);
    // un peu de signal pour animer les affichages
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
    juce::Random r (1);
    if (std::getenv ("T2F_SNAP_TRACK"))
        if (auto* tp = dynamic_cast<T2FMasterMixProcessor*> (p.get()))
        {
            tp->fxTrack.setBlocks ({ { 4, 0, 16 }, { 0, 15, 16 }, { 2, 23, 24 }, { 3, 31, 32 }, { 1, 39, 40 }, { 2, 47, 48 }, { 4, 48, 56 } });
            for (int q = 0; q < 4 * 44; ++q)
            {
                const double qq = q * 0.25; const bool voc = std::fmod (qq, 4.0) < 3.4;
                tp->fxTrack.recordLevel (qq, voc ? 0.25f + 0.25f * (float) std::abs (std::sin (qq * 3.1)) : 0.01f);
            }
            tp->fxTrack.playPpq = 42.0;
        }
    if (auto* lg = std::getenv ("T2F_SNAP_LANG")) t2f::ui::langIndex() = std::atoi (lg);
    if (auto* tp = dynamic_cast<T2FMasterMixProcessor*> (p.get())) if (auto* lg = std::getenv ("T2F_SNAP_LANG")) tp->apvts.state.setProperty ("lang", std::atoi (lg), nullptr);
    if (std::getenv ("T2F_SNAP_PITCH"))
        if (auto* tp = dynamic_cast<T2FMasterMixProcessor*> (p.get()))
        {
            auto c = T2FMasterMixEditor::makePitchPanel (tp->apvts);
            c->setSize (440, 330);
            auto img = c->createComponentSnapshot (c->getLocalBounds(), true, 2.0f);
            juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile ("pitch.png"));
            f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
        }
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    ed->setSize ((int) (1928 * scale), (int) (1172 * scale));
    for (int k = 0; k < 400; ++k)
    {
        for (int i = 0; i < 512; ++i)
        {
            const double t = (k * 512 + i) / 48000.0;
            const float v = 0.2f * (float) (std::sin (2 * juce::MathConstants<double>::pi * 180 * t) + 0.5 * std::sin (2 * juce::MathConstants<double>::pi * 360 * t) + 0.3 * std::sin (2 * juce::MathConstants<double>::pi * 720 * t)
                                            + 0.2 * std::sin (2 * juce::MathConstants<double>::pi * 2500 * t)) + 0.01f * (r.nextFloat() - 0.5f);
            b.setSample (0, i, v); b.setSample (1, i, v);
        }
        p->processBlock (b, m);
        if (k % 3 == 0) if (auto* e = dynamic_cast<T2FMasterMixEditor*> (ed.get())) { e->refreshDisplays(); if (std::getenv ("T2F_SNAP_LICENSE")) e->openLicensePanel(); if (std::getenv ("T2F_SNAP_AI")) { e->openAiPanel(); if (std::getenv ("T2F_SNAP_PAGE")) e->setAiPage (std::atoi (std::getenv ("T2F_SNAP_PAGE"))); if (std::getenv ("T2F_SNAP_COLPAGE")) e->setAiColPage (std::atoi (std::getenv ("T2F_SNAP_COLPAGE"))); } }
    }
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File f (path); f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat png; png.writeImageToStream (img, os);
    std::printf ("snapshot %s %dx%d\n", path, img.getWidth(), img.getHeight());
    return 0;
}
