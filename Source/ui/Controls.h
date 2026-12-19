#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"
#include "../Params.h"

namespace t2f::ui
{
    using APVTS = juce::AudioProcessorValueTreeState;

    //==========================================================================
    // Apparence : menus, bulles de valeur, infobulles
    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel()
        {
            setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1b2029));
            setColour (juce::PopupMenu::textColourId, col::text);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, col::purple.withAlpha (0.35f));
            setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
            setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff1b2029));
            setColour (juce::TooltipWindow::textColourId, col::text);
            setColour (juce::TooltipWindow::outlineColourId, col::cyan.withAlpha (0.5f));
            setColour (juce::BubbleComponent::backgroundColourId, juce::Colour (0xee141821));
            setColour (juce::BubbleComponent::outlineColourId, col::cyan.withAlpha (0.6f));
        }
        juce::Font getPopupMenuFont() override { return font (17.0f, W::medium); }
        juce::Font getSliderPopupFont (juce::Slider&) override { return font (15.0f, W::semibold); }
        int getSliderPopupPlacement (juce::Slider&) override { return juce::BubbleComponent::below; }
        void drawBubble (juce::Graphics& g, juce::BubbleComponent&, const juce::Point<float>&, const juce::Rectangle<float>& body) override
        {
            g.setColour (juce::Colour (0xee141821));
            g.fillRoundedRectangle (body, 6.0f);
            neonBox (g, body, 6.0f, col::cyan, 0.8f);
        }
        void drawTooltip (juce::Graphics& g, const juce::String& textIn, int w, int h) override
        {
            const auto text = pickLang (textIn);
            auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
            g.setColour (juce::Colour (0xf2161a22)); g.fillRoundedRectangle (r, 6.0f);
            g.setColour (col::cyan.withAlpha (0.5f)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
            g.setColour (col::text); g.setFont (font (15.0f, W::medium));
            g.drawFittedText (text, r.reduced (10, 6).toNearestInt(), juce::Justification::centredLeft, 6);
        }
        juce::Rectangle<int> getTooltipBounds (const juce::String& textIn, juce::Point<int> pos, juce::Rectangle<int> parent) override
        {
            const auto text = pickLang (textIn);
            const float tw = juce::GlyphArrangement::getStringWidth (font (15.0f), text);
            const int w = juce::jmin (380, 30 + (int) tw);
            const int lines = 1 + (int) (tw / 360.0f);
            const int h = 14 + lines * 20;
            return juce::Rectangle<int> (pos.x + 12, pos.y + 18, w, h).constrainedWithin (parent);
        }
    };

    //==========================================================================
    // Potard en métal (image réelle) avec anneau néon
    class ImageKnob : public juce::Slider
    {
    public:
        enum class Ring { neon, gold };

        ImageKnob (APVTS& s, const juce::String& id, juce::Image img, Ring ring = Ring::neon, bool bipolar_ = false)
            : knob (std::move (img)), ringType (ring), bipolar (bipolar_)
        {
            setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            setMouseDragSensitivity (260);
            setPopupDisplayEnabled (true, true, nullptr, 1200);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            attachment = std::make_unique<APVTS::SliderAttachment> (s, id, *this);
            if (auto* p = s.getParameter (id))
            {
                setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
                setTooltip (p->getName (64));
            }
        }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat();
            const float box = std::min (b.getWidth(), b.getHeight());
            const auto c = b.getCentre();
            const float knobD = box - 34.0f;
            const float rTicks = knobD * 0.5f + 12.0f, rArc = knobD * 0.5f + 6.0f;
            const auto rp = getRotaryParameters();
            const float pos = (float) valueToProportionOfLength (getValue());
            const float a0 = rp.startAngleRadians, a1 = rp.endAngleRadians;
            const float av = a0 + pos * (a1 - a0);

            // graduations
            g.setColour (juce::Colour (0xff9aa2b2).withAlpha (0.5f));
            for (int i = 0; i < 15; ++i)
            {
                const float a = a0 + (a1 - a0) * (float) i / 14.0f;
                auto p1 = c.getPointOnCircumference (rTicks - 2.5f, a), p2 = c.getPointOnCircumference (rTicks + 2.5f, a);
                g.drawLine ({ p1, p2 }, 1.2f);
            }

            // anneau néon
            const float from = bipolar ? (a0 + a1) * 0.5f : a0;
            if (std::abs (av - from) > 0.01f)
            {
                juce::Path arc;
                arc.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, std::min (from, av), std::max (from, av), true);
                const float w = knobD > 90.0f ? 5.0f : 3.5f;
                const float glow = isMouseOverOrDragging() ? 1.15f : 1.0f;
                if (ringType == Ring::gold)
                {
                    juce::ColourGradient gr (col::gold, c.x - rArc, c.y + rArc, juce::Colour (0xffc65cff), c.x + rArc, c.y - rArc, false);
                    gr.addColour (0.7, juce::Colour (0xffff9f40));
                    neonStroke (g, arc, gr, w, glow);
                }
                else if (hasAccent)
                {
                    juce::ColourGradient gr (accent.darker (0.3f), c.x - rArc, c.y + rArc, accent.brighter (0.4f), c.x + rArc, c.y - rArc, false);
                    neonStroke (g, arc, gr, w, glow);
                }
                else neonStroke (g, arc, blueToPink (c.x - rArc, c.y + rArc, c.x + rArc, c.y - rArc), w, glow);
            }

            // potard (image réelle), tourné selon la valeur
            const float ang = -0.75f * juce::MathConstants<float>::pi + pos * 1.5f * juce::MathConstants<float>::pi;
            const auto& img = scaledImage ((int) std::ceil (knobD * scaleHint (g)));
            if (img.isValid())
            {
                // ombre portée
                juce::ColourGradient sh (juce::Colours::black.withAlpha (0.55f), c.x, c.y + 6, juce::Colours::transparentBlack, c.x + knobD * 0.62f, c.y + 6, true);
                g.setGradientFill (sh);
                g.fillEllipse (c.x - knobD * 0.62f, c.y + 6 - knobD * 0.62f, knobD * 1.24f, knobD * 1.24f);
                const float s = knobD / (float) img.getWidth();
                g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                g.drawImageTransformed (img, juce::AffineTransform::translation (-img.getWidth() * 0.5f, -img.getHeight() * 0.5f)
                                                .scaled (s).rotated (ang).translated (c.x, c.y));
            }
        }

        std::function<void()> onGestureStart;
        void startedDragging() override { if (onGestureStart) onGestureStart(); }
        void setAccent (juce::Colour c) { accent = c; hasAccent = true; repaint(); }

    private:
        juce::Colour accent;
        bool hasAccent = false;
        static float scaleHint (juce::Graphics& g)
        {
            return std::max (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        }
        const juce::Image& scaledImage (int px)
        {
            px = juce::jlimit (16, 512, px);
            if (cached.isNull() || cachedSize != px)
            {
                cachedSize = px;
                cached = knob.rescaled (px, px, juce::Graphics::highResamplingQuality);
            }
            return cached;
        }

        juce::Image knob, cached;
        int cachedSize = 0;
        Ring ringType;
        bool bipolar;
        std::unique_ptr<APVTS::SliderAttachment> attachment;
    };

    //==========================================================================
    // Curseur horizontal : piste néon + poignée en métal (image réelle)
    class NeonSlider : public juce::Slider
    {
    public:
        NeonSlider (APVTS& s, const juce::String& id, juce::Image thumbImg) : thumb (std::move (thumbImg))
        {
            setSliderStyle (juce::Slider::LinearHorizontal);
            setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            setPopupDisplayEnabled (true, true, nullptr, 1200);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            attachment = std::make_unique<APVTS::SliderAttachment> (s, id, *this);
            if (auto* p = s.getParameter (id))
            {
                setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
                setTooltip (p->getName (64));
            }
        }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            const float tw = 32.0f, th = tw * (float) thumb.getHeight() / (float) std::max (1, thumb.getWidth());
            auto track = juce::Rectangle<float> (b.getX() + tw * 0.3f, b.getCentreY() - 3.5f, b.getWidth() - tw * 0.6f, 7.0f);
            g.setColour (col::track);
            g.fillRoundedRectangle (track, 3.5f);
            const float pos = (float) valueToProportionOfLength (getValue());
            auto fill = track.withWidth (std::max (4.0f, track.getWidth() * pos));
            juce::Path p; p.addRoundedRectangle (fill, 3.5f);
            const auto gr = juce::ColourGradient (col::blue, fill.getX(), 0, col::purple, track.getRight(), 0, false);
            // halo
            for (auto h : { 10.0f, 6.0f, 3.0f })
            {
                auto gg = gr; for (int i = 0; i < gg.getNumColours(); ++i) gg.setColour (i, gg.getColour (i).withAlpha (0.12f));
                g.setGradientFill (gg);
                g.fillRoundedRectangle (fill.expanded (h * 0.5f), 3.5f + h * 0.5f);
            }
            g.setGradientFill (gr); g.fillPath (p);
            const float x = track.getX() + track.getWidth() * pos;
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (thumb, juce::Rectangle<float> (x - tw * 0.5f, b.getCentreY() - th * 0.5f, tw, th));
        }

        std::function<void()> onGestureStart;
        void startedDragging() override { if (onGestureStart) onGestureStart(); }

    private:
        juce::Image thumb;
        std::unique_ptr<APVTS::SliderAttachment> attachment;
    };

    //==========================================================================
    // Interrupteur (images réelles ON / OFF) + étiquette ON/OFF
    class ImageToggle : public juce::ToggleButton
    {
    public:
        ImageToggle (APVTS& s, const juce::String& id, juce::Image on, juce::Image off) : imgOn (std::move (on)), imgOff (std::move (off))
        {
            attachment = std::make_unique<APVTS::ButtonAttachment> (s, id, *this);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            if (auto* p = s.getParameter (id)) setTooltip (p->getName (64));
        }
        void paintButton (juce::Graphics& g, bool, bool) override
        {
            auto b = getLocalBounds().toFloat();
            auto top = b.removeFromTop (b.getHeight() * 0.5f);
            const auto& img = getToggleState() ? imgOn : imgOff;
            const float w = top.getWidth(), h = w * (float) img.getHeight() / (float) img.getWidth();
            auto ir = juce::Rectangle<float> (top.getX(), top.getCentreY() - h * 0.5f, w, h);
            if (getToggleState())
            {
                juce::ColourGradient glow (col::cyan.withAlpha (0.35f), ir.getCentreX(), ir.getCentreY(), col::cyan.withAlpha (0.0f), ir.getRight() + 10, ir.getCentreY(), true);
                g.setGradientFill (glow); g.fillEllipse (ir.expanded (10, 14));
            }
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (img, ir);
            auto pill = juce::Rectangle<float> (b.getX() + 4, b.getY() + 8, 48, 22);
            g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (pill, 6.0f);
            if (getToggleState()) neonBox (g, pill, 6.0f, col::cyan, 0.8f);
            else { g.setColour (juce::Colours::white.withAlpha (0.18f)); g.drawRoundedRectangle (pill, 6.0f, 1.0f); }
            g.setColour (getToggleState() ? col::cyan : col::label);
            g.setFont (font (14.0f, W::medium));
            g.drawText (getToggleState() ? "ON" : "OFF", pill, juce::Justification::centred);
        }
    private:
        juce::Image imgOn, imgOff;
        std::unique_ptr<APVTS::ButtonAttachment> attachment;
    };

    //==========================================================================
    // Case à cocher / bouton radio / bouton « pilule » liés à un paramètre booléen
    class NeonCheck : public juce::ToggleButton
    {
    public:
        enum class Style { check, radio, monitor, toggle };
        juce::Colour accent = col::cyan;
        float textSize = 17.0f;
        bool titleStyle = false;
        NeonCheck (APVTS& s, const juce::String& id, const juce::String& caption, Style st = Style::check) : style (st)
        {
            setButtonText (caption);
            attachment = std::make_unique<APVTS::ButtonAttachment> (s, id, *this);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            auto b = getLocalBounds().toFloat();
            const bool on = getToggleState();
            const float sz = titleStyle ? 22.0f : 17.0f;
            auto box = juce::Rectangle<float> (b.getX() + 1, b.getCentreY() - sz * 0.5f, sz, sz);
            float textX = box.getRight() + 14.0f;
            if (style == Style::toggle)
            {
                // interrupteur à glissière néon
                const auto tr = juce::Rectangle<float> (b.getX() + 1, b.getCentreY() - 13.0f, 52.0f, 26.0f);
                if (on)
                {
                    juce::ColourGradient gr (col::pink, tr.getX(), 0, col::cyan, tr.getRight(), 0, false);
                    g.setGradientFill (gr); g.fillRoundedRectangle (tr, 13.0f);
                    neonBox (g, tr, 13.0f, col::pink, 0.7f);
                }
                else { g.setColour (juce::Colour (0xff2d333f)); g.fillRoundedRectangle (tr, 13.0f); g.setColour (juce::Colour (0xff5c6475)); g.drawRoundedRectangle (tr, 13.0f, 1.2f); }
                const float kx = on ? tr.getRight() - 24.0f : tr.getX() + 3.0f;
                g.setColour (juce::Colours::white.withAlpha (on ? 0.95f : 0.6f));
                g.fillEllipse (kx, tr.getY() + 3.0f, 20.0f, 20.0f);
                textX = tr.getRight() + 14.0f;
                g.setColour (juce::Colour (0xffeef1f7));
                g.setFont (font (textSize, W::semibold));
                g.drawText (L (getButtonText()), juce::Rectangle<float> (textX, b.getY(), b.getRight() - textX, b.getHeight()), juce::Justification::centredLeft);
                return;
            }
            if (style == Style::monitor)
            {
                juce::Path p;
                const auto c = box.getCentre();
                p.addEllipse (c.x - 2.5f, c.y - 2.5f, 5, 5);
                for (float r : { 6.5f, 10.5f })
                {
                    p.addCentredArc (c.x, c.y, r, r, 0, -2.3f, -0.85f, true);
                    p.addCentredArc (c.x, c.y, r, r, 0, 0.85f, 2.3f, true);
                }
                if (on) neonStroke (g, p, col::cyan, 1.4f, 0.9f);
                else { g.setColour (col::label); g.strokePath (p, juce::PathStrokeType (1.4f)); }
                textX = box.getRight() + 10.0f;
            }
            else
            {
                const float rad = style == Style::radio ? sz * 0.5f : 4.0f;
                if (on)
                {
                    neonBox (g, box, rad, accent, 1.0f);
                    if (titleStyle) { g.setColour (accent); g.fillRoundedRectangle (box.reduced (5.0f), 2.5f); }
                    else neonDot (g, box.getCentre(), style == Style::radio ? 4.0f : 4.5f, accent, 0.9f);
                }
                else
                {
                    g.setColour (juce::Colour (0xff6b7384).brighter (over ? 0.3f : 0.0f));
                    g.drawRoundedRectangle (box, rad, 1.5f);
                }
            }
            const auto tr = juce::Rectangle<float> (textX, b.getY(), b.getRight() - textX, b.getHeight());
            if (titleStyle)
            {
                g.setFont (font (textSize, W::bold));
                neonText (g, L (getButtonText()), tr, juce::Justification::centredLeft, accent, on ? 0.8f : 0.35f);
                return;
            }
            g.setColour (on && style == Style::monitor ? col::cyan : juce::Colour (0xffdfe3ec));
            g.setFont (font (textSize, W::medium));
            g.drawText (L (getButtonText()), tr, juce::Justification::centredLeft);
        }
    private:
        Style style;
        std::unique_ptr<APVTS::ButtonAttachment> attachment;
    };

    //==========================================================================
    // Groupe de choix (paramètre à choix) : boutons radio ou pilules
    class ChoiceGroup : public juce::Component
    {
    public:
        enum class Style { radios, pills };
        ChoiceGroup (APVTS& s, const juce::String& id, Style st, int columns = 1) : style (st), cols (columns)
        {
            param = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id));
            jassert (param != nullptr);
            attach = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); }, s.undoManager);
            attach->sendInitialUpdate();
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }
        juce::StringArray labels;   // si vide : noms du paramètre
        float gap = 10.0f, rowGap = 22.0f;

        juce::Rectangle<float> itemBounds (int i) const
        {
            const int n = count();
            const int rows = (n + cols - 1) / cols;
            const float w = ((float) getWidth() - gap * (cols - 1)) / cols;
            const float h = style == Style::pills ? ((float) getHeight() - gap * (rows - 1)) / rows : ((float) getHeight() - rowGap * (rows - 1)) / rows;
            const int r = i / cols, c = i % cols;
            return { c * (w + gap), r * (h + (style == Style::pills ? gap : rowGap)), w, h };
        }
        int count() const { return labels.isEmpty() ? param->choices.size() : labels.size(); }

        void paint (juce::Graphics& g) override
        {
            const int cur = param->getIndex();
            for (int i = 0; i < count(); ++i)
            {
                auto r = itemBounds (i);
                const bool on = i == cur, over = i == hover;
                const auto txt = L (labels.isEmpty() ? param->choices[i] : labels[i]);
                if (style == Style::pills)
                {
                    g.setColour (on ? col::cyan.withAlpha (0.18f) : juce::Colour (0xff1d222b));
                    g.fillRoundedRectangle (r.reduced (0.5f), 6.0f);
                    if (on) neonBox (g, r.reduced (0.5f), 6.0f, col::cyan, 1.0f);
                    else { g.setColour (juce::Colours::white.withAlpha (over ? 0.3f : 0.16f)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f); }
                    g.setColour (on ? juce::Colours::white : juce::Colour (0xffc8cedb));
                    g.setFont (font (16.0f, W::medium));
                    g.drawText (txt, r, juce::Justification::centred);
                }
                else
                {
                    auto dot = juce::Rectangle<float> (r.getX() + 1, r.getCentreY() - 8, 16, 16);
                    if (on) { neonBox (g, dot, 8.0f, col::cyan, 1.0f); neonDot (g, dot.getCentre(), 3.8f, col::cyan); }
                    else { g.setColour (juce::Colour (0xff6b7384).brighter (over ? 0.3f : 0.0f)); g.drawEllipse (dot, 2.0f); }
                    g.setColour (juce::Colour (0xffdfe3ec));
                    g.setFont (font (18.0f, W::medium));
                    g.drawText (txt, r.withTrimmedLeft (28), juce::Justification::centredLeft);
                }
            }
        }
        void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.position); if (h != hover) { hover = h; repaint(); } }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            const int h = hit (e.position);
            if (h >= 0) attach->setValueAsCompleteGesture ((float) h);
        }
    private:
        int hit (juce::Point<float> p) const { for (int i = 0; i < count(); ++i) if (itemBounds (i).contains (p)) return i; return -1; }
        juce::AudioParameterChoice* param = nullptr;
        std::unique_ptr<juce::ParameterAttachment> attach;
        Style style; int cols; int hover = -1;
    };

    //==========================================================================
    // Bouton texte de l'en-tête (avec option néon et état « allumé »)
    // Sélecteur déroulant néon relié à un paramètre à choix
    class ChoicePicker : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        ChoicePicker (APVTS& s, const juce::String& id, juce::Colour c = col::cyan) : accent (c)
        {
            param = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id));
            jassert (param != nullptr);
            attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); }, s.undoManager);
            attachment->sendInitialUpdate();
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setTooltip ({});
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (juce::Colour (0xff12151c).interpolatedWith (accent, 0.10f)); g.fillRoundedRectangle (r, 8.0f);
            g.setColour (accent.withAlpha (over ? 0.9f : 0.5f)); g.drawRoundedRectangle (r, 8.0f, 1.4f);
            g.setFont (font (r.getHeight() * 0.56f, W::semibold));
            g.setColour (col::text);
            g.drawFittedText (trChoice (param->getCurrentChoiceName()), r.reduced (12, 0).withTrimmedRight (18).toNearestInt(), juce::Justification::centredLeft, 1);
            juce::Path a; const float cx = r.getRight() - 16, cy = r.getCentreY();
            a.addTriangle (cx - 6, cy - 3, cx + 6, cy - 3, cx, cy + 4);
            g.setColour (accent); g.fillPath (a);
        }
        void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
        void mouseDown (const juce::MouseEvent&) override
        {
            juce::PopupMenu m;
            const auto& ch = param->choices;
            for (int i = 0; i < ch.size(); ++i) m.addItem (i + 1, trChoice (ch[i]), true, i == param->getIndex());
            juce::Component::SafePointer<ChoicePicker> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                             [safe] (int r) { if (safe != nullptr && r > 0) safe->attachment->setValueAsCompleteGesture ((float) (r - 1)); });
        }
    private:
        juce::AudioParameterChoice* param = nullptr;
        std::unique_ptr<juce::ParameterAttachment> attachment;
        juce::Colour accent;
        bool over = false;
    };

    //==========================================================================
    // Bouton marche / bypass d'un grand module : allumé = module actif, éteint = module contourné
    class PowerButton : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        PowerButton (APVTS& s, const juce::String& bypassId, juce::Colour c = col::cyan) : accent (c)
        {
            param = s.getParameter (bypassId);
            attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); }, s.undoManager);
            attachment->sendInitialUpdate();
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }
        void paint (juce::Graphics& g) override
        {
            const bool active = param->getValue() < 0.5f;
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            const float d = std::min (r.getWidth(), r.getHeight());
            r = r.withSizeKeepingCentre (d, d);
            g.setColour (juce::Colour (0xff12151c)); g.fillEllipse (r);
            const auto c = active ? accent : juce::Colour (0xff5c6475);
            juce::Path icon;
            const auto ctr = r.getCentre(); const float rad = d * 0.28f;
            icon.addCentredArc (ctr.x, ctr.y, rad, rad, 0.0f, 0.65f, 2.0f * juce::MathConstants<float>::pi - 0.65f, true);
            icon.startNewSubPath (ctr.x, ctr.y - rad * 1.25f); icon.lineTo (ctr.x, ctr.y - rad * 0.2f);
            if (active) neonStroke (g, icon, c, 1.8f, 0.9f);
            else { g.setColour (c); g.strokePath (icon, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
            g.setColour (c.withAlpha (active ? 0.8f : 0.4f)); g.drawEllipse (r, 1.2f);
        }
        void mouseDown (const juce::MouseEvent&) override { attachment->setValueAsCompleteGesture (param->getValue() < 0.5f ? 1.0f : 0.0f); }
    private:
        juce::RangedAudioParameter* param = nullptr;
        std::unique_ptr<juce::ParameterAttachment> attachment;
        juce::Colour accent;
    };

    //==========================================================================
    // LED marche / arrêt d'un effet (paramètre booléen : allumé = actif)
    class ParamLed : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        ParamLed (APVTS& s, const juce::String& id, juce::Colour c) : accent (c)
        {
            param = s.getParameter (id);
            attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); }, s.undoManager);
            attachment->sendInitialUpdate();
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }
        bool isOn() const { return param->getValue() > 0.5f; }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (3.0f);
            const float d = std::min (r.getWidth(), r.getHeight());
            r = r.withSizeKeepingCentre (d, d);
            if (isOn())
            {
                juce::ColourGradient glow (accent.withAlpha (0.55f), r.getCentreX(), r.getCentreY(), accent.withAlpha (0.0f), r.getCentreX() + d, r.getCentreY(), true);
                g.setGradientFill (glow); g.fillEllipse (r.expanded (d * 0.6f));
                g.setColour (accent); g.fillEllipse (r);
                g.setColour (juce::Colours::white.withAlpha (0.7f)); g.fillEllipse (r.reduced (d * 0.32f).translated (-d * 0.08f, -d * 0.08f));
            }
            else { g.setColour (juce::Colour (0xff2a303c)); g.fillEllipse (r); g.setColour (accent.withAlpha (0.35f)); g.drawEllipse (r, 1.2f); }
        }
        void mouseDown (const juce::MouseEvent&) override { attachment->setValueAsCompleteGesture (isOn() ? 0.0f : 1.0f); }
    private:
        juce::RangedAudioParameter* param = nullptr;
        std::unique_ptr<juce::ParameterAttachment> attachment;
        juce::Colour accent;
    };

    //==========================================================================
    // Grille de 8 pas du STUTTER (bits du paramètre « motif »)
    class StepGrid : public juce::Component
    {
    public:
        StepGrid (APVTS& s, const juce::String& id, juce::Colour c) : accent (c)
        {
            param = s.getParameter (id);
            attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v) { value = juce::roundToInt (v); repaint(); }, s.undoManager);
            attachment->sendInitialUpdate();
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }
        void paint (juce::Graphics& g) override
        {
            const float w = (float) getWidth() / 8.0f;
            for (int k = 0; k < 8; ++k)
            {
                auto r = juce::Rectangle<float> (k * w, 0, w, (float) getHeight()).reduced (4.0f);
                const bool on = (value >> k) & 1;
                g.setColour (on ? accent.withAlpha (0.85f) : juce::Colour (0xff222833)); g.fillRoundedRectangle (r, 6.0f);
                g.setColour (on ? accent : accent.withAlpha (0.35f)); g.drawRoundedRectangle (r, 6.0f, 1.4f);
                g.setFont (font (14.0f, W::bold)); g.setColour (on ? juce::Colour (0xff15181f) : col::dim);
                g.drawText (juce::String (k + 1), r, juce::Justification::centred);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            const int k = juce::jlimit (0, 7, (int) (e.position.x / ((float) getWidth() / 8.0f)));
            value ^= (1 << k);
            attachment->setValueAsCompleteGesture ((float) value);
        }
    private:
        juce::RangedAudioParameter* param = nullptr;
        std::unique_ptr<juce::ParameterAttachment> attachment;
        juce::Colour accent;
        int value = 255;
    };

    //==========================================================================
    // Pastille réglable « MIX 100 % » : glisser vers le haut / la droite pour monter, double-clic = valeur d'usine.
    // Prend peu de place : pour les MIX de modules et UNMASK. glow() (optionnel) allume la pastille (activité).
    class ValuePill : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        ValuePill (APVTS& s, const juce::String& id, const juce::String& label, juce::Colour c) : accent (c), text (label)
        {
            param = s.getParameter (id);
            attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); }, s.undoManager);
            attachment->sendInitialUpdate();
            setMouseCursor (juce::MouseCursor::UpDownLeftRightResizeCursor);
        }
        std::function<float()> glow;       // 0..1 : intensité de l'activité affichée
        std::function<juce::String()> extra; // petit texte à droite (ex. « SC »)
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            const float rad = r.getHeight() * 0.5f;
            const float v = param->getValue();
            g.setColour (juce::Colour (0xff12151c)); g.fillRoundedRectangle (r, rad);
            // remplissage = valeur
            g.saveState();
            g.reduceClipRegion (r.withWidth (r.getWidth() * v).toNearestInt());
            g.setColour (accent.withAlpha (0.22f)); g.fillRoundedRectangle (r, rad);
            g.restoreState();
            const float gl = glow ? juce::jlimit (0.0f, 1.0f, glow()) : 0.0f;
            if (gl > 0.02f) neonBox (g, r, rad, accent, 0.35f + 0.65f * gl);
            else { g.setColour (accent.withAlpha (dragging ? 0.95f : 0.55f)); g.drawRoundedRectangle (r, rad, 1.2f); }
            g.setFont (font (std::min (15.0f, r.getHeight() * 0.62f), W::bold));
            auto tr8 = r.reduced (rad * 0.8f, 0);
            juce::String ex = extra ? extra() : juce::String();
            if (ex.isNotEmpty())
            {
                g.setColour (accent.withAlpha (0.8f));
                g.drawText (ex, tr8.removeFromRight (tr8.getHeight() * 1.4f), juce::Justification::centredRight);
            }
            g.setColour (col::text);
            g.drawText (text + "  " + param->getCurrentValueAsText(), tr8, juce::Justification::centredLeft);
        }
        void mouseDown (const juce::MouseEvent&) override { start = param->getValue(); dragging = true; attachment->beginGesture(); repaint(); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            const float d = (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / (e.mods.isShiftDown() ? 800.0f : 200.0f);
            attachment->setValueAsPartOfGesture (param->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, start + d)));
        }
        void mouseUp (const juce::MouseEvent&) override { dragging = false; attachment->endGesture(); repaint(); }
        void mouseDoubleClick (const juce::MouseEvent&) override { attachment->setValueAsCompleteGesture (param->convertFrom0to1 (param->getDefaultValue())); }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
        {
            attachment->setValueAsCompleteGesture (param->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, param->getValue() + w.deltaY * 0.1f)));
        }
    private:
        juce::RangedAudioParameter* param = nullptr;
        std::unique_ptr<juce::ParameterAttachment> attachment;
        juce::Colour accent;
        juce::String text;
        float start = 0.0f;
        bool dragging = false;
    };

    //==========================================================================
    // ROUTING : les 5 grands blocs en pastilles, glisser-déposer pour changer l'ordre de la chaîne
    // (paramètre « ordre » 0..119 ; le son bascule pendant un fondu de 10 ms, sans clic). Double-clic = ordre d'usine.
    class RoutingBar : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        RoutingBar (APVTS& s, const juce::String& id)
        {
            param = s.getParameter (id);
            attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
            {
                if (dragIdx < 0) order = t2f::chainFromIndex (juce::roundToInt (v));
                repaint();
            }, s.undoManager);
            attachment->sendInitialUpdate();
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        }
        juce::String title = "ROUTING";
        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            g.setFont (font (16.0f, W::bold)); g.setColour (col::label);
            g.drawText (title, juce::Rectangle<float> (r.getX(), r.getY(), labelW - 8, r.getHeight()), juce::Justification::centredLeft);
            static const juce::uint32 cols[5] = { 0xff3fe0e6, 0xffb06cff, 0xffffa53a, 0xffff4fc4, 0xff5ef2a0 };
            for (int k = 0; k < 5; ++k)
            {
                auto cr = chipRect (k);
                if (k == dragIdx) cr = cr.withX (juce::jlimit (chipRect (0).getX(), chipRect (4).getX(), dragX));
                const auto c = juce::Colour (cols[(size_t) order[(size_t) k]]);
                g.setColour (juce::Colour (0xff141821)); g.fillRoundedRectangle (cr, 8.0f);
                if (k == dragIdx) neonBox (g, cr, 8.0f, c, 1.0f);
                else { g.setColour (c.withAlpha (0.75f)); g.drawRoundedRectangle (cr, 8.0f, 1.4f); }
                g.setFont (font (14.0f, W::bold)); g.setColour (c);
                g.drawFittedText (juce::String (k + 1) + ". " + t2f::chainBlockName (order[(size_t) k]), cr.reduced (6, 0).toNearestInt(), juce::Justification::centred, 1, 0.7f);
                if (k < 4)
                {
                    const auto a = chipRect (k);
                    g.setColour (col::dim);
                    g.drawText (juce::String::fromUTF8 ("›"), juce::Rectangle<float> (a.getRight(), a.getY(), gap, a.getHeight()), juce::Justification::centred);
                }
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            dragIdx = -1;
            for (int k = 0; k < 5; ++k) if (chipRect (k).contains (e.position)) dragIdx = k;
            if (dragIdx >= 0) { grabOff = e.position.x - chipRect (dragIdx).getX(); dragX = chipRect (dragIdx).getX(); }
            repaint();
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragIdx < 0) return;
            dragX = e.position.x - grabOff;
            // échange avec la pastille voisine dès qu'on dépasse son milieu
            const int target = juce::jlimit (0, 4, (int) std::floor ((dragX + chipW() * 0.5f - chipRect (0).getX()) / (chipW() + gap)));
            if (target != dragIdx) { std::swap (order[(size_t) target], order[(size_t) dragIdx]); dragIdx = target; }
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragIdx < 0) return;
            dragIdx = -1;
            attachment->setValueAsCompleteGesture ((float) t2f::chainToIndex (order));
            repaint();
        }
        void mouseDoubleClick (const juce::MouseEvent&) override { attachment->setValueAsCompleteGesture (0.0f); }
    private:
        static constexpr float labelW = 104.0f, gap = 18.0f;
        float chipW() const { return ((float) getWidth() - labelW - 4 * gap) / 5.0f; }
        juce::Rectangle<float> chipRect (int k) const { return { labelW + k * (chipW() + gap), 2.0f, chipW(), (float) getHeight() - 4.0f }; }
        juce::RangedAudioParameter* param = nullptr;
        std::unique_ptr<juce::ParameterAttachment> attachment;
        std::array<int, 5> order { 0, 1, 2, 3, 4 };
        int dragIdx = -1;
        float dragX = 0, grabOff = 0;
    };

    class HeaderButton : public juce::Button
    {
    public:
        HeaderButton (const juce::String& name) : juce::Button (name) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        juce::Colour accent = col::cyan;
        bool lit = false, flat = false;
        std::function<void (juce::Graphics&, juce::Rectangle<float>)> drawContent;
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            const bool on = this->lit || getToggleState();
            if (flat)
            {
                if (over) { g.setColour (juce::Colours::white.withAlpha (0.05f)); g.fillRoundedRectangle (r, 6.0f); }
                if (drawContent) drawContent (g, r);
                return;
            }
            juce::ColourGradient bg (juce::Colour (0xff2b313d), 0, r.getY(), juce::Colour (0xff20242d), 0, r.getBottom(), false);
            if (on) bg = juce::ColourGradient (accent.withAlpha (0.22f).overlaidWith (juce::Colour (0x00000000)), 0, r.getY(), juce::Colour (0xff20242d), 0, r.getBottom(), false);
            g.setGradientFill (bg); g.fillRoundedRectangle (r, 7.0f);
            if (on) neonBox (g, r, 7.0f, accent, 1.0f);
            else { g.setColour (juce::Colours::white.withAlpha (over ? 0.25f : 0.12f)); g.drawRoundedRectangle (r, 7.0f, 1.0f); }
            if (down) { g.setColour (juce::Colours::black.withAlpha (0.15f)); g.fillRoundedRectangle (r, 7.0f); }
            if (drawContent) drawContent (g, r);
            else
            {
                g.setFont (font (15.0f, W::semibold));
                if (on) neonText (g, L (getButtonText()), r, juce::Justification::centred, accent);
                else { g.setColour (juce::Colour (0xffc8cedb)); g.drawText (L (getButtonText()), r, juce::Justification::centred); }
            }
        }
    };
}
