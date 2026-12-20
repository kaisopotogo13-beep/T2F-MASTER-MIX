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
            tp->fxTrack.setBlocks ({ { 7, 0, 16 }, { 0, 4, 4.5 }, { 2, 7, 8 }, { 3, 14, 15 }, { 1, 19.5, 20 }, { 5, 22, 24 }, { 8, 26, 28 }, { 4, 30, 32 }, { 6, 33, 36 }, { 2, 35.5, 36.5 } });
            juce::Random rnd (7);
            for (int i = 0; i < 44 * t2f::FxTrack::envPerQn; ++i)
            {
                const double qq = (double) i / t2f::FxTrack::envPerQn;
                const double inBar = std::fmod (qq, 4.0);
                const bool voc = inBar < 3.3 && ! (qq > 22.0 && qq < 24.5);
                const double syl = 0.5 + 0.5 * std::sin (qq * 9.4) * std::sin (qq * 2.3 + 1.0);
                const float v = voc ? (float) (0.05 + 0.5 * syl * syl + 0.08 * rnd.nextFloat()) : 0.004f * rnd.nextFloat();
                tp->fxTrack.recordLevel (qq + 0.5 / t2f::FxTrack::envPerQn, v);
            }
            tp->fxTrack.playPpq = 21.0;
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
    // T2F_SNAP_STANDALONE : la barre du logiciel autonome (avec des fichiers d'exemple si T2F_SNAP_FILES="voix|prod")
    if (std::getenv ("T2F_SNAP_STANDALONE"))
        if (auto* tp = dynamic_cast<T2FMasterMixProcessor*> (p.get()))
        {
            tp->engine.setEnabled (true);
            tp->prepareToPlay (48000.0, 512);
            if (auto* fl = std::getenv ("T2F_SNAP_FILES"))
            {
                auto parts = juce::StringArray::fromTokens (juce::String::fromUTF8 (fl), "|", "");
                tp->engine.loadNow (parts, t2f::StandaloneEngine::Slot::autoDetect);
                tp->engine.pos = (juce::int64) (48000.0 * 37.0);
                tp->engine.bpmA = 90.0;
            }
        }
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    const int extraH = std::getenv ("T2F_SNAP_STANDALONE") ? t2f::ui::StandaloneBar::barH : 0;
    ed->setSize ((int) (1928 * scale), (int) ((1172 + extraH) * scale));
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
