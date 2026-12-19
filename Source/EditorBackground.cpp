// Fond fixe de l'interface : reproduit la maquette validée (panneaux, titres, étiquettes)
#include "PluginEditor.h"

using namespace t2f::ui;

namespace
{
    using R = juce::Rectangle<float>;

    void shadowRect (juce::Graphics& g, R r, float radius, float blur, float alpha)
    {
        for (int i = 4; i >= 1; --i)
        {
            g.setColour (juce::Colours::black.withAlpha (alpha / 4.0f));
            g.fillRoundedRectangle (r.translated (0, 6).expanded (blur * i / 4.0f), radius + blur * i / 4.0f);
        }
    }

    void section (juce::Graphics& g, R r, bool centre = false)
    {
        shadowRect (g, r, 14.0f, 14.0f, 0.18f);
        g.setGradientFill (juce::ColourGradient (centre ? juce::Colour (0xff232833) : juce::Colour (0xff262c38), 0, r.getY(),
                                                 centre ? juce::Colour (0xff1a1e27) : juce::Colour (0xff1d222c), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 14.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f)); g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 14, r.getRight() - 14);
    }

    void box (juce::Graphics& g, R r)
    {
        g.setGradientFill (juce::ColourGradient (col::boxTop, 0, r.getY(), col::boxBottom, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (juce::Colours::white.withAlpha (0.09f)); g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.05f)); g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 12, r.getRight() - 12);
    }

    // zone de graphique en « verre fumé » creusé
    void glass (juce::Graphics& g, R r)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d2431), r.getCentreX(), r.getY(), juce::Colour (0xff0e1118), r.getCentreX(), r.getBottom() + r.getHeight() * 0.3f, true));
        g.fillRoundedRectangle (r, 8.0f);
        for (int i = 0; i < 6; ++i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.10f));
            g.drawRoundedRectangle (r.reduced ((float) i), 8.0f - i * 0.5f, 1.0f);
        }
        g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    }

    void text (juce::Graphics& g, const juce::String& s, R r, float size, W w, juce::Colour c, juce::Justification j = juce::Justification::centredLeft)
    {
        g.setFont (font (size, w)); g.setColour (c); g.drawText (s, r, j, false);
    }
    void h1 (juce::Graphics& g, const juce::String& s, float x, float y, float w) { text (g, s, { x, y, w, 30 }, 25, W::semibold, col::text, juce::Justification::centred); }
    void h2 (juce::Graphics& g, const juce::String& s, float x, float y, float size = 18) { text (g, s, { x, y, 400, 24 }, size, W::semibold, col::text); }
    void lb (juce::Graphics& g, const juce::String& s, float x, float y, float w = 160, float size = 14, juce::Colour c = col::label,
             juce::Justification j = juce::Justification::centred)
    {
        text (g, s, { x, y, w, 18 }, size, W::condensed, c, j);
    }
}

