#include "PluginEditor.h"

using namespace t2f::ui;

namespace
{
    enum KnobKind { kBig = 0, kSmall = 1, kGold = 2 };   // (« small » est une macro sous Windows)

    juce::Image knobImage (int kind)
    {
        if (kind == kGold) return image (BinaryData::knob_gold_png, BinaryData::knob_gold_pngSize);
        if (kind == kSmall) return image (BinaryData::knob_small_png, BinaryData::knob_small_pngSize);
        return image (BinaryData::knob_silver_png, BinaryData::knob_silver_pngSize);
    }

    juce::Image sliderThumb() { return image (BinaryData::slider_png, BinaryData::slider_pngSize); }
}

//==============================================================================
T2FMasterMixEditor::T2FMasterMixEditor (T2FMasterMixProcessor& pr)
    : AudioProcessorEditor (&pr), proc (pr),
      noiseGraph (pr), deessGraph (pr), resGraph (pr), dynEqGraph (pr), spectrum3D (pr),
      xyPad (pr.apvts), tubes (pr.apvts, image (BinaryData::tubes_png, BinaryData::tubes_pngSize)),
      declickToggle (pr.apvts, pid::declickOn, image (BinaryData::toggle_on_png, BinaryData::toggle_on_pngSize),
                     image (BinaryData::toggle_off_png, BinaryData::toggle_off_pngSize)),
      profileGroup (pr.apvts, pid::voiceProfile, ChoiceGroup::Style::pills, 2),
      satGroup (pr.apvts, pid::satMode, ChoiceGroup::Style::radios, 1),
      heavyCheck (pr.apvts, pid::heavyCleanse, "HEAVY CLEANSE"),
      harmonicCheck (pr.apvts, pid::harmonicRec, "HARMONIC RECOVERY"),
      liveCheck (pr.apvts, pid::liveMonitor, "LIVE MONITOR", NeonCheck::Style::monitor),
      autoGainCheck (pr.apvts, pid::autoGain, "AUTO-GAIN", NeonCheck::Style::radio),
      voicesSlider (pr.apvts, pid::dblVoices, sliderThumb()),
      spreadSlider (pr.apvts, pid::dblSpread, sliderThumb()),
      compAmountSlider (pr.apvts, pid::compAmount, sliderThumb()),
      ceilingSlider (pr.apvts, pid::limCeiling, sliderThumb()),
      loudnessSlider (pr.apvts, pid::limDrive, sliderThumb())
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);

    addAndMakeVisible (root);
    root.addAndMakeVisible (background);

    // ---- potards (positions de la maquette : centre x, y et diamètre)
    knobSpecs = {
        { pid::dnAmount,    113, 360,  96, "ACTIVE REDUCTION", kBig,   20, 14, false },
        { pid::drvAmount,   113, 578,  90, "ROOM ECHO",        kBig,   20, 14, false },
        { pid::drvDamp,     217, 586,  46, "DAMPENING",        kSmall, 14, 14, false },
        { pid::declickSens, 395, 578,  46, "SENS.",            kSmall, 14, 14, false },
        { pid::plosiveSens, 467, 578,  46, "SENS.",            kSmall, 14, 14, false },
        { pid::clarity,     396, 752, 118, "CLARITY",          kBig,   24, 19, false },
        { pid::tuneAmount, 1489, 360,  90, "AUTO-PITCH",       kBig,   16, 14, false },
        { pid::formant,    1597, 334,  48, "",                 kSmall, 14, 14, true  },
        { pid::reverbMix,  1482, 584,  50, "LUSH REVERB",      kSmall, 16, 14, false },
        { pid::spaceWidth, 1827, 584,  50, "SPACE WIDTH",      kSmall, 16, 14, false },
        { pid::dblDetune,  1648, 810,  46, "DETUNE",           kSmall, 14, 14, false },
        { pid::air,        1805, 790,  80, "HIGH",             kGold, 18, 14, false },
        { pid::compRatio,   255, 1084, 46, "RATIO",            kSmall, 10, 14, false },
        { pid::compAttack,  357, 1084, 46, "ATTACK",           kSmall, 10, 14, false },
        { pid::compRelease, 460, 1084, 46, "RELEASE",          kSmall, 10, 14, false },
        { pid::limRelease, 1563, 1024, 48, "RELEASE",          kSmall, 10, 14, false },
    };
    for (auto& k : knobSpecs)
    {
        auto* kn = knobs.add (new ImageKnob (pr.apvts, k.id, knobImage (k.kind), k.kind == kGold ? ImageKnob::Ring::gold : ImageKnob::Ring::neon, k.bipolar));
        kn->onGestureStart = [this] { proc.undo.beginNewTransaction(); };
        root.addAndMakeVisible (kn);
    }

    for (juce::Component* c : std::initializer_list<juce::Component*> {
            &noiseGraph, &deessGraph, &resGraph, &dynEqGraph, &spectrum3D, &purity, &xyPad, &tubes, &declickToggle,
            &profileGroup, &satGroup, &heavyCheck, &harmonicCheck, &liveCheck, &autoGainCheck,
            &voicesSlider, &spreadSlider, &compAmountSlider, &ceilingSlider, &loudnessSlider,
            &inMeter, &outMeter, &lufsShort, &lufsMomentary, &gainL, &gainR, &compBar,
            &prevBtn, &nextBtn, &aBtn, &bBtn, &undoBtn, &redoBtn, &bypassBtn, &assistBtn, &presetBtn, &scaleBtn,
            &voicesBtn, &dynBtn, &shelfBtn, &settingsBtn, &osBtn })
        root.addAndMakeVisible (c);
    root.addAndMakeVisible (overlay);
    root.addAndMakeVisible (licenseBtn);
    licenseBtn.flat = true;
    licenseBtn.onClick = [this] { licensePanel.open(); };
    licenseBtn.setTooltip (juce::String::fromUTF8 ("Licence : activer T2F MASTER MIX"));
    root.addAndMakeVisible (aiBtn);
    aiBtn.accent = col::pink;
    aiBtn.onClick = [this] { if (aiPanel.isVisible()) aiPanel.setVisible (false); else openAiPanel(); };
    aiBtn.setTooltip (juce::String::fromUTF8 ("AI FX : backverb, reverse, échos et stutter placés automatiquement"));
    root.addChildComponent (aiPanel);
    root.addChildComponent (licensePanel);
    updateLicenseButton();

    for (auto* s : { &voicesSlider, &spreadSlider, &compAmountSlider, &ceilingSlider, &loudnessSlider })
        s->onGestureStart = [this] { proc.undo.beginNewTransaction(); };

    satGroup.labels = { "Tube", "Tape", "Warmth" };
    satGroup.rowGap = 20.0f;
    heavyCheck.setTooltip (juce::String::fromUTF8 ("Débruitage et de-reverb renforcés pour les prises très bruitées"));
    harmonicCheck.setTooltip (juce::String::fromUTF8 ("Recrée les harmoniques aiguës perdues pendant le nettoyage"));
    liveCheck.setTooltip (juce::String::fromUTF8 ("Mode enregistrement : latence très faible (débruitage, de-reverb et auto-tune désactivés)"));
    autoGainCheck.setTooltip (juce::String::fromUTF8 ("Garde le même volume perçu qu'à l'entrée, quels que soient les réglages"));
    tubes.setTooltip (juce::String::fromUTF8 ("Glisse vers le haut sur les lampes pour plus de saturation"));

    // ---- en-tête
    auto arrow = [] (bool right) { return [right] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::Path p; const auto c = r.getCentre();
        if (right) { p.startNewSubPath (c.x - 3, c.y - 6); p.lineTo (c.x + 3, c.y); p.lineTo (c.x - 3, c.y + 6); }
        else       { p.startNewSubPath (c.x + 3, c.y - 6); p.lineTo (c.x - 3, c.y); p.lineTo (c.x + 3, c.y + 6); }
        g.setColour (juce::Colour (0xffc8cedb)); g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }; };
    prevBtn.drawContent = arrow (false); nextBtn.drawContent = arrow (true);
    prevBtn.onClick = [this] { proc.loadPreset ((proc.currentPreset - 1 + proc.getNumPrograms()) % proc.getNumPrograms()); };
    nextBtn.onClick = [this] { proc.loadPreset ((proc.currentPreset + 1) % proc.getNumPrograms()); };
    prevBtn.setTooltip (juce::String::fromUTF8 ("Preset précédent")); nextBtn.setTooltip ("Preset suivant");

    aBtn.onClick = [this] { proc.selectAB (0); };
    bBtn.onClick = [this] { proc.selectAB (1); };
    aBtn.setTooltip (juce::String::fromUTF8 ("Réglage A (compare deux réglages)"));
    bBtn.setTooltip (juce::String::fromUTF8 ("Réglage B (compare deux réglages)"));

    auto undoIcon = [] (bool redo) { return [redo] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const auto c = r.getCentre();
        juce::Path p;
        const float s = redo ? 1.0f : -1.0f;
        p.startNewSubPath (c.x + 7 * s, c.y + 5); p.lineTo (c.x - 2 * s, c.y + 5);
        p.cubicTo (c.x - 8 * s, c.y + 5, c.x - 8 * s, c.y - 5, c.x - 2 * s, c.y - 5); p.lineTo (c.x + 6 * s, c.y - 5);
        p.startNewSubPath (c.x + 3 * s, c.y - 9); p.lineTo (c.x + 7 * s, c.y - 5); p.lineTo (c.x + 3 * s, c.y - 1);
        g.setColour (juce::Colour (0xffc8cedb)); g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }; };
    undoBtn.drawContent = undoIcon (false); redoBtn.drawContent = undoIcon (true);
    undoBtn.onClick = [this] { proc.undo.undo(); };
    redoBtn.onClick = [this] { proc.undo.redo(); };
    undoBtn.setTooltip ("Annuler"); redoBtn.setTooltip (juce::String::fromUTF8 ("Rétablir"));

    bypassBtn.setClickingTogglesState (true);
    bypassBtn.accent = col::cyan;
    bypassAttach = std::make_unique<juce::ButtonParameterAttachment> (*pr.apvts.getParameter (pid::bypass), bypassBtn, &pr.undo);
    bypassBtn.setTooltip (juce::String::fromUTF8 ("Écoute le son d'origine (même latence, sans décalage)"));

    assistBtn.accent = col::orange;
    assistBtn.lit = true;
    assistBtn.drawContent = [this] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        if (proc.isAssistRunning())
        {
            auto fill = r.reduced (2).withWidth ((r.getWidth() - 4) * proc.assistProgress());
            g.setColour (col::orange.withAlpha (0.25f)); g.fillRoundedRectangle (fill, 5.0f);
        }
        const auto c = juce::Point<float> (r.getX() + 22, r.getCentreY());
        juce::Path chip;
        chip.addRoundedRectangle (c.x - 5, c.y - 5, 10, 10, 2.0f);
        for (int i = -1; i <= 1; i += 2)
        {
            chip.startNewSubPath (c.x - 2.5f * i, c.y - 8); chip.lineTo (c.x - 2.5f * i, c.y - 5);
            chip.startNewSubPath (c.x - 2.5f * i, c.y + 5); chip.lineTo (c.x - 2.5f * i, c.y + 8);
            chip.startNewSubPath (c.x - 8, c.y - 2.5f * i); chip.lineTo (c.x - 5, c.y - 2.5f * i);
            chip.startNewSubPath (c.x + 5, c.y - 2.5f * i); chip.lineTo (c.x + 8, c.y - 2.5f * i);
        }
        neonStroke (g, chip, col::orange, 1.3f, 0.8f);
        g.setFont (font (15.0f, W::semibold));
        neonText (g, proc.isAssistRunning() ? juce::String::fromUTF8 ("ÉCOUTE…") : juce::String ("AI ASSIST"),
                  r.withTrimmedLeft (34), juce::Justification::centredLeft, juce::Colour (0xffffb357));
    };
    assistBtn.onClick = [this] { proc.startAssist(); toast = juce::String::fromUTF8 ("AI Assist écoute ta voix pendant 6 secondes : lance la lecture."); toastUntil = proc.clock() + 7000; };
    assistBtn.setTooltip (juce::String::fromUTF8 ("Écoute ta voix 6 secondes puis règle tous les modules automatiquement"));

    presetBtn.drawContent = [this] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (r, 7.0f);
        g.setColour (juce::Colours::white.withAlpha (0.16f)); g.drawRoundedRectangle (r, 7.0f, 1.0f);
        g.setColour (col::text); g.setFont (font (19.0f, W::medium));
        g.drawText ("[" + proc.getProgramName (proc.currentPreset) + "]", r.reduced (14, 0), juce::Justification::centredLeft);
        juce::Path p; const float x = r.getRight() - 20, y = r.getCentreY();
        p.startNewSubPath (x - 3, y - 6); p.lineTo (x + 3, y); p.lineTo (x - 3, y + 6);
        g.setColour (juce::Colour (0xffc8cedb)); g.strokePath (p, juce::PathStrokeType (1.6f));
    };
    presetBtn.onClick = [this] { showPresetMenu(); };
    presetBtn.setTooltip ("Choisir un preset");

    scaleBtn.drawContent = [this] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (r, 6.0f);
        const int idx = (int) proc.apvts.getRawParameterValue (pid::tuneScale)->load();
        const bool on = idx > 0;
        if (on) neonBox (g, r, 6.0f, col::cyan, 0.7f);
        else { g.setColour (juce::Colours::white.withAlpha (0.16f)); g.drawRoundedRectangle (r, 6.0f, 1.0f); }
        g.setColour (on ? col::cyan : juce::Colour (0xffc8cedb)); g.setFont (font (13.0f, W::semibold));
        g.drawText (idx == 1 ? juce::String ("CHROM") : on ? t2f::scaleNames()[idx] : juce::String ("SCALE"), r.withTrimmedRight (12), juce::Justification::centred);
        juce::Path p; const float x = r.getRight() - 10, y = r.getCentreY();
        p.startNewSubPath (x - 3, y - 2); p.lineTo (x, y - 5); p.lineTo (x + 3, y - 2);
        p.startNewSubPath (x - 3, y + 2); p.lineTo (x, y + 5); p.lineTo (x + 3, y + 2);
        g.strokePath (p, juce::PathStrokeType (1.2f));
    };
    scaleBtn.onClick = [this]
    {
        juce::PopupMenu m;
        const auto names = t2f::scaleNames();
        const int cur = (int) proc.apvts.getRawParameterValue (pid::tuneScale)->load();
        m.addSectionHeader ("AUTO-PITCH");
        m.addItem (1, juce::String::fromUTF8 ("OFF (pas de correction)"), true, cur == 0);
        m.addItem (2, juce::String::fromUTF8 ("CHROMATIQUE (toutes les notes)"), true, cur == 1);
        juce::PopupMenu maj, min;
        for (int i = 2; i < 14; ++i) maj.addItem (i + 1, names[i], true, cur == i);
        for (int i = 14; i < 26; ++i) min.addItem (i + 1, names[i], true, cur == i);
        m.addSubMenu ("Gammes majeures", maj); m.addSubMenu ("Gammes mineures", min);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&scaleBtn), [this] (int r)
        {
            if (r <= 0) return;
            proc.undo.beginNewTransaction();
            auto* prm = proc.apvts.getParameter (pid::tuneScale);
            prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (r - 1))); prm->endChangeGesture();
            scaleBtn.repaint();
        });
    };
    scaleBtn.setTooltip (juce::String::fromUTF8 ("Gamme de l'auto-tune (OFF = désactivé)"));

    voicesBtn.drawContent = [this] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (r, 6.0f);
        const int v = juce::roundToInt (proc.apvts.getRawParameterValue (pid::dblVoices)->load());
        if (v > 0) neonBox (g, r, 6.0f, col::cyan, 0.7f);
        else { g.setColour (juce::Colours::white.withAlpha (0.16f)); g.drawRoundedRectangle (r, 6.0f, 1.0f); }
        g.setColour (v > 0 ? col::cyan : juce::Colour (0xffc8cedb)); g.setFont (font (14.0f, W::medium));
        g.drawText (v == 0 ? juce::String ("VOICES") : juce::String (v) + (v > 1 ? " VOICES" : " VOICE"), r, juce::Justification::centred);
    };
    voicesBtn.onClick = [this]
    {
        auto* prm = proc.apvts.getParameter (pid::dblVoices);
        const int v = (juce::roundToInt (prm->convertFrom0to1 (prm->getValue())) + 1) % 5;
        proc.undo.beginNewTransaction();
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v)); prm->endChangeGesture();
    };
    voicesBtn.setTooltip (juce::String::fromUTF8 ("Nombre de voix du doubler (clic pour changer)"));

    auto waveIcon = [] (bool shelf) { return [shelf] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const auto c = r.getCentre(); juce::Path p;
        if (! shelf) { p.startNewSubPath (c.x - 11, c.y); p.cubicTo (c.x - 7, c.y - 8, c.x - 3, c.y - 8, c.x, c.y); p.cubicTo (c.x + 3, c.y + 8, c.x + 7, c.y + 8, c.x + 11, c.y); }
        else { p.startNewSubPath (c.x - 11, c.y + 5); p.cubicTo (c.x - 4, c.y + 5, c.x - 2, c.y - 5, c.x + 3, c.y - 5); p.lineTo (c.x + 11, c.y - 5); }
        g.setColour (juce::Colour (0xffc8cedb)); g.strokePath (p, juce::PathStrokeType (1.6f));
    }; };
    dynBtn.drawContent = waveIcon (false); shelfBtn.drawContent = waveIcon (true);
    dynBtn.setClickingTogglesState (true); shelfBtn.setClickingTogglesState (true);
    dynAttach = std::make_unique<juce::ButtonParameterAttachment> (*pr.apvts.getParameter (pid::deqDynamic), dynBtn, &pr.undo);
    shelfAttach = std::make_unique<juce::ButtonParameterAttachment> (*pr.apvts.getParameter (pid::deq3Shelf), shelfBtn, &pr.undo);
    dynBtn.setTooltip (juce::String::fromUTF8 ("Mode dynamique : l'EQ n'agit que quand c'est nécessaire"));
    shelfBtn.setTooltip (juce::String::fromUTF8 ("Bande d'air en plateau (sinon en cloche)"));

    settingsBtn.drawContent = [] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const auto c = r.getCentre(); juce::Path p;
        for (int i = 0; i < 8; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * i / 8.0f;
            p.addRectangle (-2.6f, -13.0f, 5.2f, 6.0f); p.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::twoPi / 8.0f));
            juce::ignoreUnused (a);
        }
        p.addEllipse (-9.0f, -9.0f, 18.0f, 18.0f);
        p.setUsingNonZeroWinding (true);
        p.applyTransform (juce::AffineTransform::translation (c.x, c.y));
        g.setColour (col::label); g.fillPath (p);
        g.setColour (juce::Colour (0xff22262e)); g.fillEllipse (c.x - 4, c.y - 4, 8, 8);
    };
    settingsBtn.onClick = [this] { showSettingsMenu(); };
    settingsBtn.setTooltip (juce::String::fromUTF8 ("Réglages : qualité, taille de l'interface"));

    osBtn.drawContent = [this] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const int os = (int) proc.apvts.getRawParameterValue (pid::oversampling)->load();
        g.setFont (font (17.0f, W::medium)); g.setColour (juce::Colour (0xffc8cedb));
        g.drawText (juce::String::fromUTF8 ("⇄  OVERSAMPLING:"), r, juce::Justification::centredLeft);
        g.setFont (font (17.0f, W::bold));
        neonText (g, t2f::osChoices[os], r.withTrimmedLeft (162), juce::Justification::centredLeft, col::cyan);
    };
    osBtn.onClick = [this]
    {
        auto* prm = proc.apvts.getParameter (pid::oversampling);
        const int os = (juce::roundToInt (prm->convertFrom0to1 (prm->getValue())) + 1) % 4;
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) os)); prm->endChangeGesture();
    };
    osBtn.setTooltip (juce::String::fromUTF8 ("Qualité de la saturation (clic pour changer) : 4X recommandé"));

    osBtn.flat = true;   // pas de fond : simple texte cliquable

    inMeter.minDb = outMeter.minDb = -48.0f; inMeter.maxDb = outMeter.maxDb = 0.0f;
    lufsShort.minDb = lufsMomentary.minDb = -36.0f; lufsShort.maxDb = lufsMomentary.maxDb = 6.0f;
    lufsShort.border = lufsMomentary.border = true;

    // taille de l'interface : redimensionnable, proportions fixes
    setResizable (true, true);
    setResizeLimits ((int) (baseW * 0.4f), (int) (baseH * 0.4f), baseW, baseH);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / baseH);
    uiScale = juce::jlimit (0.4f, 1.0f, (float) (double) proc.apvts.state.getProperty ("uiScale", 0.65));
    setSize ((int) (baseW * uiScale), (int) (baseH * uiScale));

    gl.setComponentPaintingEnabled (true);
    gl.setContinuousRepainting (false);
    gl.attachTo (*this);

    addMouseListener (this, true);
    startTimerHz (30);
}

