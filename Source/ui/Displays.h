#pragma once
#include "Controls.h"
#include "../PluginProcessor.h"
#include <juce_dsp/juce_dsp.h>

namespace t2f::ui
{
    //==========================================================================
    // Analyse FFT d'un tampon de l'audio (pour les affichages)
    class SpectrumSource
    {
    public:
        explicit SpectrumSource (const ScopeFifo& f) : fifo (f) { buf.assign (2 * N, 0.0f); }

        // remplit 'out' (dB) sur une échelle logarithmique fLo..fHi
        void compute (std::vector<float>& out, int points, float fLo, float fHi, double sr, float tiltDbPerOct = 3.0f)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            fifo.read (buf.data(), N);
            window.multiplyWithWindowingTable (buf.data(), (size_t) N);
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            out.resize ((size_t) points);
            const float binHz = (float) (sr / N), norm = 4.0f / (float) N;
            for (int p = 0; p < points; ++p)
            {
                const float f0 = fLo * std::pow (fHi / fLo, (float) p / (float) points);
                const float f1 = fLo * std::pow (fHi / fLo, (float) (p + 1) / (float) points);
                int b0 = (int) (f0 / binHz), b1 = std::max (b0, (int) (f1 / binHz));
                b0 = juce::jlimit (1, N / 2 - 1, b0); b1 = juce::jlimit (b0, N / 2 - 1, b1);
                float m = 0; for (int b = b0; b <= b1; ++b) m = std::max (m, buf[(size_t) b]);
                const float fc = std::sqrt (f0 * f1);
                out[(size_t) p] = 20.0f * std::log10 (m * norm + 1.0e-9f) + tiltDbPerOct * std::log2 (fc / 1000.0f);
            }
        }
    private:
        static constexpr int order = 11, N = 1 << order;
        const ScopeFifo& fifo;
        juce::dsp::FFT fft { order };
        juce::dsp::WindowingFunction<float> window { (size_t) N, juce::dsp::WindowingFunction<float>::hann };
        std::vector<float> buf;
    };

    // grille fine d'un petit graphique
    inline void drawGrid (juce::Graphics& g, juce::Rectangle<float> r, int nx, int ny, float alpha = 0.07f)
    {
        g.setColour (juce::Colours::white.withAlpha (alpha));
        for (int i = 1; i < nx; ++i) g.drawVerticalLine ((int) (r.getX() + r.getWidth() * i / nx), r.getY(), r.getBottom());
        for (int j = 1; j < ny; ++j) g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * j / ny), r.getX(), r.getRight());
    }

    inline void fillUnder (juce::Graphics& g, const juce::Path& curve, juce::Rectangle<float> r, juce::Colour c, float alpha)
    {
        juce::Path a (curve);
        a.lineTo (r.getRight(), r.getBottom()); a.lineTo (r.getX(), r.getBottom()); a.closeSubPath();
        g.setGradientFill (juce::ColourGradient (c.withAlpha (alpha), 0, r.getY(), c.withAlpha (0.0f), 0, r.getBottom(), false));
        g.fillPath (a);
    }

    //==========================================================================
    // NOISE-REDUCTION : spectre d'entrée (gris) et de sortie nettoyée (bleu néon)
    class NoiseGraph : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        NoiseGraph (T2FMasterMixProcessor& p) : proc (p), inSrc (p.inScope), outSrc (p.scope)
        {
            setTooltip (juce::String::fromUTF8 ("Gris : voix d'origine. Bleu : voix nettoyée."));
            setInterceptsMouseClicks (false, false);
        }
        void update()
        {
            const double sr = proc.getCurrentSampleRate();
            inSrc.compute (tin, 64, 60.0f, 16000.0f, sr, 4.5f);
            outSrc.compute (tout, 64, 60.0f, 16000.0f, sr, 4.5f);
            auto smooth = [] (std::vector<float>& d, const std::vector<float>& s)
            {
                if (d.size() != s.size()) d = s;
                for (size_t i = 0; i < s.size(); ++i) d[i] = s[i] > d[i] ? 0.5f * (d[i] + s[i]) : d[i] + 0.12f * (s[i] - d[i]);
            };
            smooth (sin, tin); smooth (sout, tout);
            repaint();
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            drawGrid (g, r, 4, 4, 0.05f);
            if (sin.empty()) return;
            auto path = [&] (const std::vector<float>& v)
            {
                juce::Path p;
                for (size_t i = 0; i < v.size(); ++i)
                {
                    const float x = r.getX() + r.getWidth() * (float) i / (float) (v.size() - 1);
                    const float y = juce::jmap (juce::jlimit (-90.0f, 0.0f, v[i]), -90.0f, 0.0f, r.getBottom(), r.getY() + 6);
                    if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
                return p;
            };
            auto pin = path (sin), pout = path (sout);
            g.setColour (juce::Colour (0xff8a95ab).withAlpha (0.5f));
            g.strokePath (pin, juce::PathStrokeType (0.9f));
            fillUnder (g, pout, r, col::cyan, 0.5f);
            neonStroke (g, pout, col::blue, 1.4f, 0.9f);
        }
    private:
        T2FMasterMixProcessor& proc;
        SpectrumSource inSrc, outSrc;
        std::vector<float> tin, tout, sin, sout;
    };

    //==========================================================================
    // SPECTRAL DE-ESS : glisser à l'horizontale = fréquence, à la verticale = force
    class DeEssGraph : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        DeEssGraph (T2FMasterMixProcessor& p) : proc (p)
        {
            amount = p.apvts.getParameter (pid::deessAmount);
            freq = p.apvts.getParameter (pid::deessFreq);
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            setTooltip (juce::String::fromUTF8 ("Glisse : gauche/droite = fréquence des sifflantes, haut/bas = force du de-esser"));
        }
        void update (float reductionDb) { red += (reductionDb > red ? 0.6f : 0.15f) * (reductionDb - red); repaint(); }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            drawGrid (g, r, 4, 4, 0.06f);
            const float fx = xForFreq (freq->convertFrom0to1 (freq->getValue()));
            const float depth = amount->getValue();                          // 0..1
            const float y0 = r.getY() + r.getHeight() * 0.3f;
            const float yStatic = y0 + depth * r.getHeight() * 0.38f;
            const float yLive = std::min (r.getBottom() - 4, y0 + (red / 18.0f) * r.getHeight() * 0.6f + depth * 8.0f);
            auto curve = [&] (float yEnd, float shift)
            {
                juce::Path p; p.startNewSubPath (r.getX(), y0);
                const float x0 = fx - 34 + shift;
                p.lineTo (x0, y0);
                p.cubicTo (x0 + 22, y0, x0 + 26, y0 + (yEnd - y0) * 0.2f, x0 + 36, y0 + (yEnd - y0) * 0.6f);
                p.cubicTo (x0 + 44, y0 + (yEnd - y0) * 0.95f, x0 + 52, yEnd, r.getRight(), yEnd);
                return p;
            };
            auto live = curve (yLive, 0.0f);
            fillUnder (g, live, r, col::cyan, 0.35f);
            neonStroke (g, curve (yStatic, 6.0f), col::violet, 1.5f, 0.9f);
            neonStroke (g, live, col::blue, 1.6f, 1.0f);
        }
        void mouseDown (const juce::MouseEvent& e) override { amount->beginChangeGesture(); freq->beginChangeGesture(); mouseDrag (e); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto r = getLocalBounds().toFloat();
            freq->setValueNotifyingHost (freq->convertTo0to1 (freqForX (e.position.x)));
            amount->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (e.position.y - r.getY() - r.getHeight() * 0.2f) / (r.getHeight() * 0.7f)));
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override { amount->endChangeGesture(); freq->endChangeGesture(); }
        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            for (auto* p : { amount, freq }) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
        }
    private:
        float xForFreq (float f) const { const auto r = getLocalBounds().toFloat(); return r.getX() + r.getWidth() * std::log (f / 2000.0f) / std::log (8.0f); }
        float freqForX (float x) const { const auto r = getLocalBounds().toFloat(); return 2000.0f * std::pow (8.0f, (x - r.getX()) / r.getWidth()); }
        T2FMasterMixProcessor& proc;
        juce::RangedAudioParameter *amount, *freq;
        float red = 0.0f;
    };

    //==========================================================================
    // RESONANCE REMOVER : 3 points (graves / médiums / aigus) à glisser
    // + réduction en temps réel (bleu néon)
    class ResonanceGraph : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        ResonanceGraph (T2FMasterMixProcessor& p) : proc (p)
        {
            params[0] = p.apvts.getParameter (pid::resLow);
            params[1] = p.apvts.getParameter (pid::resMid);
            params[2] = p.apvts.getParameter (pid::resHigh);
            setTooltip (juce::String::fromUTF8 ("Glisse les points vers le haut pour enlever plus de résonances (graves, médiums, aigus)"));
        }
        void update()
        {
            const auto& s = proc.spectral();
            for (int b = 0; b < (int) live.size(); ++b)
            {
                const float v = s.resDisplay[(size_t) b].load();
                live[(size_t) b] += (v > live[(size_t) b] ? 0.5f : 0.1f) * (v - live[(size_t) b]);
            }
            repaint();
        }
        juce::Point<float> nodePos (int i) const
        {
            auto r = getLocalBounds().toFloat().reduced (10, 8);
            static constexpr float xs[3] = { 0.27f, 0.5f, 0.73f };
            return { r.getX() + r.getWidth() * xs[i], r.getBottom() - r.getHeight() * params[i]->getValue() };
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            drawGrid (g, r, 5, 4, 0.08f);
            // réduction réelle (miroir vers le bas)
            juce::Path lp;
            for (int b = 0; b < (int) live.size(); ++b)
            {
                const float x = r.getX() + r.getWidth() * (float) b / (float) (live.size() - 1);
                const float y = r.getBottom() - juce::jlimit (0.0f, 1.0f, live[(size_t) b] / 12.0f) * r.getHeight() * 0.6f;
                if (b == 0) lp.startNewSubPath (x, y); else lp.lineTo (x, y);
            }
            fillUnder (g, lp, r, col::violet, 0.22f);
            // courbe passant par les 3 points
            auto p0 = nodePos (0), p1 = nodePos (1), p2 = nodePos (2);
            juce::Path c;
            c.startNewSubPath (r.getX() + 10, r.getBottom() - 4);
            c.cubicTo (r.getX() + 30, r.getBottom() - 4, p0.x - 20, p0.y, p0.x, p0.y);
            c.cubicTo (p0.x + 20, p0.y, p1.x - 20, p1.y, p1.x, p1.y);
            c.cubicTo (p1.x + 20, p1.y, p2.x - 20, p2.y, p2.x, p2.y);
            c.cubicTo (p2.x + 20, p2.y, r.getRight() - 20, p2.y + 10, r.getRight(), p2.y + 12);
            fillUnder (g, c, r, col::cyan, 0.3f);
            neonStroke (g, c, col::blue, 1.6f);
            for (int i = 0; i < 3; ++i)
            {
                const auto p = nodePos (i);
                const auto cc = i == 1 ? col::purple : juce::Colour (0xff2b9fd0);
                neonDot (g, p, 7.0f, cc, drag == i || hover == i ? 1.2f : 0.8f);
                g.setColour (juce::Colours::white); g.drawEllipse (p.x - 7, p.y - 7, 14, 14, 1.5f);
            }
        }
        void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.position); if (h != hover) { hover = h; repaint(); } setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        void mouseDown (const juce::MouseEvent& e) override { drag = hit (e.position); if (drag >= 0) params[drag]->beginChangeGesture(); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (drag < 0) return;
            auto r = getLocalBounds().toFloat().reduced (10, 8);
            params[drag]->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight()));
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override { if (drag >= 0) params[drag]->endChangeGesture(); drag = -1; }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int h = hit (e.position);
            if (h >= 0) { auto* p = params[h]; p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
        }
    private:
        int hit (juce::Point<float> p) const { for (int i = 0; i < 3; ++i) if (nodePos (i).getDistanceFrom (p) < 14.0f) return i; return -1; }
        T2FMasterMixProcessor& proc;
        juce::RangedAudioParameter* params[3] {};
        std::array<float, t2f::dsp::SpectralCleaner::displayBands> live {};
        int drag = -1, hover = -1;
    };

    //==========================================================================
    // EQ dynamique : 3 points fréquence / gain, courbe cible (violet)
    // et courbe réellement appliquée (bleu néon)
    class DynEqGraph : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        DynEqGraph (T2FMasterMixProcessor& p) : proc (p)
        {
            f[0] = p.apvts.getParameter (pid::deq1Freq); g[0] = p.apvts.getParameter (pid::deq1Gain);
            f[1] = p.apvts.getParameter (pid::deq2Freq); g[1] = p.apvts.getParameter (pid::deq2Gain);
            f[2] = p.apvts.getParameter (pid::deq3Freq); g[2] = p.apvts.getParameter (pid::deq3Gain);
            shelf = p.apvts.getRawParameterValue (pid::deq3Shelf);
            setTooltip (juce::String::fromUTF8 ("Glisse les points : gauche/droite = fréquence, haut/bas = gain. Double-clic = remise à zéro."));
        }
        void update() { repaint(); }
        float xFor (float hz) const { auto r = getLocalBounds().toFloat(); return r.getX() + r.getWidth() * std::log (hz / 40.0f) / std::log (500.0f); }
        float hzFor (float x) const { auto r = getLocalBounds().toFloat(); return 40.0f * std::pow (500.0f, (x - r.getX()) / r.getWidth()); }
        float yFor (float db) const { auto r = getLocalBounds().toFloat(); return r.getCentreY() - db / 15.0f * r.getHeight() * 0.5f; }
        juce::Point<float> nodePos (int i) const { return { xFor (f[i]->convertFrom0to1 (f[i]->getValue())), yFor (g[i]->convertFrom0to1 (g[i]->getValue())) }; }

        void paint (juce::Graphics& gr) override
        {
            auto r = getLocalBounds().toFloat();
            drawGrid (gr, r, 10, 4, 0.07f);
            const double sr = std::max (8000.0, proc.getCurrentSampleRate());
            auto curve = [&] (bool applied)
            {
                juce::Path p;
                std::array<t2f::dsp::Biquad, 3> b;
                for (int i = 0; i < 3; ++i)
                {
                    const float hz = f[i]->convertFrom0to1 (f[i]->getValue());
                    const float db = applied ? proc.meters.deqApplied[(size_t) i].load() : g[i]->convertFrom0to1 (g[i]->getValue());
                    if (i == 2 && shelf->load() > 0.5f) b[(size_t) i].highShelf (sr, hz, 0.707, db);
                    else b[(size_t) i].peak (sr, hz, i == 2 ? 0.8 : (i == 0 ? 1.0 : 1.4), db);
                }
                for (int px = 0; px <= (int) r.getWidth(); px += 3)
                {
                    const float x = r.getX() + (float) px;
                    const double hz = hzFor (x);
                    double m = 1.0; for (auto& q : b) m *= q.magnitude (sr, hz);
                    const float y = juce::jlimit (r.getY() + 2, r.getBottom() - 2, yFor ((float) (20.0 * std::log10 (m))));
                    if (px == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
                return p;
            };
            auto target = curve (false), live = curve (true);
            fillUnder (gr, live, r, col::blue, 0.35f);
            neonStroke (gr, target, col::violet, 1.5f, 0.85f);
            neonStroke (gr, live, col::blue, 1.8f, 1.0f);
            for (int i = 0; i < 3; ++i)
            {
                const auto p = nodePos (i);
                const auto c = i == 0 ? col::purple : juce::Colour (0xff2b9fd0);
                neonDot (gr, p, 7.0f, c, drag == i || hover == i ? 1.2f : 0.8f);
                gr.setColour (juce::Colours::white); gr.drawEllipse (p.x - 7, p.y - 7, 14, 14, 1.5f);
            }
            if (drag >= 0 || hover >= 0)
            {
                const int i = drag >= 0 ? drag : hover;
                const auto p = nodePos (i);
                const auto txt = f[i]->getCurrentValueAsText() + "   " + g[i]->getCurrentValueAsText();
                gr.setFont (font (14.0f, W::semibold));
                neonText (gr, txt, { juce::jlimit (r.getX(), r.getRight() - 160, p.x - 80), p.y < r.getCentreY() ? p.y + 12 : p.y - 30, 160, 18 },
                          juce::Justification::centred, col::text, 0.6f);
            }
        }
        void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.position); if (h != hover) { hover = h; repaint(); } setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        void mouseDown (const juce::MouseEvent& e) override { drag = hit (e.position); if (drag >= 0) { f[drag]->beginChangeGesture(); g[drag]->beginChangeGesture(); } }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (drag < 0) return;
            auto r = getLocalBounds().toFloat();
            f[drag]->setValueNotifyingHost (f[drag]->convertTo0to1 (hzFor (juce::jlimit (r.getX(), r.getRight(), e.position.x))));
            const float db = (r.getCentreY() - e.position.y) / (r.getHeight() * 0.5f) * 15.0f;
            g[drag]->setValueNotifyingHost (g[drag]->convertTo0to1 (juce::jlimit (-12.0f, 12.0f, db)));
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override { if (drag >= 0) { f[drag]->endChangeGesture(); g[drag]->endChangeGesture(); } drag = -1; }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int h = hit (e.position);
            if (h >= 0) { auto* p = g[h]; p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (0.0f)); p->endChangeGesture(); }
        }
    private:
        int hit (juce::Point<float> p) const { for (int i = 0; i < 3; ++i) if (nodePos (i).getDistanceFrom (p) < 14.0f) return i; return -1; }
        T2FMasterMixProcessor& proc;
        juce::RangedAudioParameter* f[3] {};
        juce::RangedAudioParameter* g[3] {};
        std::atomic<float>* shelf = nullptr;
        int drag = -1, hover = -1;
    };

    //==========================================================================
    // Visualiseur 3D : cascade des derniers spectres en perspective, en néon
    class Spectrum3D : public juce::Component
    {
    public:
        static constexpr int rows = 14, pts = 90;
        Spectrum3D (T2FMasterMixProcessor& p) : proc (p), src (p.scope)
        {
            for (auto& r : hist) r.assign ((size_t) pts, -100.0f);
            setInterceptsMouseClicks (false, false);
        }
        void update()
        {
            src.compute (cur, pts, 70.0f, 16000.0f, proc.getCurrentSampleRate(), 3.5f);
            for (int i = 0; i < pts; ++i)
            {
                float& s = smooth[(size_t) i];
                const float v = cur[(size_t) i];
                s = v > s ? s + 0.7f * (v - s) : s + 0.25f * (v - s);
            }
            if (++frame % 3 == 0)
            {
                // décale l'historique : la ligne 0 est la plus ancienne (au fond)
                for (int r = 0; r < rows - 1; ++r) hist[(size_t) r] = hist[(size_t) r + 1];
                hist[rows - 1].assign (smooth.begin(), smooth.end());
            }
            else hist[rows - 1].assign (smooth.begin(), smooth.end());
            repaint();
        }
        void paint (juce::Graphics& g) override
        {
            const float W = (float) getWidth(), H = (float) getHeight();
            const float sx = W / 772.0f, sy = H / 360.0f;
            const float BX0 = 60 * sx, BX1 = 712 * sx, BY = 268 * sy, TOP = 10 * sy, FY = 350 * sy;

            // mur du fond et sol en perspective (néon discret)
            juce::Path grid;
            for (int i = 0; i <= 16; ++i) { const float x = BX0 + (BX1 - BX0) * i / 16.0f; grid.startNewSubPath (x, TOP); grid.lineTo (x, BY); grid.lineTo (W * i / 16.0f, FY); }
            for (int j = 0; j <= 9; ++j) { const float y = TOP + (BY - TOP) * j / 9.0f; grid.startNewSubPath (BX0, y); grid.lineTo (BX1, y); }
            for (int j = 1; j <= 5; ++j) { const float t = j / 5.0f, y = BY + (FY - BY) * t; grid.startNewSubPath (BX0 * (1 - t), y); grid.lineTo (BX1 + (W - BX1) * t, y); }
            g.setColour (juce::Colour (0xff5f86d8).withAlpha (0.06f)); g.strokePath (grid, juce::PathStrokeType (4.0f));
            g.setColour (juce::Colour (0xff5f86d8).withAlpha (0.22f)); g.strokePath (grid, juce::PathStrokeType (1.0f));

            juce::ColourGradient grad (juce::Colour (0xffff4fd8), 0, 0, juce::Colour (0xff5ff0ff), W, 0, false);
            grad.addColour (0.45, juce::Colour (0xffa66bff));
            grad.addColour (0.75, juce::Colour (0xff4fb8ff));

            for (int r = 0; r < rows; ++r)
            {
                const float t = (float) r / (rows - 1);
                const float base = BY - 20 * sy + (FY - BY - 10 * sy) * t;
                const float xl = BX0 * (1 - t) + 20 * sx * t + 10 * sx, xr = BX1 + (W - BX1) * t - 20 * sx;
                const float scale = (0.55f + 0.45f * (1.0f - t)) * sy;
                juce::Path line;
                const auto& h = hist[(size_t) r];
                for (int i = 0; i < pts; ++i)
                {
                    const float x = xl + (xr - xl) * (float) i / (pts - 1);
                    const float hgt = juce::jlimit (0.0f, 230.0f, (h[(size_t) i] + 80.0f) * 2.6f) * scale;
                    if (i == 0) line.startNewSubPath (x, base - hgt); else line.lineTo (x, base - hgt);
                }
                juce::Path fill (line);
                fill.lineTo (xr, base); fill.lineTo (xl, base); fill.closeSubPath();
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc25cff).withAlpha (0.12f + 0.22f * t), 0, base - 120 * sy,
                                                         juce::Colour (0xff1b1f2a).withAlpha (0.1f), 0, base, false));
                g.fillPath (fill);
                // néon : moins de halo au fond, plus au premier plan
                const float k = 0.45f + 0.55f * t;
                for (auto hw : { 8.0f, 4.0f })
                {
                    auto gg = grad; for (int i = 0; i < gg.getNumColours(); ++i) gg.setColour (i, gg.getColour (i).withAlpha (0.09f * k));
                    g.setGradientFill (gg); g.strokePath (line, juce::PathStrokeType (hw + 1.2f * t, juce::PathStrokeType::curved));
                }
                auto core = grad; for (int i = 0; i < core.getNumColours(); ++i) core.setColour (i, core.getColour (i).interpolatedWith (juce::Colours::white, 0.25f).withAlpha (k));
                g.setGradientFill (core); g.strokePath (line, juce::PathStrokeType (1.0f + 1.2f * t, juce::PathStrokeType::curved));
            }
        }
    private:
        T2FMasterMixProcessor& proc;
        SpectrumSource src;
        std::array<std::vector<float>, rows> hist;
        std::vector<float> cur;
        std::array<float, pts> smooth {};
        int frame = 0;
    };

    //==========================================================================
    // Jauge PURITY
    class PurityRing : public juce::Component
    {
    public:
        PurityRing() { setInterceptsMouseClicks (false, false); }
        void setValue (float v) { if (std::abs (v - value) > 0.05f) { value = v; repaint(); } }
        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat();
            const float s = b.getWidth() / 270.0f;
            const auto c = b.getCentre();
            g.setColour (juce::Colour (0xff1a1e27)); g.fillEllipse (c.x - 128 * s, c.y - 128 * s, 256 * s, 256 * s);
            g.setColour (juce::Colours::white.withAlpha (0.08f)); g.drawEllipse (c.x - 128 * s, c.y - 128 * s, 256 * s, 256 * s, 1.0f);
            const float R = 118 * s;
            const float a0 = juce::MathConstants<float>::pi * 1.2f, a1 = juce::MathConstants<float>::pi * 2.8f;
            juce::Path track; track.addCentredArc (c.x, c.y, R, R, 0, a0, a1, true);
            g.setColour (juce::Colour (0xff2b313c)); g.strokePath (track, juce::PathStrokeType (16 * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const float av = a0 + (a1 - a0) * juce::jlimit (0.0f, 1.0f, value / 100.0f);
            juce::Path arc; arc.addCentredArc (c.x, c.y, R, R, 0, a0, av, true);
            juce::ColourGradient gr (juce::Colour (0xff3fd0ff), c.x - R, c.y + R, juce::Colour (0xffff5fb8), c.x + R, c.y, false);
            gr.addColour (0.5, juce::Colour (0xff9f7bff));
            neonStroke (g, arc, gr, 14 * s, 1.0f);
            // disque intérieur
            juce::ColourGradient in (juce::Colour (0xff2c3444), c.x, c.y - 40 * s, juce::Colour (0xff151922), c.x, c.y + 88 * s, true);
            g.setGradientFill (in); g.fillEllipse (c.x - 88 * s, c.y - 88 * s, 176 * s, 176 * s);
            juce::Path ring; ring.addEllipse (c.x - 88 * s, c.y - 88 * s, 176 * s, 176 * s);
            neonStroke (g, ring, juce::Colour (0xff4fb8ff), 2.0f * s, 0.8f);
            g.setColour (col::text); g.setFont (font (36 * s, W::semibold));
            g.drawText (L ("PURITY"), juce::Rectangle<float> (c.x - 90 * s, c.y - 32 * s, 180 * s, 40 * s), juce::Justification::centred);
            g.setFont (font (28 * s, W::medium));
            neonText (g, juce::String (juce::roundToInt (value)) + "%", { c.x - 90 * s, c.y + 12 * s, 180 * s, 34 * s }, juce::Justification::centred, col::cyan);
        }
    private:
        float value = 0.0f;
    };

    //==========================================================================
    // Pavé DIMENSION : X = taille de la réverbération, Y = quantité de delay
    class XYPad : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        XYPad (APVTS& s) : x (s.getParameter (pid::spaceSize)), y (s.getParameter (pid::spaceDelay))
        {
            setMouseCursor (juce::MouseCursor::CrosshairCursor);
            setTooltip (juce::String::fromUTF8 ("Glisse le point : gauche/droite = taille de la pièce, haut/bas = quantité de delay"));
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1f2a38), r.getCentreX(), r.getCentreY(), juce::Colour (0xff131720), r.getRight(), r.getBottom(), true));
            g.fillRoundedRectangle (r, 8.0f);
            g.setColour (col::label); g.setFont (font (14.0f, W::medium));
            g.drawText (L ("DIMENSION"), r.withHeight (30), juce::Justification::centred);
            const auto p = pos();
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawVerticalLine ((int) p.x, r.getY() + 30, r.getBottom()); g.drawHorizontalLine ((int) p.y, r.getX(), r.getRight());
            juce::ColourGradient halo (col::cyan.withAlpha (0.4f), p.x, p.y, col::cyan.withAlpha (0.0f), p.x + 34, p.y, true);
            g.setGradientFill (halo); g.fillEllipse (p.x - 34, p.y - 34, 68, 68);
            juce::Path cross; cross.startNewSubPath (p.x, p.y - 18); cross.lineTo (p.x, p.y + 18); cross.startNewSubPath (p.x - 18, p.y); cross.lineTo (p.x + 18, p.y);
            neonStroke (g, cross, col::cyan, 1.0f, 0.6f);
            juce::Path ring; ring.addEllipse (p.x - 12, p.y - 12, 24, 24);
            neonStroke (g, ring, juce::Colour (0xff7a6bff), 1.5f, 0.9f);
            neonDot (g, p, 6.5f, col::cyan, 1.0f);
            g.setColour (juce::Colour (0xffe8fbff)); g.fillEllipse (p.x - 2.5f, p.y - 2.5f, 5, 5);
        }
        void mouseDown (const juce::MouseEvent& e) override { x->beginChangeGesture(); y->beginChangeGesture(); mouseDrag (e); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto r = area();
            x->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (e.position.x - r.getX()) / r.getWidth()));
            y->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight()));
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override { x->endChangeGesture(); y->endChangeGesture(); }
        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            for (auto* p : { x, y }) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
        }
    private:
        juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (14).withTrimmedTop (22); }
        juce::Point<float> pos() const { auto r = area(); return { r.getX() + r.getWidth() * x->getValue(), r.getBottom() - r.getHeight() * y->getValue() }; }
        juce::RangedAudioParameter *x, *y;
    };

    //==========================================================================
    // Lampes : glisser verticalement règle la saturation (elles s'allument)
    class TubesControl : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        TubesControl (APVTS& s, juce::Image img) : tubes (std::move (img)), drive (s.getParameter (pid::satDrive))
        {
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
            setTooltip (juce::String::fromUTF8 ("Glisse vers le haut sur les lampes pour plus de saturation"));
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            const float v = drive->getValue();
            const float h = r.getHeight() - 22, w = h * (float) tubes.getWidth() / (float) tubes.getHeight();
            auto ir = juce::Rectangle<float> (r.getCentreX() - w * 0.5f, r.getY(), w, h);
            juce::ColourGradient glow (juce::Colour (0xffff8c28).withAlpha (0.15f + 0.5f * v), ir.getCentreX(), ir.getCentreY(),
                                       juce::Colour (0xffff8c28).withAlpha (0.0f), ir.getRight() + 10, ir.getCentreY(), true);
            g.setGradientFill (glow); g.fillEllipse (ir.expanded (14, 6));
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (tubes, ir);
            if (v > 0.01f)
            {
                g.setColour (juce::Colour (0xffffa040).withAlpha (0.12f + 0.25f * v));
                g.fillEllipse (ir.getX() + w * 0.12f, ir.getY() + h * 0.3f, w * 0.3f, h * 0.35f);
                g.fillEllipse (ir.getX() + w * 0.58f, ir.getY() + h * 0.3f, w * 0.3f, h * 0.35f);
            }
            g.setFont (font (13.0f, W::semibold));
            const auto txt = L ("DRIVE") + " " + juce::String (juce::roundToInt (v * 100.0f)) + "%";
            neonText (g, txt, r.removeFromBottom (18), juce::Justification::centred, col::orange, dragging ? 1.0f : 0.6f);
        }
        void mouseDown (const juce::MouseEvent&) override { dragging = true; start = drive->getValue(); drive->beginChangeGesture(); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            drive->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, start - (float) e.getDistanceFromDragStartY() / 200.0f));
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override { dragging = false; drive->endChangeGesture(); repaint(); }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
        {
            drive->beginChangeGesture();
            drive->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, drive->getValue() + w.deltaY * 0.1f));
            drive->endChangeGesture(); repaint();
        }
        void mouseDoubleClick (const juce::MouseEvent&) override { drive->beginChangeGesture(); drive->setValueNotifyingHost (drive->getDefaultValue()); drive->endChangeGesture(); }
    private:
        juce::Image tubes;
        juce::RangedAudioParameter* drive;
        float start = 0; bool dragging = false;
    };

    //==========================================================================
    // Barre segmentée (vumètres de l'en-tête et LUFS)
    class SegmentBar : public juce::Component
    {
    public:
        float minDb = -48.0f, maxDb = 0.0f, value = -100.0f, peak = -100.0f;
        bool border = false;
        SegmentBar() { setInterceptsMouseClicks (false, false); }
        void setDb (float db)
        {
            value = db > value ? db : std::max (db, value - 0.8f);
            peak = std::max (peak - 0.3f, value);
            repaint();
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            if (border) { g.setColour (juce::Colours::white.withAlpha (0.14f)); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f); r = r.reduced (2); }
            const int segs = (int) (r.getWidth() / 5.0f);
            const float sw = r.getWidth() / segs;
            const float lit = juce::jlimit (0.0f, 1.0f, (value - minDb) / (maxDb - minDb));
            const float pk = juce::jlimit (0.0f, 1.0f, (peak - minDb) / (maxDb - minDb));
            for (int i = 0; i < segs; ++i)
            {
                const float t = (float) i / segs;
                juce::Colour c = t < 0.6f ? juce::Colour (0xff39c6ff) : t < 0.66f ? juce::Colour (0xff36e0c0)
                               : t < 0.74f ? juce::Colour (0xffffd23f) : juce::Colour (0xffff8a3d);
                auto seg = juce::Rectangle<float> (r.getX() + i * sw, r.getY(), sw - 2.0f, r.getHeight());
                const bool on = t < lit || std::abs (t - pk) < 0.5f / segs;
                if (on)
                {
                    g.setColour (c.withAlpha (0.25f)); g.fillRect (seg.expanded (1.5f, 2.5f));
                    g.setColour (c); g.fillRect (seg);
                }
                else { g.setColour (juce::Colour (0xff3a3f49)); g.fillRect (seg); }
            }
        }
    };

    // Vumètre vertical (GAIN du compresseur)
    class VMeter : public juce::Component
    {
    public:
        VMeter() { setInterceptsMouseClicks (false, false); }
        void setDb (float db) { value = db > value ? db : std::max (db, value - 0.8f); repaint(); }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (juce::Colour (0xff10131a)); g.fillRoundedRectangle (r, 3.0f);
            g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
            const float t = juce::jlimit (0.0f, 1.0f, (value + 48.0f) / 48.0f);
            auto f = r.reduced (1.5f); f = f.removeFromBottom (f.getHeight() * t);
            juce::ColourGradient gr (col::blue, 0, r.getBottom(), col::pink, 0, r.getY(), false); gr.addColour (0.75, col::purple);
            g.setColour (col::purple.withAlpha (0.25f)); g.fillRoundedRectangle (f.expanded (3, 2), 3.0f);
            g.setGradientFill (gr); g.fillRoundedRectangle (f, 2.0f);
        }
    private:
        float value = -100.0f;
    };

    // Barre horizontale de niveau (entrée du compresseur) avec réduction de gain
    class HLevelBar : public juce::Component
    {
    public:
        HLevelBar() { setInterceptsMouseClicks (false, false); }
        void set (float levelDb, float grDb)
        {
            level = levelDb > level ? levelDb : std::max (levelDb, level - 0.8f);
            gr = grDb > gr ? grDb : gr + 0.2f * (grDb - gr);
            repaint();
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (juce::Colour (0xff141821)); g.fillRoundedRectangle (r, 4.0f);
            g.setColour (juce::Colours::white.withAlpha (0.14f)); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
            const float t = juce::jlimit (0.0f, 1.0f, (level + 60.0f) / 74.0f);
            auto f = r.reduced (1.0f).withWidth ((r.getWidth() - 2) * t);
            juce::ColourGradient gc (col::blue, f.getX(), 0, col::purple, r.getRight(), 0, false); gc.addColour (0.85, col::pink);
            g.setColour (col::blue.withAlpha (0.25f)); g.fillRoundedRectangle (f.expanded (2, 3), 4.0f);
            g.setGradientFill (gc); g.fillRoundedRectangle (f, 3.0f);
            // réduction de gain : trait rose qui part de la crête
            if (gr > 0.1f)
            {
                const float w = (r.getWidth() - 2) * juce::jlimit (0.0f, 1.0f, gr / 74.0f);
                auto gb = juce::Rectangle<float> (f.getRight() - w, r.getY() + 2, w, r.getHeight() - 4);
                g.setColour (col::pink.withAlpha (0.85f)); g.fillRect (gb);
            }
        }
    private:
        float level = -100.0f, gr = 0.0f;
    };
}