void T2FMasterMixEditor::Background::paint (juce::Graphics& g)
{
    const float W_ = (float) getWidth(), H_ = (float) getHeight();

    // ---- fenêtre
    {
        juce::ColourGradient bg (juce::Colour (0xff23282f), 0, 0, juce::Colour (0xff191c23), 0, H_, false);
        bg.addColour (0.45, juce::Colour (0xff1b1f26));
        g.setGradientFill (bg); g.fillAll();
        // très léger grain (texture de métal brossé)
        juce::Random rnd (3);
        for (int i = 0; i < 2600; ++i)
        {
            g.setColour (juce::Colours::white.withAlpha (0.012f + rnd.nextFloat() * 0.012f));
            const float x = rnd.nextFloat() * W_, y = rnd.nextFloat() * H_;
            g.fillRect (x, y, 1.0f + rnd.nextFloat() * 6.0f, 1.0f);
        }
    }

    // ---- barre de titre
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2f37), 0, 0, juce::Colour (0xff22262d), 0, 48, false));
    g.fillRect (0.0f, 0.0f, W_, 48.0f);
    g.setColour (juce::Colours::black.withAlpha (0.4f)); g.drawHorizontalLine (48, 0, W_);
    const juce::Colour lights[3] = { juce::Colour (0xffff5f57), juce::Colour (0xfffebc2e), juce::Colour (0xff4a4f57) };
    for (int i = 0; i < 3; ++i) { g.setColour (lights[i]); g.fillEllipse (18.0f + i * 33.0f, 13.0f, 19.0f, 19.0f); }
    text (g, tr ("NEXT-GEN VOICE MASTERING SUITE", "SUITE DE MASTERING VOCAL NOUVELLE GÉNÉRATION"), { 0, 10, W_, 28 }, 22, W::semibold, juce::Colour (0xffd6dbe4), juce::Justification::centred);

    // ---- logo et nom
    {
        auto logo = image (BinaryData::logo_png, BinaryData::logo_pngSize);
        const R lr (26, 76, 90, 90.0f * logo.getHeight() / logo.getWidth());
        juce::ColourGradient glow (col::purple.withAlpha (0.35f), lr.getCentreX(), lr.getCentreY(), col::purple.withAlpha (0.0f), lr.getRight() + 20, lr.getCentreY(), true);
        g.setGradientFill (glow); g.fillEllipse (lr.expanded (20, 26));
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (logo, lr);
    }
    g.setFont (font (34, W::bold));
    g.setColour (col::text);
    g.drawText ("T2F MASTER", R (130, 72, 260, 44), juce::Justification::centredLeft);
    const float mixX = 130 + juce::GlyphArrangement::getStringWidth (font (34, W::bold), "T2F MASTER ");
    neonText (g, "MIX", R (mixX, 72, 100, 44), juce::Justification::centredLeft, col::cyan);
    text (g, tr ("VOCAL RESTORATION & CREATIVE FX ENGINE", "RESTAURATION VOCALE & EFFETS CRÉATIFS"), { 130, 119, 360, 20 }, 14.5f, W::medium, juce::Colour (0xffaab2c2));
    {
        const R badge (500, 84, 88, 26);
        neonBox (g, badge, 6.0f, col::cyan, 0.9f);
        g.setFont (font (15, W::bold)); neonText (g, "V2.0 PRO", badge, juce::Justification::centred, col::cyan, 0.8f);
    }
    text (g, tr ("PRESET:", "PRESET :"), { 682, 74, 100, 26 }, 19, W::semibold, juce::Colour (0xffc3c9d6));

    // ---- vumètres de l'en-tête
    text (g, tr ("INPUT", "ENTRÉE"), { 1380, 74, 70, 20 }, 16, W::condensed, col::label, juce::Justification::centredRight);
    text (g, tr ("OUTPUT", "SORTIE"), { 1370, 126, 80, 20 }, 16, W::condensed, col::label, juce::Justification::centredRight);
    {
        const char* marks[] = { "-48", "-36", "-24", "-18", "-12", "-6", "-3", "0" };
        const float vals[] = { -48, -36, -24, -18, -12, -6, -3, 0 };
        for (int i = 0; i < 8; ++i)
        {
            const float x = 1460 + 300 * (vals[i] + 48) / 48.0f;
            text (g, marks[i], { x - 16, 99, 32, 16 }, 13, W::condensed, juce::Colour (0xff9aa2b2), juce::Justification::centred);
        }
        text (g, "dBFS", { 1768, 99, 50, 16 }, 13, W::condensed, juce::Colour (0xff9aa2b2));
    }
    g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRect (1832.0f, 70.0f, 1.0f, 84.0f);
    g.setColour (juce::Colours::white.withAlpha (0.08f)); g.drawHorizontalLine (172, 0, W_);

    // ---- trois grandes sections
    section (g, { 12, 192, 518, 694 });
    section (g, { 548, 192, 830, 690 }, true);
    section (g, { 1396, 192, 518, 694 });
    h1 (g, tr ("CLEAN & RESTORE", "NETTOYAGE & RESTAURATION"), 12, 206, 518);
    h1 (g, tr ("SPECTRAL VOICE VISUALIZER & PURITY", "VISUALISEUR SPECTRAL & PURETÉ"), 548, 206, 830);
    h1 (g, tr ("VOCAL FX & CHARACTER", "EFFETS VOIX & CARACTÈRE"), 1396, 206, 518);

    // ---- CLEAN & RESTORE
    box (g, { 28, 252, 487, 203 });
    h2 (g, tr ("NEURAL DE-NOISE", "DÉBRUITAGE NEURONAL"), 44, 265);
    h2 (g, tr ("SPECTRAL DE-ESS", "DE-ESSER"), 366, 267, 16);
    g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRect (350.0f, 268.0f, 1.0f, 172.0f);
    glass (g, { 198, 302, 133, 113 });
    glass (g, { 367, 302, 131, 113 });
    lb (g, tr ("NOISE-REDUCTION", "RÉDUCTION"), 198, 424, 133);
    lb (g, tr ("SIBILANCE", "SIFFLANTES"), 360, 424, 80, 14, col::label, juce::Justification::centredLeft);
    lb (g, tr ("FRQ", "FRQ"), 466, 424, 40, 14, col::label, juce::Justification::centredLeft);

    box (g, { 28, 470, 235, 202 });
    h2 (g, tr ("DE-REVERB", "DE-REVERB"), 44, 483);
    box (g, { 279, 470, 236, 170 });
    h2 (g, tr ("DE-CLICK & PLOSIVE", "DE-CLICK & PLOSIVES"), 295, 483);
    lb (g, tr ("STAGE", "NIVEAU"), 365, 518, 60);
    lb (g, tr ("PLOSIVE", "PLOSIVES"), 439, 518, 60);

    box (g, { 28, 688, 235, 184 });
    h2 (g, tr ("RESONANCE REMOVER", "ANTI-RÉSONANCES"), 44, 701);
    glass (g, { 45, 737, 202, 120 });

    // ---- CENTRE
    g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawHorizontalLine (664, 556, 1370);
    text (g, tr ("VOICE PROFILE", "PROFIL DE VOIX"), { 578, 686, 200, 22 }, 18, W::condensed, juce::Colour (0xffaab2c2));

    // ---- VOCAL FX
    box (g, { 1412, 252, 234, 203 });
    h2 (g, tr ("PITCH & TUNE", "PITCH & TUNE"), 1428, 265);
    lb (g, "0", 1469, 292, 40);
    lb (g, juce::String::fromUTF8 ("–"), 1420, 396, 30);
    lb (g, "+", 1526, 396, 30);
    text (g, tr ("FORMANT", "FORMANT"), { 1556, 364, 84, 17 }, 14, W::condensed, col::label, juce::Justification::centred);
    text (g, tr ("SHIFT", "DÉCALAGE"), { 1556, 380, 84, 17 }, 14, W::condensed, col::label, juce::Justification::centred);

    box (g, { 1662, 252, 236, 203 });
    h2 (g, tr ("TUBE & SATURATION", "TUBE & SATURATION"), 1678, 265);

    box (g, { 1412, 470, 486, 202 });
    h2 (g, tr ("VOCAL SPACE", "ESPACE VOCAL"), 1428, 483);
    text (g, tr ("Reverb & Delay", "Réverb & écho"), { 1740, 484, 146, 20 }, 16, W::condensed, col::label, juce::Justification::centredRight);

    box (g, { 1412, 688, 286, 184 });
    h2 (g, tr ("DOUBLER & CHORUS", "DOUBLEUR & CHORUS"), 1428, 701);
    lb (g, tr ("VOICE COUNT", "NOMBRE DE VOIX"), 1428, 739, 160, 14, col::label, juce::Justification::centredLeft);
    lb (g, tr ("STEREO SPREAD", "LARGEUR STÉRÉO"), 1428, 843, 160, 14, col::label, juce::Justification::centredLeft);

    box (g, { 1713, 688, 185, 184 });
    h2 (g, tr ("AIR & SHINE", "AIR & ÉCLAT"), 1729, 701);
    {
        const R q (1862, 703, 18, 18);
        neonBox (g, q, 9.0f, col::orange, 0.9f);
        g.setFont (font (12, W::bold)); neonText (g, "?", q, juce::Justification::centred, col::orange, 0.8f);
    }

    // ---- étiquettes des potards
    for (auto& k : ed.knobSpecs)
    {
        if (k.label.isEmpty()) continue;
        const float y = k.y + k.s * 0.5f + k.ly;
        text (g, L (k.label), { k.x - 80, y, 160, 22 }, k.fs, k.fs > 15 ? W::medium : W::condensed,
              k.fs > 15 ? col::text : col::label, juce::Justification::centred);
    }

    // ---- MASTER DYNAMICS & POLISH
    g.setColour (juce::Colours::white.withAlpha (0.08f)); g.drawHorizontalLine (892, 0, W_);
    h1 (g, tr ("MASTER DYNAMICS & POLISH", "DYNAMIQUE & FINITION"), 0, 908, W_);

    box (g, { 28, 955, 622, 192 });
    h2 (g, tr ("OPTICAL COMPRESSOR", "COMPRESSEUR OPTIQUE"), 44, 968);
    lb (g, tr ("GAIN", "GAIN"), 560, 969, 60);
    {
        const char* marks[] = { "-60", "-48", "-36", "-24", "-18", "-12", "-6", "0", "+6", "dB" };
        for (int i = 0; i < 10; ++i)
            text (g, marks[i], { 38.0f + i * 50.6f - 4, 1027, 40, 16 }, 13.5f, W::condensed, juce::Colour (0xffaab2c2), juce::Justification::centred);
    }
    lb (g, tr ("GAIN REDUCTION", "RÉDUCTION DE GAIN"), 48, 1062, 160, 14, col::label, juce::Justification::centredLeft);
    lb (g, tr ("AMOUNT", "DOSAGE"), 48, 1112, 100, 14, col::label, juce::Justification::centredLeft);
    {
        const char* marks[] = { "0", "-12", "-24", "-36", "-48" };
        for (int i = 0; i < 5; ++i)
            text (g, marks[i], { 528, 990.0f + i * 31.0f, 40, 16 }, 13, W::condensed, juce::Colour (0xffaab2c2), juce::Justification::centredRight);
    }

    box (g, { 665, 955, 595, 192 });
    h2 (g, tr ("DYNAMIC EQ / AIR BAND", "EQ DYNAMIQUE / AIR"), 681, 968);
    glass (g, { 682, 1003, 560, 128 });

    box (g, { 1275, 955, 623, 192 });
    h2 (g, tr ("FINAL LIMITER", "LIMITEUR FINAL"), 1291, 968);
    lb (g, tr ("CEILING", "PLAFOND"), 1292, 1000, 120, 14, col::label, juce::Justification::centredLeft);
    lb (g, tr ("LOUDNESS", "VOLUME"), 1292, 1044, 120, 14, col::label, juce::Justification::centredLeft);
    lb (g, tr ("LOUDNESS / LUFS", "VOLUME / LUFS"), 1627, 969, 200, 14, col::label, juce::Justification::centredLeft);
    {
        const char* marks[] = { "-36", "-30", "-24", "-18", "-14", "-9", "-6", "0", "+6" };
        const float vals[] = { -36, -30, -24, -18, -14, -9, -6, 0, 6 };
        for (int i = 0; i < 9; ++i)
        {
            const float x = 1629 + 248 * (vals[i] + 36) / 42.0f;
            text (g, marks[i], { x - 14, 1022, 28, 16 }, 12.5f, W::condensed, juce::Colour (0xffaab2c2), juce::Justification::centred);
        }
    }
    g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawHorizontalLine (1092, 1291, 1882);
    g.setColour (juce::Colours::white.withAlpha (0.14f)); g.fillRect (1520.0f, 1108.0f, 1.0f, 22.0f);

    // contour de la fenêtre
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRect (getLocalBounds().toFloat(), 1.0f);
}
