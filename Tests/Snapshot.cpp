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
        if (k % 3 == 0) if (auto* e = dynamic_cast<T2FMasterMixEditor*> (ed.get())) { e->refreshDisplays(); if (std::getenv ("T2F_SNAP_LICENSE")) e->openLicensePanel(); if (std::getenv ("T2F_SNAP_AI")) { e->openAiPanel(); if (std::getenv ("T2F_SNAP_PAGE")) e->setAiPage (std::atoi (std::getenv ("T2F_SNAP_PAGE"))); } }
    }
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File f (path); f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat png; png.writeImageToStream (img, os);
    std::printf ("snapshot %s %dx%d\n", path, img.getWidth(), img.getHeight());
    return 0;
}