T2FMasterMixEditor::~T2FMasterMixEditor()
{
    stopTimer();
    removeMouseListener (this);
    gl.detach();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void T2FMasterMixEditor::mouseDown (const juce::MouseEvent&)
{
    // chaque nouveau geste devient une étape distincte d'annulation
    proc.undo.beginNewTransaction();
}

void T2FMasterMixEditor::setUiScale (float s)
{
    uiScale = s;
    proc.apvts.state.setProperty ("uiScale", s, nullptr);
    setSize ((int) (baseW * s), (int) (baseH * s));
}

//==============================================================================
void T2FMasterMixEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    root.setBounds (0, 0, baseW, baseH);
    root.setTransform (juce::AffineTransform::scale (s));
    if (std::abs (s - uiScale) > 0.001f) { uiScale = s; proc.apvts.state.setProperty ("uiScale", s, nullptr); }

    background.setBounds (0, 0, baseW, baseH);
    overlay.setBounds (0, 0, baseW, baseH);

    for (int i = 0; i < knobs.size(); ++i)
    {
        const auto& k = knobSpecs[(size_t) i];
        const float box = k.s + 34.0f;
        knobs[i]->setBounds (juce::Rectangle<float> (k.x - box * 0.5f, k.y - box * 0.5f, box, box).toNearestInt());
    }

    noiseGraph.setBounds (199, 303, 131, 111);
    deessGraph.setBounds (368, 303, 129, 111);
    resGraph.setBounds (46, 738, 200, 118);
    dynEqGraph.setBounds (683, 1004, 558, 126);
    spectrum3D.setBounds (578, 268, 772, 360);
    purity.setBounds (828, 600, 270, 270);
    xyPad.setBounds (1552, 520, 206, 136);
    tubes.setBounds (1772, 290, 124, 164);
    declickToggle.setBounds (292, 526, 62, 76);

    profileGroup.setBounds (578, 722, 214, 116);
    satGroup.setBounds (1680, 312, 100, 106);
    heavyCheck.setBounds (1138, 704, 230, 26);
    harmonicCheck.setBounds (1138, 743, 230, 26);
    liveCheck.setBounds (1138, 782, 230, 26);
    autoGainCheck.setBounds (1730, 1104, 160, 26);

    voicesSlider.setBounds (1424, 760, 178, 24);
    spreadSlider.setBounds (1424, 812, 178, 24);
    compAmountSlider.setBounds (44, 1084, 160, 24);
    ceilingSlider.setBounds (1286, 1018, 230, 24);
    loudnessSlider.setBounds (1286, 1062, 230, 24);

    inMeter.setBounds (1460, 74, 300, 18);
    outMeter.setBounds (1460, 128, 300, 18);
    lufsShort.setBounds (1627, 998, 252, 18);
    lufsMomentary.setBounds (1627, 1044, 252, 18);
    gainL.setBounds (572, 996, 14, 130);
    gainR.setBounds (594, 996, 14, 130);
    compBar.setBounds (45, 1003, 446, 16);

    presetBtn.setBounds (775, 67, 467, 38);
    prevBtn.setBounds (683, 118, 40, 34);
    nextBtn.setBounds (723, 118, 40, 34);
    aBtn.setBounds (792, 118, 41, 34);
    bBtn.setBounds (832, 118, 41, 34);
    undoBtn.setBounds (903, 118, 40, 34);
    redoBtn.setBounds (943, 118, 40, 34);
    bypassBtn.setBounds (1012, 118, 85, 34);
    assistBtn.setBounds (1115, 118, 128, 34);
    licenseBtn.setBounds (488, 114, 170, 30);
    aiBtn.setBounds (1262, 118, 110, 34);
    aiPanel.setBounds (0, 0, baseW, baseH);
    licensePanel.setBounds (0, 0, baseW, baseH);
    scaleBtn.setBounds (1560, 414, 76, 26);
    voicesBtn.setBounds (1606, 733, 84, 26);
    dynBtn.setBounds (1145, 965, 44, 28);
    shelfBtn.setBounds (1198, 965, 44, 28);
    settingsBtn.setBounds (1856, 66, 42, 42);
    osBtn.setBounds (1291, 1104, 220, 28);
}

