#pragma once
#include "Lang.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace t2f::ui
{
    namespace col
    {
        const juce::Colour text      { 0xffeef1f7 };
        const juce::Colour label     { 0xffb9c0cf };
        const juce::Colour dim       { 0xff8a93a5 };
        const juce::Colour cyan      { 0xff4fd8ff };
        const juce::Colour blue      { 0xff2fc4ff };
        const juce::Colour purple    { 0xff9b5cff };
        const juce::Colour violet    { 0xffa45cff };
        const juce::Colour pink      { 0xffff4fc8 };
        const juce::Colour orange    { 0xffffb357 };
        const juce::Colour gold      { 0xffffb357 };
        const juce::Colour boxTop    { 0xff232935 };
        const juce::Colour boxBottom { 0xff1a1e27 };
        const juce::Colour graphBg   { 0xff10141c };
        const juce::Colour track     { 0xff2d333f };
    }

    // ---- polices Barlow embarquées
    struct Fonts
    {
        juce::Typeface::Ptr regular, medium, semibold, bold, condensed;
        Fonts()
        {
            regular   = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowRegular_ttf, BinaryData::BarlowRegular_ttfSize);
            medium    = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowMedium_ttf, BinaryData::BarlowMedium_ttfSize);
            semibold  = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowSemiBold_ttf, BinaryData::BarlowSemiBold_ttfSize);
            bold      = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowBold_ttf, BinaryData::BarlowBold_ttfSize);
            condensed = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowSemiCondensedMedium_ttf, BinaryData::BarlowSemiCondensedMedium_ttfSize);
        }
        ~Fonts() { if (instance == this) instance = nullptr; }
        // une seule instance, partagée par les fenêtres ouvertes et libérée à leur fermeture
        // (pas de police statique : évite un plantage au déchargement du plugin)
        static Fonts& get()
        {
            if (instance == nullptr) { jassertfalse; static Fonts fallback; return fallback; }
            return *instance;
        }
        inline static Fonts* instance = nullptr;
    };

    struct FontsHolder
    {
        FontsHolder() { Fonts::instance = &fonts.get(); }
        juce::SharedResourcePointer<Fonts> fonts;
    };

    enum class W { regular, medium, semibold, bold, condensed };

    inline juce::Font font (float height, W w = W::medium)
    {
        auto& f = Fonts::get();
        juce::Typeface::Ptr t = w == W::regular ? f.regular : w == W::semibold ? f.semibold : w == W::bold ? f.bold
                              : w == W::condensed ? f.condensed : f.medium;
        // Barlow : la hauteur JUCE inclut les jambages ; on corrige pour retrouver la taille CSS
        return juce::Font (juce::FontOptions (t).withHeight (height * 1.2f));
    }

    // ---- images
    inline juce::Image image (const char* data, int size) { return juce::ImageCache::getFromMemory (data, size); }

    // ---- effet néon : cœur coloré + plusieurs halos de plus en plus larges et doux
    inline void neonStroke (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width, float intensity = 1.0f,
                            juce::PathStrokeType::EndCapStyle cap = juce::PathStrokeType::rounded)
    {
        const float halo[4][2] = { { 18.0f, 0.045f }, { 11.0f, 0.08f }, { 6.0f, 0.16f }, { 2.5f, 0.38f } };
        for (auto& h : halo)
        {
            g.setColour (c.withAlpha (h[1] * intensity));
            g.strokePath (p, juce::PathStrokeType (width + h[0], juce::PathStrokeType::curved, cap));
        }
        g.setColour (c.interpolatedWith (juce::Colours::white, 0.28f).withAlpha (std::min (1.0f, intensity)));
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, cap));
    }

    inline void neonStroke (juce::Graphics& g, const juce::Path& p, const juce::ColourGradient& grad, float width, float intensity = 1.0f)
    {
        const float halo[4][2] = { { 18.0f, 0.045f }, { 11.0f, 0.08f }, { 6.0f, 0.16f }, { 2.5f, 0.38f } };
        for (auto& h : halo)
        {
            auto gg = grad;
            for (int i = 0; i < gg.getNumColours(); ++i) gg.setColour (i, gg.getColour (i).withAlpha (h[1] * intensity));
            g.setGradientFill (gg);
            g.strokePath (p, juce::PathStrokeType (width + h[0], juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        auto core = grad;
        for (int i = 0; i < core.getNumColours(); ++i) core.setColour (i, core.getColour (i).interpolatedWith (juce::Colours::white, 0.28f));
        g.setGradientFill (core);
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // point néon (sans halo carré : tout est dessiné en cercles)
    inline void neonDot (juce::Graphics& g, juce::Point<float> c, float r, juce::Colour col, float intensity = 1.0f)
    {
        juce::ColourGradient halo (col.withAlpha (0.45f * intensity), c.x, c.y, col.withAlpha (0.0f), c.x + r * 4.0f, c.y, true);
        g.setGradientFill (halo);
        g.fillEllipse (c.x - r * 4.0f, c.y - r * 4.0f, r * 8.0f, r * 8.0f);
        g.setColour (col.interpolatedWith (juce::Colours::white, 0.25f));
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    }

    // boîte lumineuse (bordure néon d'un bouton ou d'une case)
    inline void neonBox (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour c, float intensity = 1.0f)
    {
        for (auto h : { 7.0f, 4.0f, 2.0f })
        {
            g.setColour (c.withAlpha (0.10f * intensity));
            g.drawRoundedRectangle (r, radius, h * 2.0f);
        }
        g.setColour (c.withAlpha (0.9f * intensity));
        g.drawRoundedRectangle (r, radius, 1.2f);
    }

    // texte néon (halo derrière les lettres)
    inline void neonText (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, juce::Justification j, juce::Colour c, float intensity = 1.0f)
    {
        // halo doux : quelques copies très transparentes autour des lettres
        g.setColour (c.withAlpha (0.10f * intensity));
        for (auto d : { juce::Point<float> (-1.5f, 0), { 1.5f, 0 }, { 0, -1.5f }, { 0, 1.5f } })
            g.drawText (s, r.translated (d.x, d.y), j, false);
        g.setColour (c.interpolatedWith (juce::Colours::white, 0.15f));
        g.drawText (s, r, j, false);
    }

    inline juce::ColourGradient blueToPink (float x0, float y0, float x1, float y1)
    {
        juce::ColourGradient gr (col::blue, x0, y0, col::pink, x1, y1, false);
        gr.addColour (0.55, col::purple);
        return gr;
    }
}
