#pragma once
#include "Theme.h"
#include "../FxTrack.h"

namespace t2f::ui
{
    // =========================================================================
    // PISTE FX : 5 lignes (backverb, reverse, écho, stutter, radio) sur une règle en mesures.
    // - glisser dans une ligne vide : crée un bloc (calé sur le temps ; Maj = libre)
    // - glisser un bloc : le déplacer ; glisser un bord : l'allonger / le raccourcir
    // - double-clic ou clic droit sur un bloc : le supprimer
    // - molette : avancer / reculer ; Ctrl (ou Cmd) + molette : zoom ; glisser la règle : se déplacer
    // La tête de lecture et la forme d'onde suivent la lecture du logiciel en direct.
    // =========================================================================
    class FxTrackView : public juce::Component, private juce::Timer
    {
    public:
        explicit FxTrackView (FxTrack& t) : track (t)
        {
            blocks = track.blocks(); seenVersion = track.getVersion();
            setMouseCursor (juce::MouseCursor::NormalCursor);
            startTimerHz (30);
        }

        std::array<juce::Colour, FxTrack::numTypes> colours {
            juce::Colour (0xff3fe0e6), juce::Colour (0xffb06cff), juce::Colour (0xff3aa8ff), juce::Colour (0xffffa53a), juce::Colour (0xffff4fc4),
            juce::Colour (0xffffd84a), juce::Colour (0xff5ef2a0), juce::Colour (0xffe8ecf4), juce::Colour (0xff9b51e0), juce::Colour (0xffc6ff3d) };
        bool follow = true;

        void clearAll() { blocks.clear(); commit(); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (juce::Colour (0xff10141b)); g.fillRoundedRectangle (r, 10.0f);
            g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);

            const auto lane0 = lanesArea();
            const float lh = laneH();
            static const char* names[2][FxTrack::numTypes] = { { "BACKVERB", "REVERSE", "ECHO", "STUTTER", "RADIO", "TAPE STOP", "AUTO-PAN", "CHORUS", "DEMON", "AD-LIB" },
                                               { "BACKVERB", "REVERSE", "ÉCHO", "STUTTER", "RADIO", "TAPE STOP", "AUTO-PAN", "REFRAIN", "DEMON", "AD-LIB" } };
            // étiquettes
            for (int k = 0; k < FxTrack::numTypes; ++k)
            {
                const juce::Rectangle<float> lr (r.getX() + 10, lane0.getY() + k * lh, labelW - 14, lh);
                g.setFont (font (std::min (14.0f, lh * 0.8f), W::bold)); g.setColour (colours[(size_t) k]);
                g.drawText (juce::String::fromUTF8 (names[isEnglish() ? 0 : 1][k]), lr, juce::Justification::centredLeft);
                g.setColour (juce::Colours::white.withAlpha (k % 2 ? 0.025f : 0.045f));
                g.fillRect (juce::Rectangle<float> (lane0.getX(), lane0.getY() + k * lh, lane0.getWidth(), lh));
            }

            // grille : mesures et temps
            const double qb = track.qnPerBar();
            const double q0 = view0, q1 = view0 + lane0.getWidth() * qnPerPx;
            const auto ruler = rulerArea();
            g.setFont (font (12.0f, W::semibold));
            const double pxPerBar = qb / qnPerPx;
            const int barStep = pxPerBar < 18 ? 8 : pxPerBar < 36 ? 4 : pxPerBar < 70 ? 2 : 1;
            for (int bar = (int) std::floor (q0 / qb); bar * qb <= q1; ++bar)
            {
                if (bar < 0) continue;
                const float x = xOf (bar * qb);
                const bool major = bar % barStep == 0;
                g.setColour (juce::Colours::white.withAlpha (major ? 0.16f : 0.07f));
                g.fillRect (juce::Rectangle<float> (x, ruler.getY() + (major ? 2.0f : 10.0f), 1.0f, lane0.getBottom() - ruler.getY() - (major ? 2.0f : 10.0f)));
                if (major) { g.setColour (col::label); g.drawText (juce::String (bar + 1), juce::Rectangle<float> (x + 3, ruler.getY(), 40, ruler.getHeight()), juce::Justification::centredLeft); }
                if (pxPerBar > 60)
                    for (int b = 1; b < (int) std::round (qb); ++b)
                    {
                        g.setColour (juce::Colours::white.withAlpha (0.035f));
                        g.fillRect (juce::Rectangle<float> (xOf (bar * qb + b), lane0.getY(), 1.0f, lane0.getHeight()));
                    }
            }