//==============================================================================
void T2FMasterMixEditor::timerCallback()
{
    auto take = [] (std::atomic<float>& a) { return a.exchange (0.0f); };
    auto db = [] (float g) { return t2f::dsp::gainToDb (g, -100.0f); };
    auto& m = proc.meters;

    inMeter.setDb (db (std::max (take (m.inPeak[0]), take (m.inPeak[1]))));
    outMeter.setDb (db (std::max (take (m.outPeak[0]), take (m.outPeak[1]))));
    lufsShort.setDb (m.outLufs.load());
    lufsMomentary.setDb (m.outLufsM.load());
    gainL.setDb (db (take (m.compOutPeak[0])));
    gainR.setDb (db (take (m.compOutPeak[1])));
    compBar.set (db (take (m.compInPeak)), take (m.compGr));
    purity.setValue (m.purity.load());
    deessGraph.update (take (m.deessDb));

    noiseGraph.update();
    resGraph.update();
    dynEqGraph.update();
    spectrum3D.update();

    proc.finishAssistIfReady();
    if (proc.assistMessage.isNotEmpty())
    {
        toast = proc.assistMessage; proc.assistMessage = {};
        toastUntil = proc.clock() + 9000;
    }
    assistBtn.repaint();
    presetBtn.repaint();
    aBtn.lit = proc.currentAB == 0; bBtn.lit = proc.currentAB == 1;
    aBtn.repaint(); bBtn.repaint();
    scaleBtn.repaint(); voicesBtn.repaint(); osBtn.repaint();
    overlay.repaint();
    if (++licenseTick % 60 == 0) updateLicenseButton();
    if (aiPanel.isVisible() && licenseTick % 2 == 0) aiPanel.repaint();
    { const bool on = aiPanel.isVisible(); if (aiBtn.lit != on) { aiBtn.lit = on; aiBtn.repaint(); } }
}

