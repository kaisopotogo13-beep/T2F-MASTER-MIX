#pragma once
#include "Theme.h"
#include "../FxTrack.h"
#include <functional>

namespace t2f::ui
{
    // =========================================================================
    // ÉDITEUR PEINT (style ToneDraw) : on peint les effets en couleur directement sur la forme d'onde de la voix.
    //  - forme d'onde en miroir, enregistrée pendant la lecture du logiciel (32 points par temps)
    //  - grille au tempo, tête de lecture, SUIVRE, mini-carte en bas
    //  - outils : SÉLECTION (déplacer / étirer), CRAYON (peindre), GOMME ; SNAP libre / 1/4 / 1/8 / 1/16
    //  - 2 bandes fines en haut : REFRAIN (couplet / refrain) et AUTO-PAN
    // =========================================================================
    class WaveformFxEditor : public juce::Component, private juce::Timer
    {
    public:
        enum Tool { select = 0, pencil, eraser };

        explicit WaveformFxEditor (FxTrack& t) : track (t)
        {
            blocks = track.blocks(); seenVersion = track.getVersion();
            startTimerHz (60);
        }

        // couleurs des effets (types de la piste FX)
        static juce::Colour colourOf (int type)
        {
            switch (type)
            {
                case 0: case 1: return juce::Colour (0xff2b9bff);   // reverse / backverb
                case 2:         return juce::Colour (0xffff6b2b);   // throw / écho
                case 3:         return juce::Colour (0xffffd12b);   // stutter
                case 4:         return juce::Colour (0xffff3b8d);   // radio
                case 5:         return juce::Colour (0xffc8d0dc);   // tape stop
                case 6:         return juce::Colour (0xff5ef2a0);   // auto-pan
                case 7:         return juce::Colour (0xffe8ecf4);   // refrain
                case 8:         return juce::Colour (0xff9b51e0);   // demon
                case 9:         return juce::Colour (0xffc6ff3d);   // ad-lib (vert citron)
                default:        return juce::Colours::white;
            }
        }
        static juce::String nameOf (int type)
        {
            switch (type)
            {
                case 0: return "BACKVERB";
                case 1: return "REVERSE";
                case 2: return tr ("THROW", "THROW");
                case 3: return "STUTTER";
                case 4: return "RADIO";
                case 5: return "TAPE STOP";
                case 6: return "AUTO-PAN";
                case 7: return tr ("CHORUS", "REFRAIN");
                case 8: return "DEMON";
                case 9: return "AD-LIB";
                default: return {};
            }
        }

        Tool tool = pencil;
        int paintType = 2;       // type peint par le crayon (carte sélectionnée)
        int snapIndex = 2;       // 0 libre, 1 = 1/4, 2 = 1/8, 3 = 1/16
        bool follow = true;
        std::function<void (int)> onStripClicked;   // clic sur l'étiquette REFRAIN / AUTO-PAN → inspecteur

        void clearAll() { blocks.clear(); commit(); }
        void setAll (std::vector<FxBlock> v) { blocks = std::move (v); commit(); }
        std::vector<FxBlock> getAll() const { return blocks; }
        // tests / vidéos : fenêtre visible imposée
        void setViewForTest (double q0, double qPerPx) { blocks = track.blocks(); seenVersion = track.getVersion(); view0 = q0; qnPerPx = qPerPx; follow = false; repaint(); }
        float mainWidthForTest() const { return mainArea().getWidth(); }

        void zoom (double factor)
        {
            const auto l = mainArea();
            const double mid = view0 + l.getWidth() * 0.5 * qnPerPx;
            qnPerPx = juce::jlimit (0.002, 0.5, qnPerPx * factor);
            view0 = std::max (0.0, mid - l.getWidth() * 0.5 * qnPerPx);
            repaint();
        }

        //------------------------------------------------------------------
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (juce::Colour (0xff0d1016)); g.fillRoundedRectangle (r, 12.0f);
            g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

            const auto ruler = rulerArea(), main = mainArea(), mini = miniArea();
            const double qb = track.qnPerBar();
            const double q0 = view0, q1 = view0 + main.getWidth() * qnPerPx;