            // forme d'onde enregistrée pendant la lecture (ta voix, en fond)
            {
                const float cy = lane0.getCentreY(), hh = lane0.getHeight() * 0.48f;
                g.setColour (juce::Colour (0xff8a93a5).withAlpha (0.22f));
                for (int x = 0; x < (int) lane0.getWidth(); x += 2)
                {
                    const double qa = view0 + x * qnPerPx, qz = qa + 2 * qnPerPx;
                    float v = 0.0f;
                    for (int i = (int) std::floor (qa * FxTrack::envPerQn); i <= (int) std::floor (qz * FxTrack::envPerQn); ++i) v = std::max (v, track.levelAt (i));
                    if (v > 0.01f) g.fillRect (juce::Rectangle<float> (lane0.getX() + x, cy - v * hh, 1.5f, 2 * v * hh));
                }
            }

            // blocs
            g.saveState();
            g.reduceClipRegion (lane0.toNearestInt());
            for (int i = 0; i < (int) blocks.size(); ++i)
            {
                const auto& b = blocks[(size_t) i];
                auto br = blockRect (b);
                if (br.getRight() < lane0.getX() || br.getX() > lane0.getRight()) continue;
                const auto c = colours[(size_t) b.type];
                const bool hot = i == hoverIdx || i == dragIdx;
                g.setColour (c.withAlpha (hot ? 0.55f : 0.38f)); g.fillRoundedRectangle (br, 4.0f);
                g.setColour (c); g.drawRoundedRectangle (br, 4.0f, hot ? 2.0f : 1.2f);
                g.setColour (juce::Colours::white.withAlpha (0.9f)); g.setFont (font (std::min (12.0f, br.getHeight() * 0.75f), W::semibold));
                if (br.getWidth() > 46) g.drawText (lengthText (b), br.reduced (6, 0), juce::Justification::centredLeft);
            }
            g.restoreState();