//==============================================================================
void T2FMasterMixEditor::showPresetMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("PRESETS");
    juce::StringArray cats;
    for (int i = 0; i < proc.getNumPrograms(); ++i) cats.addIfNotAlreadyThere (T2FMasterMixProcessor::presetCategory (i));
    for (auto& c : cats)
    {
        juce::PopupMenu sub;
        bool has = false;
        for (int i = 0; i < proc.getNumPrograms(); ++i)
            if (T2FMasterMixProcessor::presetCategory (i) == c)
            {
                sub.addItem (i + 1, proc.getProgramName (i), true, i == proc.currentPreset);
                has |= i == proc.currentPreset;
            }
        m.addSubMenu (c, sub, true, nullptr, has);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn).withMinimumWidth (presetBtn.getWidth()),
                     [this] (int r) { if (r > 0) proc.loadPreset (r - 1); });
}

void T2FMasterMixEditor::showSettingsMenu()
{
    juce::PopupMenu m, os, size;
    const int cur = (int) proc.apvts.getRawParameterValue (pid::oversampling)->load();
    for (int i = 0; i < 4; ++i) os.addItem (10 + i, t2f::osChoices[i] + (i == 2 ? juce::String::fromUTF8 ("  (recommandé)") : juce::String()), true, cur == i);
    for (int pct : { 50, 65, 80, 100 }) size.addItem (100 + pct, juce::String (pct) + " %", true, std::abs (uiScale * 100 - pct) < 1);
    m.addSectionHeader ("T2F MASTER MIX v1.7");
    m.addSubMenu (juce::String::fromUTF8 ("Qualité (sur-échantillonnage)"), os);
    m.addSubMenu ("Taille de l'interface", size);
    m.addSeparator();
    m.addItem (1, juce::String::fromUTF8 ("Latence actuelle : ") + juce::String (proc.getTotalLatency() * 1000.0 / std::max (1.0, proc.getCurrentSampleRate()), 1) + " ms", false, false);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&settingsBtn), [this] (int r)
    {
        if (r >= 10 && r < 14)
        {
            auto* prm = proc.apvts.getParameter (pid::oversampling);
            prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (r - 10))); prm->endChangeGesture();
        }
        else if (r > 100) setUiScale ((float) (r - 100) / 100.0f);
    });
}

void T2FMasterMixEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff191c23));
}

//==============================================================================
// Texte dynamique
void T2FMasterMixEditor::Overlay::paint (juce::Graphics& g)
{
    auto& p = ed.proc;
    // CPU
    g.setFont (font (16.0f, W::medium));
    g.setColour (col::label);
    g.drawText ("CPU " + juce::String (juce::roundToInt (p.cpuLoad.load() * 100.0f)) + "%", juce::Rectangle<float> (1838, 122, 80, 22), juce::Justification::centred);

    // valeurs du limiteur et du compresseur
    auto val = [&] (const char* id) { return p.apvts.getParameter (id)->getCurrentValueAsText(); };
    g.setFont (font (14.0f, W::condensed));
    g.setColour (juce::Colour (0xffdfe3ec));
    g.drawText (val (pid::limCeiling), juce::Rectangle<float> (1420, 1000, 96, 18), juce::Justification::centredRight);
    g.drawText ("+" + val (pid::limDrive).trimCharactersAtStart ("+"), juce::Rectangle<float> (1420, 1044, 96, 18), juce::Justification::centredRight);
    g.drawText (val (pid::compAmount), juce::Rectangle<float> (120, 1112, 84, 18), juce::Justification::centredRight);
    const float gr = p.meters.compGr.load();
    g.setColour (gr > 0.2f ? col::pink : col::label);
    g.drawText ("GR " + juce::String (-gr, 1) + " dB", juce::Rectangle<float> (380, 969, 160, 18), juce::Justification::centredRight);

    // latence réelle
    g.setFont (font (17.0f, W::medium));
    g.setColour (juce::Colour (0xffc8cedb));
    g.drawText (juce::String::fromUTF8 ("◷  LATENCY:"), juce::Rectangle<float> (1532, 1104, 120, 28), juce::Justification::centredLeft);
    g.setFont (font (17.0f, W::bold));
    neonText (g, juce::String (p.getTotalLatency() * 1000.0 / std::max (1.0, p.getCurrentSampleRate()), 1) + " ms",
              juce::Rectangle<float> (1650, 1104, 80, 28), juce::Justification::centredLeft, col::cyan);

    // valeurs des LUFS
    g.setFont (font (13.0f, W::condensed));
    const float sL = p.meters.outLufs.load(), mL = p.meters.outLufsM.load();
    g.setColour (col::cyan);
    g.drawText (sL > -70 ? juce::String (sL, 1) + " LUFS S" : juce::String ("-- LUFS S"), juce::Rectangle<float> (1740, 967, 140, 18), juce::Justification::centredRight);
    g.drawText (mL > -70 ? juce::String (mL, 1) + " M" : juce::String ("-- M"), juce::Rectangle<float> (1627, 1066, 252, 16), juce::Justification::centredRight);

    // message (AI Assist, etc.)
    if (ed.toast.isNotEmpty() && ed.proc.clock() < ed.toastUntil)
    {
        auto r = juce::Rectangle<float> (600, 248, 728, 34);
        g.setColour (juce::Colour (0xe6161a22)); g.fillRoundedRectangle (r, 8.0f);
        neonBox (g, r, 8.0f, col::orange, 0.7f);
        g.setFont (font (16.0f, W::medium)); g.setColour (col::text);
        g.drawFittedText (ed.toast, r.reduced (12, 2).toNearestInt(), juce::Justification::centred, 1);
    }
}