            // étiquettes des bandes
            for (int k = 0; k < 2; ++k)
            {
                const auto sr = stripArea (k);
                g.setColour (juce::Colours::white.withAlpha (0.035f)); g.fillRect (sr.withX (main.getX()).withWidth (main.getWidth()));
                g.setFont (font (13.0f, W::bold)); g.setColour (colourOf (k == 0 ? 7 : 6));
                g.drawText (nameOf (k == 0 ? 7 : 6), juce::Rectangle<float> (r.getX() + 12, sr.getY(), labelW - 16, sr.getHeight()), juce::Justification::centredLeft);
            }
            g.setFont (font (13.0f, W::bold)); g.setColour (col::label);
            g.drawText (tr ("VOICE", "VOIX"), juce::Rectangle<float> (r.getX() + 12, main.getY(), labelW - 16, 20), juce::Justification::centredLeft);

            // grille : mesures, temps, divisions du SNAP
            const double pxPerBar = qb / qnPerPx;
            const int barStep = pxPerBar < 18 ? 8 : pxPerBar < 36 ? 4 : pxPerBar < 70 ? 2 : 1;
            g.setFont (font (12.0f, W::semibold));
            const float gridTop = ruler.getY(), gridBot = main.getBottom();
            const double sub = snapQn();
            if (sub > 0.0 && sub / qnPerPx > 7.0)
                for (double q = std::floor (q0 / sub) * sub; q <= q1; q += sub)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.025f));
                    g.fillRect (juce::Rectangle<float> (xOf (q), main.getY(), 1.0f, main.getHeight()));
                }
            for (int bar = std::max (0, (int) std::floor (q0 / qb)); bar * qb <= q1; ++bar)
            {
                const float x = xOf (bar * qb);
                const bool major = bar % barStep == 0;
                if (pxPerBar > 50)
                    for (int b = 1; b < (int) std::round (qb); ++b)
                    {
                        g.setColour (juce::Colours::white.withAlpha (0.05f));
                        g.fillRect (juce::Rectangle<float> (xOf (bar * qb + b), main.getY(), 1.0f, main.getHeight()));
                    }
                g.setColour (juce::Colours::white.withAlpha (major ? 0.18f : 0.08f));
                g.fillRect (juce::Rectangle<float> (x, gridTop + (major ? 2.0f : 12.0f), 1.0f, gridBot - gridTop - (major ? 2.0f : 12.0f)));
                if (major) { g.setColour (col::label); g.drawText (juce::String (bar + 1), juce::Rectangle<float> (x + 4, ruler.getY(), 40, ruler.getHeight()), juce::Justification::centredLeft); }
            }

            // forme d'onde HD en miroir
            {
                const float cy = main.getCentreY(), hh = main.getHeight() * 0.46f;
                juce::Path wave;
                bool started = false;
                std::vector<float> tops;
                tops.reserve ((size_t) main.getWidth() + 2);
                for (int x = 0; x <= (int) main.getWidth(); ++x)
                {
                    const double qa = view0 + x * qnPerPx, qz = qa + qnPerPx;
                    float v = 0.0f;
                    const int i0 = (int) std::floor (qa * FxTrack::envPerQn), i1 = std::max (i0, (int) std::floor (qz * FxTrack::envPerQn));
                    for (int i = i0; i <= i1; ++i) v = std::max (v, track.levelAt (i));
                    tops.push_back (v);
                }
                for (int x = 0; x < (int) tops.size(); ++x)
                {
                    const float px = main.getX() + x, py = cy - tops[(size_t) x] * hh;
                    if (! started) { wave.startNewSubPath (px, cy); started = true; }
                    wave.lineTo (px, py);
                }
                for (int x = (int) tops.size() - 1; x >= 0; --x) wave.lineTo (main.getX() + x, cy + tops[(size_t) x] * hh);
                wave.closeSubPath();
                juce::ColourGradient gr (juce::Colour (0xff7d8aa3).withAlpha (0.55f), 0, main.getY(), juce::Colour (0xffc6cfdf).withAlpha (0.75f), 0, cy, true);
                g.setGradientFill (gr); g.fillPath (wave);
                g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRect (juce::Rectangle<float> (main.getX(), cy, main.getWidth(), 1.0f));
                if (track.waveEndQn() <= 0.0)
                {
                    g.setFont (font (18.0f, W::medium)); g.setColour (col::dim);
                    g.drawFittedText (tr ("Press play in your DAW: your voice appears here. Then paint the effects on the words (PENCIL), or click AUTO AI.",
                                          "Lance la lecture dans ton logiciel : ta voix apparaît ici. Peins ensuite les effets sur les mots (CRAYON), ou clique sur AUTO IA."),
                                      main.reduced (40, 0).toNearestInt(), juce::Justification::centred, 2);
                }
            }

            // blocs peints (translucides, bordure vive, étiquette)
            g.saveState();
            g.reduceClipRegion (juce::Rectangle<float> (main.getX(), stripArea (0).getY(), main.getWidth(), main.getBottom() - stripArea (0).getY()).toNearestInt());
            for (int i = 0; i < (int) blocks.size(); ++i)
            {
                const auto& b = blocks[(size_t) i];
                auto br = blockRect (b);
                if (br.getRight() < main.getX() || br.getX() > main.getRight()) continue;
                const auto c = colourOf (b.type);
                const bool hot = i == hoverIdx || i == dragIdx;
                g.setColour (c.withAlpha (hot ? 0.48f : 0.35f)); g.fillRoundedRectangle (br, 5.0f);
                g.setColour (c); g.drawRoundedRectangle (br, 5.0f, hot ? 2.4f : 1.6f);
                if (br.getWidth() > 30 && b.type != 6 && b.type != 7)
                {
                    g.setFont (font (13.0f, W::bold)); g.setColour (juce::Colours::white);
                    g.drawText (nameOf (b.type), br.reduced (6, 4).withHeight (16), juce::Justification::topLeft);
                }
            }
            g.restoreState();

            // tête de lecture
            const double pp = track.playPpq.load();
            if (pp >= q0 && pp <= q1)
            {
                const float x = xOf (pp);
                juce::Path ph; ph.startNewSubPath (x, ruler.getY()); ph.lineTo (x, main.getBottom());
                neonStroke (g, ph, juce::Colours::white, 2.0f, track.playing.load() ? 1.0f : 0.45f);
            }

            // mini-carte (tout le morceau enregistré + fenêtre visible)
            {
                const double total = std::max ({ 16.0 * qb, track.waveEndQn(), q1, lastBlockEnd() + qb });
                g.setColour (juce::Colour (0xff151a23)); g.fillRoundedRectangle (mini, 5.0f);
                const float cy = mini.getCentreY(), hh = mini.getHeight() * 0.42f;
                g.setColour (juce::Colour (0xff6f7a90).withAlpha (0.6f));
                for (int x = 0; x < (int) mini.getWidth(); x += 2)
                {
                    const double qa = total * x / mini.getWidth(), qz = total * (x + 2) / mini.getWidth();
                    float v = 0.0f;
                    for (int i = (int) (qa * FxTrack::envPerQn); i <= (int) (qz * FxTrack::envPerQn); i += 2) v = std::max (v, track.levelAt (i));
                    if (v > 0.01f) g.fillRect (juce::Rectangle<float> (mini.getX() + x, cy - v * hh, 1.5f, 2 * v * hh));
                }
                for (auto& b : blocks)
                {
                    g.setColour (colourOf (b.type).withAlpha (0.8f));
                    g.fillRect (juce::Rectangle<float> (mini.getX() + (float) (b.a / total) * mini.getWidth(), mini.getBottom() - 5,
                                                        std::max (2.0f, (float) ((b.b - b.a) / total) * mini.getWidth()), 4));
                }
                const auto vw = juce::Rectangle<float> (mini.getX() + (float) (q0 / total) * mini.getWidth(), mini.getY(),
                                                        std::max (8.0f, (float) ((q1 - q0) / total) * mini.getWidth()), mini.getHeight());
                g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRoundedRectangle (vw, 4.0f);
                g.setColour (col::cyan.withAlpha (0.8f)); g.drawRoundedRectangle (vw, 4.0f, 1.2f);
                miniTotal = total;
            }

        }

        //------------------------------------------------------------------
        void mouseMove (const juce::MouseEvent& e) override
        {
            int edge = 0; const int i = hit (e.position, edge);
            if (i != hoverIdx) { hoverIdx = i; repaint(); }
            if (miniArea().contains (e.position) || rulerArea().contains (e.position)) setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            else if (tool == eraser) setMouseCursor (juce::MouseCursor::CrosshairCursor);
            else if (tool == select && i >= 0) setMouseCursor (edge != 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor);
            else setMouseCursor (tool == pencil ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
        }
        void mouseExit (const juce::MouseEvent&) override { hoverIdx = -1; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragMode = none; dragIdx = -1;
            const auto p = e.position;
            if (miniArea().contains (p)) { dragMode = miniPan; follow = false; miniJump (p.x); return; }
            if (rulerArea().contains (p)) { dragMode = pan; panFrom = view0; follow = false; return; }
            for (int k = 0; k < 2; ++k)
                if (juce::Rectangle<float> (0, stripArea (k).getY(), labelW, stripArea (k).getHeight()).contains (p))
                { if (onStripClicked) onStripClicked (k == 0 ? 7 : 6); return; }
            int edge = 0; const int i = hit (p, edge);
            if (e.mods.isPopupMenu() || tool == eraser)
            {
                if (i >= 0) { blocks.erase (blocks.begin() + i); hoverIdx = -1; repaint(); }
                dragMode = erase;
                return;
            }
            if (tool == select)
            {
                if (i < 0) { dragMode = pan; panFrom = view0; follow = false; return; }
                dragIdx = i; orig = blocks[(size_t) i];
                dragMode = edge < 0 ? leftEdge : edge > 0 ? rightEdge : move;
                grabQ = qOf (p.x);
                return;
            }
            // CRAYON : dans une bande = bloc refrain / auto-pan ; ailleurs = l'effet choisi
            int type = paintType;
            if (stripArea (0).withX (mainArea().getX()).withWidth (mainArea().getWidth()).contains (p)) type = 7;
            else if (stripArea (1).withX (mainArea().getX()).withWidth (mainArea().getWidth()).contains (p)) type = 6;
            else if (! mainArea().contains (p)) return;
            const double q = snap (qOf (p.x), e.mods);
            blocks.push_back ({ type, q, q + std::max (0.25, snapQn() > 0 ? snapQn() : 0.25) });
            dragIdx = (int) blocks.size() - 1; orig = blocks.back(); dragMode = create; grabQ = q;
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragMode == pan) { view0 = std::max (0.0, panFrom - e.getDistanceFromDragStartX() * qnPerPx); repaint(); return; }
            if (dragMode == miniPan) { miniJump (e.position.x); return; }
            if (dragMode == erase)
            {
                int edge = 0; const int i = hit (e.position, edge);
                if (i >= 0) { blocks.erase (blocks.begin() + i); repaint(); }
                return;
            }
            if (dragIdx < 0 || dragIdx >= (int) blocks.size()) return;
            auto& b = blocks[(size_t) dragIdx];
            const double q = qOf (e.position.x), minLen = 0.0625;
            switch (dragMode)
            {
                case create:
                {
                    const double s2 = snap (q, e.mods), mn = snapQn() > 0 ? snapQn() : minLen;
                    if (s2 >= grabQ) { b.a = grabQ; b.b = std::max (s2, grabQ + mn); }
                    else { b.a = s2; b.b = grabQ + mn; }
                    break;
                }
                case move: { const double d = snap (orig.a + (q - grabQ), e.mods) - orig.a; b.a = std::max (0.0, orig.a + d); b.b = b.a + (orig.b - orig.a); break; }
                case leftEdge: b.a = std::clamp (snap (q, e.mods), 0.0, orig.b - minLen); break;
                case rightEdge: b.b = std::max (orig.a + minLen, snap (q, e.mods)); break;
                default: break;
            }
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragMode != none && dragMode != pan && dragMode != miniPan) commit();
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
                qnPerPx = juce::jlimit (0.002, 0.5, qnPerPx * std::pow (0.8, (double) (w.deltaY * 4.0f)));
                view0 = std::max (0.0, qAt - (e.position.x - mainArea().getX()) * qnPerPx);
            }
            else
            {
                const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
                view0 = std::max (0.0, view0 - d * 300.0 * qnPerPx);
                follow = false;
            }
            repaint();
        }

    private:
        enum DragMode { none, pan, miniPan, create, move, leftEdge, rightEdge, erase };
        static constexpr float labelW = 86.0f, rulerH = 22.0f, stripH = 20.0f, miniH = 30.0f;

        juce::Rectangle<float> inner() const { return getLocalBounds().toFloat().reduced (6.0f); }
        juce::Rectangle<float> rulerArea() const { auto r = inner(); return { r.getX() + labelW, r.getY(), r.getWidth() - labelW, rulerH }; }
        juce::Rectangle<float> stripArea (int k) const { auto r = inner(); return { r.getX() + labelW, r.getY() + rulerH + k * (stripH + 2), r.getWidth() - labelW, stripH }; }
        juce::Rectangle<float> mainArea() const
        {
            auto r = inner(); const float top = r.getY() + rulerH + 2 * (stripH + 2) + 4;
            return { r.getX() + labelW, top, r.getWidth() - labelW, r.getBottom() - miniH - 8 - top };
        }
        juce::Rectangle<float> miniArea() const { auto r = inner(); return { r.getX() + labelW, r.getBottom() - miniH, r.getWidth() - labelW, miniH }; }

        double snapQn() const { static const double s[4] = { 0.0, 1.0, 0.5, 0.25 }; return s[juce::jlimit (0, 3, snapIndex)]; }
        float xOf (double q) const { return mainArea().getX() + (float) ((q - view0) / qnPerPx); }
        double qOf (float x) const { return view0 + (x - mainArea().getX()) * qnPerPx; }
        double snap (double q, const juce::ModifierKeys& m) const
        {
            const double s = snapQn();
            if (m.isShiftDown() || s <= 0.0) return std::max (0.0, q);
            return std::max (0.0, std::round (q / s) * s);
        }
        juce::Rectangle<float> blockRect (const FxBlock& b) const
        {
            const float x = xOf (b.a), w = std::max (3.0f, (float) ((b.b - b.a) / qnPerPx));
            if (b.type == 7) return { x, stripArea (0).getY() + 1, w, stripH - 2 };
            if (b.type == 6) return { x, stripArea (1).getY() + 1, w, stripH - 2 };
            const auto m = mainArea();
            return { x, m.getY() + 2, w, m.getHeight() - 4 };
        }
        int hit (juce::Point<float> p, int& edge) const
        {
            for (int i = (int) blocks.size() - 1; i >= 0; --i)
            {
                const auto br = blockRect (blocks[(size_t) i]);
                if (br.expanded (3.0f, 0.0f).contains (p))
                {
                    edge = p.x < br.getX() + 7 ? -1 : p.x > br.getRight() - 7 ? 1 : 0;
                    if (br.getWidth() < 18) edge = p.x > br.getCentreX() ? 1 : 0;
                    return i;
                }
            }
            return -1;
        }
        double lastBlockEnd() const { double e = 0.0; for (auto& b : blocks) e = std::max (e, b.b); return e; }
        void miniJump (float x)
        {
            const auto m = miniArea();
            const double span = mainArea().getWidth() * qnPerPx;
            view0 = std::max (0.0, miniTotal * (x - m.getX()) / m.getWidth() - span * 0.5);
            repaint();
        }
        void commit() { track.setBlocks (blocks); blocks = track.blocks(); seenVersion = track.getVersion(); repaint(); }

        void timerCallback() override
        {
            if (! isShowing()) return;
            if (dragMode == none && track.getVersion() != seenVersion) { blocks = track.blocks(); seenVersion = track.getVersion(); }
            if (follow && track.playing.load())
            {
                const double pp = track.playPpq.load(), span = mainArea().getWidth() * qnPerPx;
                if (pp < view0 || pp > view0 + span * 0.85) view0 = std::max (0.0, pp - span * 0.1);
            }
            repaint();
        }

        FxTrack& track;
        std::vector<FxBlock> blocks;
        int seenVersion = 0, hoverIdx = -1, dragIdx = -1;
        DragMode dragMode = none;
        FxBlock orig;
        double view0 = 0.0, qnPerPx = 0.02, grabQ = 0.0, panFrom = 0.0;
        mutable double miniTotal = 64.0;
    };
}