            // tête de lecture (position réelle du logiciel)
            const double pp = track.playPpq.load();
            if (pp >= q0 && pp <= q1)
            {
                const float x = xOf (pp);
                juce::Path ph; ph.startNewSubPath (x, ruler.getY()); ph.lineTo (x, lane0.getBottom());
                neonStroke (g, ph, juce::Colours::white, 2.0f, track.playing.load() ? 1.0f : 0.4f);
            }
            if (blocks.empty())
            {
                g.setFont (font (15.0f, W::medium)); g.setColour (col::dim);
                g.drawText (tr ("Drag in a lane to put an effect on your bars  •  double-click a block to remove it",
                                "Glisse dans une ligne pour poser un effet sur tes mesures  •  double-clic sur un bloc pour l'enlever"),
                            lane0, juce::Justification::centred);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            int edge = 0; const int i = hit (e.position, edge);
            if (i != hoverIdx) { hoverIdx = i; repaint(); }
            setMouseCursor (i >= 0 ? (edge != 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor)
                                   : (rulerArea().contains (e.position) ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::CrosshairCursor));
        }
        void mouseExit (const juce::MouseEvent&) override { hoverIdx = -1; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragMode = none; dragIdx = -1;
            if (rulerArea().contains (e.position) || ! lanesArea().contains (e.position))
            { dragMode = pan; panFrom = view0; follow = false; return; }
            int edge = 0; const int i = hit (e.position, edge);
            if (i >= 0 && e.mods.isPopupMenu()) { blocks.erase (blocks.begin() + i); hoverIdx = -1; commit(); return; }
            if (i >= 0)
            {
                dragIdx = i; orig = blocks[(size_t) i];
                dragMode = edge < 0 ? leftEdge : edge > 0 ? rightEdge : move;
                grabQ = qOf (e.position.x);
                return;
            }
            // nouveau bloc
            const int lane = laneOf (e.position.y);
            if (lane < 0) return;
            const double q = snap (qOf (e.position.x), e.mods);
            blocks.push_back ({ lane, q, q + track.qnPerBar() * 0.25 });
            dragIdx = (int) blocks.size() - 1; orig = blocks.back(); dragMode = create; grabQ = q;
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragMode == pan) { view0 = std::max (0.0, panFrom - e.getDistanceFromDragStartX() * qnPerPx); repaint(); return; }
            if (dragIdx < 0 || dragIdx >= (int) blocks.size()) return;
            auto& b = blocks[(size_t) dragIdx];
            const double q = qOf (e.position.x), minLen = 0.25;
            switch (dragMode)
            {
                case create:
                {
                    const double s2 = snap (q, e.mods), mn = e.mods.isShiftDown() ? minLen : 1.0;
                    if (s2 >= grabQ) { b.a = grabQ; b.b = std::max (s2, grabQ + mn); }
                    else { b.a = s2; b.b = grabQ + mn; }
                    break;
                }
                case move: { const double d = snap (orig.a + (q - grabQ), e.mods) - orig.a; b.a = std::max (0.0, orig.a + d); b.b = b.a + (orig.b - orig.a);
                             const int lane = laneOf (e.position.y); if (lane >= 0) b.type = lane; break; }
                case leftEdge: b.a = std::clamp (snap (q, e.mods), 0.0, orig.b - minLen); break;
                case rightEdge: b.b = std::max (orig.a + minLen, snap (q, e.mods)); break;
                default: break;
            }
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragMode != none && dragMode != pan) commit();
            dragMode = none; dragIdx = -1;
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            int edge = 0; const int i = hit (e.position, edge);
            if (i >= 0) { blocks.erase (blocks.begin() + i); hoverIdx = -1; commit(); }
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.mods.isCommandDown() || e.mods.isCtrlDown())
            {
                const double qAt = qOf (e.position.x);
                qnPerPx = juce::jlimit (0.004, 0.5, qnPerPx * std::pow (0.8, (double) (w.deltaY * 4.0f)));
                view0 = std::max (0.0, qAt - (e.position.x - lanesArea().getX()) * qnPerPx);
            }
            else
            {
                const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
                view0 = std::max (0.0, view0 - d * 300.0 * qnPerPx);
                follow = false;
            }
            repaint();
        }

        void zoom (double factor) { const double mid = view0 + lanesArea().getWidth() * 0.5 * qnPerPx; qnPerPx = juce::jlimit (0.004, 0.5, qnPerPx * factor); view0 = std::max (0.0, mid - lanesArea().getWidth() * 0.5 * qnPerPx); repaint(); }

    private:
        enum DragMode { none, pan, create, move, leftEdge, rightEdge };
        static constexpr float labelW = 100.0f, rulerH = 16.0f;

        juce::Rectangle<float> rulerArea() const { auto r = getLocalBounds().toFloat().reduced (4.0f); return { r.getX() + labelW, r.getY(), r.getWidth() - labelW, rulerH }; }
        juce::Rectangle<float> lanesArea() const { auto r = getLocalBounds().toFloat().reduced (4.0f); return { r.getX() + labelW, r.getY() + rulerH, r.getWidth() - labelW, r.getHeight() - rulerH }; }
        float laneH() const { return lanesArea().getHeight() / (float) FxTrack::numTypes; }
        float xOf (double q) const { return lanesArea().getX() + (float) ((q - view0) / qnPerPx); }
        double qOf (float x) const { return view0 + (x - lanesArea().getX()) * qnPerPx; }
        int laneOf (float y) const { const auto l = lanesArea(); if (y < l.getY() || y >= l.getBottom()) return -1; return juce::jlimit (0, FxTrack::numTypes - 1, (int) ((y - l.getY()) / laneH())); }
        double snap (double q, const juce::ModifierKeys& m) const { return m.isShiftDown() ? std::max (0.0, q) : std::max (0.0, std::round (q)); }
        juce::Rectangle<float> blockRect (const FxBlock& b) const
        {
            const auto l = lanesArea(); const float lh = laneH();
            return { xOf (b.a), l.getY() + b.type * lh + 2.0f, std::max (3.0f, (float) ((b.b - b.a) / qnPerPx)), lh - 4.0f };
        }
        int hit (juce::Point<float> p, int& edge) const
        {
            for (int i = (int) blocks.size() - 1; i >= 0; --i)
            {
                const auto br = blockRect (blocks[(size_t) i]);
                if (br.expanded (2.0f, 0.0f).contains (p))
                {
                    edge = p.x < br.getX() + 6 ? -1 : p.x > br.getRight() - 6 ? 1 : 0;
                    if (br.getWidth() < 16) edge = p.x > br.getCentreX() ? 1 : 0;
                    return i;
                }
            }
            return -1;
        }
        juce::String lengthText (const FxBlock& b) const
        {
            const double qb = track.qnPerBar(), len = b.b - b.a;
            const int bar = (int) std::floor (b.a / qb) + 1;
            juce::String l = len >= qb ? juce::String (len / qb, len / qb == std::floor (len / qb) ? 0 : 1) + " mes." : juce::String (len, len == std::floor (len) ? 0 : 2) + " t.";
            return juce::String ("m.") + juce::String (bar) + "  " + l;
        }
        void commit() { track.setBlocks (blocks); blocks = track.blocks(); seenVersion = track.getVersion(); repaint(); }

        void timerCallback() override
        {
            if (! isShowing()) return;
            if (dragMode == none && track.getVersion() != seenVersion) { blocks = track.blocks(); seenVersion = track.getVersion(); }
            if (follow && track.playing.load())
            {
                const double pp = track.playPpq.load(), span = lanesArea().getWidth() * qnPerPx;
                if (pp < view0 || pp > view0 + span * 0.9) view0 = std::max (0.0, pp - span * 0.1);
            }
            repaint();
        }

        FxTrack& track;
        std::vector<FxBlock> blocks;
        int seenVersion = 0, hoverIdx = -1, dragIdx = -1;
        DragMode dragMode = none;
        FxBlock orig;
        double view0 = 0.0, qnPerPx = 0.05, grabQ = 0.0, panFrom = 0.0;
    };
}