//==============================================================================
// Licence
void T2FMasterMixEditor::updateLicenseButton()
{
    auto& lic = t2f::License::get();
    lic.refresh();
    const auto st = lic.state();
    const int days = lic.daysLeft();
    if (t2f::License::freeEdition)
    {
        licenseBtn.setEnabled (false);
        licenseBtn.setTooltip ({});
        licenseBtn.drawContent = [] (juce::Graphics& g, juce::Rectangle<float> r)
        {
            g.setFont (font (16.0f, W::semibold));
            neonText (g, juce::String::fromUTF8 ("VERSION GRATUITE"), r, juce::Justification::centredLeft, col::cyan, 0.7f);
        };
        licenseBtn.repaint();
        return;
    }
    licenseBtn.drawContent = [st, days] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setFont (font (16.0f, W::semibold));
        if (st == t2f::License::State::licensed)
        { g.setColour (juce::Colour (0xffaab2c2)); g.drawText (juce::String::fromUTF8 ("LICENCE ACTIVÉE"), r, juce::Justification::centredLeft); }
        else if (st == t2f::License::State::trial)
            neonText (g, juce::String::fromUTF8 ("ESSAI : ") + juce::String (days) + (days > 1 ? " JOURS" : " JOUR"), r, juce::Justification::centredLeft, col::orange, 0.8f);
        else
            neonText (g, juce::String::fromUTF8 ("ESSAI TERMINÉ"), r, juce::Justification::centredLeft, col::pink, 0.9f);
    };
    licenseBtn.repaint();
    if (st == t2f::License::State::expired && ! shownExpired) { shownExpired = true; licensePanel.open(); }
}

T2FMasterMixEditor::LicensePanel::LicensePanel (T2FMasterMixEditor& e) : ed (e)
{
    keyBox.setFont (font (22.0f, W::semibold));
    keyBox.setJustification (juce::Justification::centred);
    keyBox.setTextToShowWhenEmpty ("XXXXXXXX-XXXXXXXX-XXXXXXXX-XXXXXXXX", juce::Colour (0xff5c6475));
    keyBox.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff12151c));
    keyBox.setColour (juce::TextEditor::outlineColourId, col::cyan.withAlpha (0.5f));
    keyBox.setColour (juce::TextEditor::focusedOutlineColourId, col::cyan);
    keyBox.setColour (juce::TextEditor::textColourId, col::text);
    keyBox.onReturnKey = [this] { activateBtn.triggerClick(); };
    addAndMakeVisible (keyBox);
    for (auto* b : { &activateBtn, &buyBtn, &closeBtn }) addAndMakeVisible (b);
    activateBtn.lit = true; activateBtn.accent = col::cyan;
    buyBtn.lit = true; buyBtn.accent = col::orange;
    activateBtn.onClick = [this]
    {
        if (busy) return;
        busy = true; statusOk = false; status = juce::String::fromUTF8 ("Vérification de la clé…"); repaint();
        juce::Component::SafePointer<LicensePanel> safe (this);
        t2f::License::get().activate (keyBox.getText(), [safe] (bool ok, juce::String msg)
        {
            if (safe == nullptr) return;
            safe->busy = false; safe->statusOk = ok; safe->status = msg;
            safe->ed.updateLicenseButton();
            safe->repaint();
        });
    };
    buyBtn.onClick = [] { if (t2f::License::storeUrl().isNotEmpty()) juce::URL (t2f::License::storeUrl()).launchInDefaultBrowser(); };
    closeBtn.onClick = [this] { setVisible (false); };
}

void T2FMasterMixEditor::LicensePanel::open()
{
    auto& lic = t2f::License::get();
    lic.refresh();
    status = {}; statusOk = false;
    if (lic.state() == t2f::License::State::licensed) { keyBox.setText (lic.key(), false); status = juce::String::fromUTF8 ("Licence activée sur cet ordinateur. Merci !"); statusOk = true; }
    buyBtn.setVisible (lic.state() != t2f::License::State::licensed && t2f::License::storeUrl().isNotEmpty());
    setVisible (true); toFront (true);
    keyBox.grabKeyboardFocus();
}

void T2FMasterMixEditor::LicensePanel::resized()
{
    keyBox.setBounds (624, 540, 680, 56);
    activateBtn.setBounds (624, 620, 200, 48);
    buyBtn.setBounds (844, 620, 260, 48);
    closeBtn.setBounds (1124, 620, 180, 48);
}

void T2FMasterMixEditor::LicensePanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.72f));
    const juce::Rectangle<float> box (584, 340, 760, 420);
    g.setColour (juce::Colour (0xff1b1f28)); g.fillRoundedRectangle (box, 14.0f);
    neonBox (g, box, 14.0f, col::cyan, 0.9f);

    auto& lic = t2f::License::get();
    g.setFont (font (34.0f, W::bold));
    neonText (g, juce::String::fromUTF8 ("ACTIVER T2F MASTER MIX"), { 584, 372, 760, 44 }, juce::Justification::centred, col::cyan);

    juce::String line;
    juce::Colour c = col::text;
    switch (lic.state())
    {
        case t2f::License::State::licensed: line = juce::String::fromUTF8 ("Ta licence est active."); break;
        case t2f::License::State::trial:
            line = juce::String::fromUTF8 ("Version d'essai : encore ") + juce::String (lic.daysLeft()) + juce::String::fromUTF8 (lic.daysLeft() > 1 ? " jours complets." : " jour complet.");
            c = col::orange; break;
        case t2f::License::State::expired:
            line = juce::String::fromUTF8 ("L'essai de 14 jours est terminé : le son passe sans traitement."); c = col::pink; break;
    }
    g.setFont (font (20.0f, W::semibold)); g.setColour (c);
    g.drawText (line, juce::Rectangle<float> (604, 430, 720, 30), juce::Justification::centred);
    g.setFont (font (17.0f, W::medium)); g.setColour (col::label);
    g.drawFittedText (juce::String::fromUTF8 ("Colle la clé reçue par e-mail après ton achat. Internet est nécessaire une seule fois, "
                                              "ensuite le plugin marche hors connexion (3 ordinateurs par clé)."),
                      juce::Rectangle<int> (624, 466, 680, 56), juce::Justification::centred, 2);
    if (status.isNotEmpty())
    {
        g.setFont (font (18.0f, W::semibold));
        g.setColour (statusOk ? juce::Colour (0xff5fe3a1) : (busy ? col::label : col::pink));
        g.drawFittedText (status, juce::Rectangle<int> (604, 690, 720, 50), juce::Justification::centred, 2);
    }
}

//==============================================================================
// Panneau AI FX (design T2F : section du haut + 4 colonnes colorées)
namespace
{
    // la maquette est dessinée pour un corps commençant à y = 147 ; on la cale sous l'en-tête réel
    constexpr float panelTop = 166.0f;
    inline float Y (float v) { return panelTop + (v - 147.0f) * 0.982f; }
    inline int Yi (float v) { return juce::roundToInt (Y (v)); }
    constexpr int colXs[4] = { 30, 502, 975, 1447 };
    constexpr int colW = 450;
    const juce::Colour colAccent[4] = { juce::Colour (0xff3fe0e6), juce::Colour (0xffb06cff), juce::Colour (0xff3aa8ff), juce::Colour (0xffffa53a) };
}

T2FMasterMixEditor::AiFxPanel::AiFxPanel (T2FMasterMixEditor& e) : ed (e)
{
    auto& s = ed.proc.apvts;
    // potards : colonne, centre x relatif, centre y (maquette)
    kspec = {
        { pid::bvDecay,  "TAILLE",  0, 0 }, { pid::bvTone,  "COULEUR", 0, 1 }, { pid::bvLevel, "VOLUME", 0, 2 },
        { pid::rvReverb, juce::String::fromUTF8 ("RÉVERB"), 1, 3 }, { pid::rvLevel, "VOLUME", 1, 4 },
        { pid::ecFeedback, "FEEDBACK", 2, 0 }, { pid::ecLevel, "VOLUME", 2, 1 }, { pid::ecTimeMs, "TEMPS LIBRE", 2, 2 },
        { pid::ecLowCut, "COUPE-BAS", 2, 5 }, { pid::ecHighCut, "COUPE-HAUT", 2, 6 },
        { pid::stRepeats, juce::String::fromUTF8 ("RÉPÉTITIONS"), 3, 0 }, { pid::stDecay, "FEEDBACK", 3, 1 }, { pid::stLevel, "VOLUME", 3, 2 },
        { pid::aiAmount, juce::String::fromUTF8 ("INTENSITÉ"), -1, 0 },
    };
    for (auto& k : kspec)
    {
        auto* kn = knobs.add (new ImageKnob (s, k.id, knobImage (k.id == pid::aiAmount ? kBig : kSmall), ImageKnob::Ring::neon));
        if (k.col >= 0) kn->setAccent (colAccent[k.col]);
        kn->onGestureStart = [this] { ed.proc.undo.beginNewTransaction(); };
        addAndMakeVisible (kn);
    }
    auto pick = [&] (const char* id, int c, int row)
    {
        pickerSpec.push_back ({ id, { colXs[c] + 159, Yi (626.0f + row * 56.0f) - 20, 268, 40 } });
        addAndMakeVisible (pickers.add (new ChoicePicker (s, id, colAccent[c])));
    };
    pick (pid::bvMode, 0, 0);   pick (pid::bvLength, 0, 1);
    pick (pid::rvMode, 1, 0);   pick (pid::rvLength, 1, 1); pick (pid::rvPosition, 1, 2);
    pick (pid::ecMode, 2, 0);   pick (pid::ecStyle, 2, 1);  pick (pid::ecDiv, 2, 2);
    pick (pid::stTarget, 3, 0); pick (pid::stDiv, 3, 1);    pick (pid::stFx, 3, 2);
    pickerSpec.push_back ({ pid::aiRate, { 690, Yi (232.0f), 366, 46 } });
    addAndMakeVisible (pickers.add (new ChoicePicker (s, pid::aiRate, col::cyan)));

    auto chk = [&] (const char* id, const juce::String& cap, juce::Rectangle<int> r, NeonCheck::Style stl, juce::Colour a, float size, bool title)
    {
        checkRects.push_back (r);
        auto* c = checks.add (new NeonCheck (s, id, cap, stl));
        c->accent = a; c->textSize = size; c->titleStyle = title;
        addAndMakeVisible (c);
    };
    chk (pid::aiOn, juce::String::fromUTF8 ("ACTIVER AI FX"), { 47, Yi (255.0f) - 18, 300, 36 }, NeonCheck::Style::toggle, col::pink, 21.0f, false);
    const char* titles[] = { "BACKVERB", "REVERSE", "ÉCHO", "STUTTER" };
    const char* ids[] = { pid::bvOn, pid::rvOn, pid::ecOn, pid::stOn };
    for (int c = 0; c < 4; ++c)
        chk (ids[c], juce::String::fromUTF8 (titles[c]), { colXs[c] + 22, Yi (555.0f) - 18, 250, 36 }, NeonCheck::Style::check, colAccent[c], 26.0f, true);
    const char* trigIds[] = { pid::bvTrig, pid::rvTrig, pid::ecTrig, pid::stTrig };
    for (int c = 0; c < 4; ++c)
    {
        auto* b = trig.add (new ParamPill (s, trigIds[c], juce::String::fromUTF8 ("DÉCLENCHER")));
        b->accent = colAccent[c];
        b->setTooltip (juce::String::fromUTF8 ("Allume ce bouton (ou dessine son automation) là où tu veux l'effet : "
                                               "il tombe sur la phrase qui commence ou finit dans la zone allumée, même si la case de l'effet est décochée."));
        addAndMakeVisible (b);
    }

    // ---- page RADIO
    radioCheck = std::make_unique<NeonCheck> (s, pid::radioOn, "RADIO", NeonCheck::Style::check);
    radioCheck->accent = col::pink; radioCheck->textSize = 26.0f; radioCheck->titleStyle = true;
    radioCheck->setTooltip (juce::String::fromUTF8 ("Allume la radio ici, ou dessine l'automation de ce bouton pour ne l'avoir que sur certains passages."));
    addChildComponent (*radioCheck);
    radioPicker = std::make_unique<ChoicePicker> (s, pid::radioType, col::pink);
    addChildComponent (*radioPicker);
    radioKnobIds = { pid::radioMix, pid::radioDrive, pid::radioNoise };
    radioKnobLabels = { "DOSAGE", "SATURATION", "BRUIT" };
    for (auto& id : radioKnobIds)
    {
        auto* kn = radioKnobs.add (new ImageKnob (s, id, knobImage (kSmall), ImageKnob::Ring::neon));
        kn->setAccent (col::pink);
        kn->onGestureStart = [this] { ed.proc.undo.beginNewTransaction(); };
        addChildComponent (kn);
    }
    for (auto* tb : { &tabAi, &tabRadio })
    {
        tb->accent = tb == &tabAi ? col::cyan : col::pink;
        addAndMakeVisible (tb);
    }
    tabAi.onClick = [this] { setPage (0); };
    tabRadio.onClick = [this] { setPage (1); };
    setPage (0);
    chk (pid::ecSync, "SYNC TEMPO", { colXs[2] + 23, Yi (785.0f) - 14, 200, 28 }, NeonCheck::Style::check, colAccent[2], 18.0f, false);
    chk (pid::ecPingPong, "PING-PONG", { colXs[2] + 234, Yi (785.0f) - 14, 200, 28 }, NeonCheck::Style::check, colAccent[2], 18.0f, false);
    chk (pid::ecDuck, "DUCKING", { colXs[2] + 23, Yi (814.0f) - 14, 200, 28 }, NeonCheck::Style::check, colAccent[2], 18.0f, false);
    juce::ignoreUnused (closeBtn);
}

void T2FMasterMixEditor::AiFxPanel::resized()
{
    // positions des potards (centre x relatif à la colonne, centre y de la maquette)
    struct Pos { float x, y; };
    const Pos slots[7] = { { 90, 880 }, { 224, 880 }, { 358, 880 }, { 157, 880 }, { 291, 880 }, { 157, 1032 }, { 291, 1032 } };
    for (int i = 0; i < (int) kspec.size(); ++i)
    {
        auto& k = kspec[(size_t) i];
        if (k.col < 0) { const int d = 152; knobs[i]->setBounds (1305 - d / 2, Yi (235.0f) - d / 2, d, d); continue; }
        auto p = slots[k.row];
        if (k.col == 2 && k.row <= 2) p.x += 1.0f;
        const int d = 110;
        knobs[i]->setBounds (colXs[k.col] + juce::roundToInt (p.x) - d / 2, Yi (p.y) - d / 2, d, d);
    }
    for (int i = 0; i < pickers.size(); ++i) pickers[i]->setBounds (pickerSpec[(size_t) i].second);
    for (int i = 0; i < checks.size(); ++i) checks[i]->setBounds (checkRects[(size_t) i]);
    for (int c = 0; c < trig.size(); ++c) trig[c]->setBounds (colXs[c] + 290, Yi (555.0f) - 18, 140, 36);
    tabAi.setBounds (1620, Yi (166.0f) + 4, 120, 40);
    tabRadio.setBounds (1756, Yi (166.0f) + 4, 120, 40);
    radioCheck->setBounds (colXs[0] + 22, Yi (555.0f) - 18, 300, 36);
    radioPicker->setBounds (colXs[0] + 159, Yi (626.0f) - 20, 268, 40);
    const float rx[3] = { 90, 224, 358 };
    for (int i = 0; i < radioKnobs.size(); ++i) radioKnobs[i]->setBounds (colXs[0] + juce::roundToInt (rx[i]) - 55, Yi (880.0f) - 55, 110, 110);
}

void T2FMasterMixEditor::AiFxPanel::setPage (int p)
{
    page = p;
    const bool ai = page == 0;
    for (auto* k : knobs) if (k != knobs.getLast()) k->setVisible (ai);    // le potard INTENSITÉ reste
    for (auto* pk : pickers) if (pk != pickers.getLast()) pk->setVisible (ai);   // la FRÉQUENCE reste
    for (int i = 0; i < checks.size(); ++i) checks[i]->setVisible (ai || i == 0);  // ACTIVER AI FX reste
    for (auto* b : trig) b->setVisible (ai);
    radioCheck->setVisible (! ai); radioPicker->setVisible (! ai);
    for (auto* k : radioKnobs) k->setVisible (! ai);
    tabAi.lit = ai; tabRadio.lit = ! ai;
    tabAi.repaint(); tabRadio.repaint();
    repaint();
}

void T2FMasterMixEditor::AiFxPanel::paint (juce::Graphics& g)
{
    // fond du corps (cache l'interface principale, l'en-tête reste visible)
    {
        juce::ColourGradient bg (juce::Colour (0xff1c212b), 0, panelTop - 10, juce::Colour (0xff141821), 0, (float) baseH, false);
        g.setGradientFill (bg);
        g.fillRect (juce::Rectangle<float> (0, panelTop - 12, (float) baseW, (float) baseH - panelTop + 12));
    }

    // ---- section du haut
    const juce::Rectangle<float> top (24, Y (147), 1881, Y (490) - Y (147));
    g.setColour (juce::Colour (0xff1a1f29)); g.fillRoundedRectangle (top, 16.0f);
    g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (top, 16.0f, 1.2f);

    g.setFont (font (46.0f, W::bold));
    {
        juce::ColourGradient gr (col::pink, 47, 0, col::cyan, 190, 0, false);
        g.setGradientFill (gr);
        g.drawText ("AI FX", juce::Rectangle<float> (47, Y (166), 170, 52), juce::Justification::centredLeft);
    }
    g.setFont (font (22.0f, W::medium)); g.setColour (col::text);
    g.drawText (juce::String::fromUTF8 ("EFFETS AUTOMATIQUES  •  l'IA repère les phrases et place les effets au bon endroit"),
                juce::Rectangle<float> (182, Y (172), 1100, 32), juce::Justification::centredLeft);
    g.setFont (font (20.0f, W::semibold)); g.setColour (col::label);
    g.drawText (juce::String::fromUTF8 ("FRÉQUENCE :"), juce::Rectangle<float> (520, Y (255) - 16, 160, 32), juce::Justification::centredRight);
    g.setFont (font (21.0f, W::semibold)); g.setColour (col::text);
    g.drawText (juce::String::fromUTF8 ("INTENSITÉ"), juce::Rectangle<float> (1385, Y (235) - 16, 200, 32), juce::Justification::centredLeft);

    g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (juce::Rectangle<float> (47, Y (306), 1834, 1.2f));
    g.setFont (font (20.0f, W::semibold)); g.setColour (col::label);
    g.drawText (juce::String::fromUTF8 ("DÉTECTION DE PHRASES (IA)"), juce::Rectangle<float> (47, Y (320), 500, 26), juce::Justification::centredLeft);

    // ---- affichage des phrases et des effets placés
    {
        const juce::Rectangle<float> wb (47, Y (351), 1834, Y (447) - Y (351));
        g.setColour (juce::Colour (0xff10141b)); g.fillRoundedRectangle (wb, 10.0f);
        g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (wb, 10.0f, 1.0f);
        t2f::dsp::AiFx::Display d;
        ed.proc.getAiDisplay (d);
        // fenêtre : 6 s passées + 2 s à venir (l'IA voit la voix avant qu'elle soit jouée)
        const double span = 8.0;
        const double tNow = (double) d.now / d.sr, tAhead = (double) d.ahead / d.sr;
        const double t0 = tNow - span * 0.75, t1 = t0 + span;
        auto xOf = [&] (double t) { return wb.getX() + (float) ((t - t0) / span) * wb.getWidth(); };
        // grille (1 s)
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        for (double tt = std::ceil (t0); tt < t1; tt += 1.0) g.fillRect (juce::Rectangle<float> (xOf (tt), wb.getY() + 4, 1.0f, wb.getHeight() - 8));
        const float cy = wb.getCentreY(), hh = wb.getHeight() * 0.42f;
        g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRect (juce::Rectangle<float> (wb.getX() + 6, cy, wb.getWidth() - 12, 1.0f));
        // couleur de chaque colonne de pixels selon les effets
        const int W = (int) wb.getWidth();
        const juce::String names[4] = { "[BACKVERB]", "[REVERSE]", juce::String::fromUTF8 ("[ÉCHO]"), "[STUTTER]" };
        std::vector<int> typeAt ((size_t) W, -1);
        for (auto& m : d.marks)
        {
            if (m.type < 0) continue;
            const double a = (double) m.a / d.sr, b = (double) m.b / d.sr;
            if (b < t0 || a > t1) continue;
            for (int x = std::max (0, (int) (xOf (a) - wb.getX())); x < std::min (W, (int) (xOf (b) - wb.getX())); ++x) typeAt[(size_t) x] = m.type;
        }
        const bool any = d.now > 0;
        if (any)
            for (int x = 0; x < W; x += 2)
            {
                const double tt = t0 + span * x / W;
                const long long bin = (long long) std::floor (tt * d.sr / t2f::dsp::AiFx::envStep);
                if (bin < 0 || tt > tAhead) continue;
                const float v = std::min (1.0f, std::sqrt (d.env[(size_t) (bin % t2f::dsp::AiFx::envBins)]) * 1.4f);
                const int ty = typeAt[(size_t) x];
                const float fut = tt > tNow ? 0.45f : 1.0f;   // ce qui n'est pas encore joué est plus pâle
                g.setColour (ty >= 0 ? colAccent[ty].withAlpha (0.9f * fut) : juce::Colour (0xff8a93a5).withAlpha (0.55f * fut));
                g.fillRect (juce::Rectangle<float> (wb.getX() + x, cy - v * hh, 1.6f, std::max (1.0f, 2 * v * hh)));
            }
        // zones + repères
        for (auto& m : d.marks)
        {
            if (m.type < 0) continue;
            const double a = (double) m.a / d.sr, b = (double) m.b / d.sr;
            if (b < t0 || a > t1) continue;
            const float xa = std::max (wb.getX(), xOf (a)), xb = std::min (wb.getRight(), xOf (b));
            const auto c = colAccent[m.type];
            g.setColour (c.withAlpha (0.13f)); g.fillRect (juce::Rectangle<float> (xa, wb.getY() + 2, xb - xa, wb.getHeight() - 4));
            for (float x : { xa, xb })
            {
                g.setColour (c); g.fillRect (juce::Rectangle<float> (x - 1.0f, wb.getY() + 2, 2.0f, wb.getHeight() - 4));
                juce::Path tri; tri.addTriangle (x - 6, wb.getY() + 2, x + 6, wb.getY() + 2, x, wb.getY() + 10);
                tri.addTriangle (x - 6, wb.getBottom() - 2, x + 6, wb.getBottom() - 2, x, wb.getBottom() - 10);
                g.fillPath (tri);
            }
            g.setFont (font (16.0f, W::semibold)); g.setColour (c);
            g.drawText (names[m.type], juce::Rectangle<float> (xa + 10, wb.getY() + 6, 200, 20), juce::Justification::centredLeft);
        }
        // tête de lecture
        if (any)
        {
            const float xp = xOf (tNow);
            juce::Path ph; ph.startNewSubPath (xp, wb.getY() + 2); ph.lineTo (xp, wb.getBottom() - 2);
            neonStroke (g, ph, juce::Colours::white, 2.0f, 1.0f);
            juce::Path tri; tri.addTriangle (xp - 8, wb.getY() - 8, xp + 8, wb.getY() - 8, xp, wb.getY() + 4);
            g.setColour (juce::Colours::white); g.fillPath (tri);
            g.setFont (font (14.0f, W::semibold)); g.setColour (col::dim);
            g.drawText (juce::String::fromUTF8 ("À VENIR (l'IA prépare)"), juce::Rectangle<float> (xp + 10, wb.getBottom() - 22, 260, 18), juce::Justification::centredLeft);
        }
        if (! any || ! ed.proc.apvts.getRawParameterValue (pid::aiOn)->load())
        {
            g.setFont (font (17.0f, W::medium)); g.setColour (col::dim);
            g.drawText (juce::String::fromUTF8 ("Active AI FX et lance la lecture : les effets placés par l'IA s'affichent ici"), wb, juce::Justification::centred);
        }
    }
    g.setFont (font (16.0f, W::medium)); g.setColour (col::dim);
    g.drawText (juce::String::fromUTF8 ("Pour le mixage : ajoute 2 s de latence (compensée par ton logiciel). Coupé en LIVE MONITOR."),
                juce::Rectangle<float> (47, Y (456), 1100, 22), juce::Justification::centredLeft);

    if (page == 1) paintRadioPage (g);
    else {
    // ---- les 4 colonnes
    static const char* subs[] = { "réverb inversée qui monte avant la phrase", "le mot rejoué à l'envers",
                                  "écho au tempo sur la fin de phrase", "voix hachée « c-c-c-c'est »" };
    static const char* labels[4][3] = { { "MODE", "LONGUEUR", "" }, { "MODE", "LONGUEUR", "POSITION" },
                                        { "MODE", "STYLE", "DIVISION" }, { "CIBLE", "DIVISION", "FX" } };
    for (int c = 0; c < 4; ++c)
    {
        const auto a = colAccent[c];
        const juce::Rectangle<float> cb ((float) colXs[c], Y (519), (float) colW, Y (1114) - Y (519));
        juce::ColourGradient fill (a.withAlpha (0.20f).overlaidWith (juce::Colour (0x00000000)), 0, cb.getY(), a.withAlpha (0.07f), 0, cb.getBottom(), false);
        g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (cb, 18.0f);
        g.setGradientFill (fill); g.fillRoundedRectangle (cb, 18.0f);
        neonBox (g, cb, 18.0f, a, 0.85f);
        g.setFont (font (17.0f, W::medium)); g.setColour (col::label);
        g.drawText (juce::String::fromUTF8 (subs[c]), juce::Rectangle<float> (cb.getX() + 22, Y (581) - 11, colW - 40, 22), juce::Justification::centredLeft);
        g.setFont (font (20.0f, W::medium)); g.setColour (col::label);
        for (int r = 0; r < 3; ++r)
            if (*labels[c][r]) g.drawText (juce::String::fromUTF8 (labels[c][r]), juce::Rectangle<float> (cb.getX() + 22, Y (626.0f + r * 56.0f) - 16, 130, 32), juce::Justification::centredLeft);
    }
    // étiquettes et valeurs des potards
    for (int i = 0; i < (int) kspec.size(); ++i)
    {
        const auto& k = kspec[(size_t) i];
        if (k.col < 0) continue;
        const auto b = knobs[i]->getBounds().toFloat();
        g.setFont (font (19.0f, W::semibold)); g.setColour (col::text);
        g.drawText (k.label, juce::Rectangle<float> (b.getCentreX() - 80, b.getBottom() - 6, 160, 22), juce::Justification::centred);
        g.setFont (font (19.0f, W::semibold)); g.setColour (colAccent[k.col]);
        g.drawText (ed.proc.apvts.getParameter (k.id)->getCurrentValueAsText(), juce::Rectangle<float> (b.getCentreX() - 80, b.getBottom() + 15, 160, 22), juce::Justification::centred);
    }

    }
    // ---- barre d'état
    {
        g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (juce::Rectangle<float> (0, Y (1128), (float) baseW, 1.0f));
        const auto& p = ed.proc;
        const juce::String os = t2f::osChoices[juce::jlimit (0, 3, p.getOversampling())];
        const juce::String lat = juce::String (p.getTotalLatency() * 1000.0 / std::max (1.0, p.getCurrentSampleRate()), 1) + " ms";
        juce::AttributedString as;
        auto add = [&] (const juce::String& t, juce::Colour c) { as.append (t, font (16.0f, W::medium), c); };
        add ("OVERSAMPLING : ", col::label); add (os, col::cyan); add ("   |   LATENCY : ", col::label); add (lat, col::cyan);
        add ("  (COMPENSATED)   |   ", col::label);
        add ("AUTO-GAIN", p.apvts.getRawParameterValue (pid::autoGain)->load() > 0.5f ? col::text : col::dim);
        add ("   |   ", col::label);
        add ("LIVE MONITOR", p.apvts.getRawParameterValue (pid::liveMonitor)->load() > 0.5f ? col::cyan : col::dim);
        as.setJustification (juce::Justification::centredRight);
        as.draw (g, juce::Rectangle<float> (900, Y (1141) - 12, 998, 24));
    }
}

void T2FMasterMixEditor::AiFxPanel::paintRadioPage (juce::Graphics& g)
{
    // colonne RADIO (même dessin que les colonnes AI FX)
    const auto a = col::pink;
    const juce::Rectangle<float> cb ((float) colXs[0], Y (519), (float) colW, Y (1114) - Y (519));
    juce::ColourGradient fill (a.withAlpha (0.20f).overlaidWith (juce::Colour (0x00000000)), 0, cb.getY(), a.withAlpha (0.07f), 0, cb.getBottom(), false);
    g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (cb, 18.0f);
    g.setGradientFill (fill); g.fillRoundedRectangle (cb, 18.0f);
    neonBox (g, cb, 18.0f, a, 0.85f);
    g.setFont (font (17.0f, W::medium)); g.setColour (col::label);
    g.drawText (juce::String::fromUTF8 ("ta voix passée dans un poste : radio, téléphone…"), juce::Rectangle<float> (cb.getX() + 22, Y (581) - 11, colW - 40, 22), juce::Justification::centredLeft);
    g.setFont (font (20.0f, W::medium)); g.setColour (col::label);
    g.drawText ("TYPE", juce::Rectangle<float> (cb.getX() + 22, Y (626.0f) - 16, 130, 32), juce::Justification::centredLeft);
    for (int i = 0; i < radioKnobs.size(); ++i)
    {
        const auto b = radioKnobs[i]->getBounds().toFloat();
        g.setFont (font (19.0f, W::semibold)); g.setColour (col::text);
        g.drawText (radioKnobLabels[i], juce::Rectangle<float> (b.getCentreX() - 80, b.getBottom() - 6, 160, 22), juce::Justification::centred);
        g.setColour (a);
        g.drawText (ed.proc.apvts.getParameter (radioKnobIds[i])->getCurrentValueAsText(), juce::Rectangle<float> (b.getCentreX() - 80, b.getBottom() + 15, 160, 22), juce::Justification::centred);
    }

    // mode d'emploi (colonnes 2 à 4)
    const juce::Rectangle<float> hb ((float) colXs[1], Y (519), (float) (colXs[3] + colW - colXs[1]), Y (1114) - Y (519));
    g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (hb, 18.0f);
    g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (hb, 18.0f, 1.2f);
    g.setFont (font (30.0f, W::bold)); g.setColour (col::text);
    g.drawText (juce::String::fromUTF8 ("EFFETS À LA MAIN"), juce::Rectangle<float> (hb.getX() + 40, Y (560) - 20, 800, 40), juce::Justification::centredLeft);
    const juce::String lines[] = {
        juce::String::fromUTF8 ("1.  Dans ton logiciel, ouvre l'automation de T2F Master Mix."),
        juce::String::fromUTF8 ("2.  RADIO : dessine « Radio » sur ON là où tu veux la voix radio (ex. l'intro), OFF ailleurs."),
        juce::String::fromUTF8 ("3.  AI FX : dessine « Backverb / Reverse / Écho / Stutter Déclencher » sur ON autour du mot voulu."),
        juce::String::fromUTF8 ("     •  backverb, reverse « montée » et stutter « premier mot » : sur la phrase qui COMMENCE dans la zone"),
        juce::String::fromUTF8 ("     •  écho, reverse et stutter « dernier mot » : sur la phrase qui FINIT dans la zone"),
        juce::String::fromUTF8 ("     •  écho en mode « Continu » : écho sur toute la zone allumée"),
        juce::String::fromUTF8 ("4.  FRÉQUENCE « Manuel (déclencheurs) » : seulement tes effets. Les autres choix : l'IA + tes effets."),
        juce::String::fromUTF8 ("Les volumes et l'intensité réagissent tout de suite. Les autres réglages d'un effet déjà préparé"),
        juce::String::fromUTF8 ("(longueur, mode…) s'appliquent aux effets suivants : l'IA les prépare 2 s à l'avance."),
    };
    float y = Y (620);
    for (int i = 0; i < 9; ++i)
    {
        g.setFont (font (i >= 7 ? 19.0f : 22.0f, i >= 7 ? W::medium : W::semibold));
        g.setColour (i >= 7 ? col::label : (i >= 3 && i <= 5 ? col::label : col::text));
        g.drawText (lines[i], juce::Rectangle<float> (hb.getX() + 40, y, hb.getWidth() - 80, 30), juce::Justification::centredLeft);
        y += (i == 6 ? 70.0f : 50.0f);
    }
}
