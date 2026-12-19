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

    //==========================================================================
    // AUTO-PITCH PRO (fenêtre du bouton GAMME) : OFF / chromatique / tonalité + gamme, Retune Speed, Humanize
    struct PitchProPanel : public juce::Component, private juce::AudioProcessorValueTreeState::Listener
    {
        explicit PitchProPanel (juce::AudioProcessorValueTreeState& st) : s (st),
            keyPick (st, pid::tuneKey, t2f::ui::col::cyan), typePick (st, pid::tuneType, t2f::ui::col::cyan),
            retune (st, pid::tuneRetune, knobImage (kSmall), t2f::ui::ImageKnob::Ring::neon),
            human (st, pid::tuneHumanize, knobImage (kSmall), t2f::ui::ImageKnob::Ring::neon)
        {
            for (auto* b : { &offBtn, &chromBtn, &keyBtn }) { addAndMakeVisible (b); b->accent = t2f::ui::col::cyan; }
            offBtn.onClick = [this] { setScale (0); };
            chromBtn.onClick = [this] { setScale (1); };
            keyBtn.onClick = [this] { setScale (26); };
            for (juce::Component* c : { (juce::Component*) &keyPick, (juce::Component*) &typePick, (juce::Component*) &retune, (juce::Component*) &human }) addAndMakeVisible (c);
            retune.setTooltip (t2f::ui::tt ("0 ms = hard robotic / rap effect, 100 ms = natural. AUTO = follows the AUTO-PITCH knob.",
                                            "0 ms = effet robot / rap, 100 ms = naturel. AUTO = suit le potard AUTO-PITCH."));
            human.setTooltip (t2f::ui::tt ("Keeps your natural vibrato while the note is corrected", "Garde ton vibrato naturel pendant que la note est corrigée"));
            s.addParameterListener (pid::tuneKey, this); s.addParameterListener (pid::tuneType, this); s.addParameterListener (pid::tuneScale, this);
            setSize (440, 330);
            refresh();
        }
        ~PitchProPanel() override { s.removeParameterListener (pid::tuneKey, this); s.removeParameterListener (pid::tuneType, this); s.removeParameterListener (pid::tuneScale, this); }

        void setScale (int idx)
        {
            auto* prm = s.getParameter (pid::tuneScale);
            prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) idx)); prm->endChangeGesture();
            refresh();
        }
        void refresh()
        {
            const int idx = (int) s.getRawParameterValue (pid::tuneScale)->load();
            offBtn.lit = idx == 0; chromBtn.lit = idx == 1; keyBtn.lit = idx >= 2;
            for (auto* b : { &offBtn, &chromBtn, &keyBtn }) b->repaint();
            repaint();
        }
        void parameterChanged (const juce::String& id, float) override
        {
            juce::Component::SafePointer<PitchProPanel> safe (this);
            juce::MessageManager::callAsync ([safe, id]
            {
                if (safe == nullptr) return;
                // une tonalité ou une gamme choisie = mode « tonalité + gamme »
                if (id != juce::String (pid::tuneScale) && (int) safe->s.getRawParameterValue (pid::tuneScale)->load() != 26) safe->setScale (26);
                else safe->refresh();
            });
        }
        void paint (juce::Graphics& g) override
        {
            using namespace t2f::ui;
            g.setColour (juce::Colour (0xff1b2029)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
            g.setFont (font (18.0f, W::bold)); g.setColour (col::text);
            g.drawText ("AUTO-PITCH PRO", juce::Rectangle<float> (18, 10, 300, 26), juce::Justification::centredLeft);
            g.setFont (font (15.0f, W::medium)); g.setColour (col::label);
            g.drawText (L ("KEY"), juce::Rectangle<float> (18, 96, 120, 30), juce::Justification::centredLeft);
            g.drawText (tr ("SCALE", "GAMME"), juce::Rectangle<float> (18, 140, 120, 30), juce::Justification::centredLeft);
            for (auto* k : { &retune, &human })
            {
                const auto b = k->getBounds().toFloat();
                g.setFont (font (15.0f, W::semibold)); g.setColour (col::text);
                g.drawText (k == &retune ? juce::String ("RETUNE SPEED") : juce::String ("HUMANIZE"), juce::Rectangle<float> (b.getCentreX() - 80, b.getBottom() - 2, 160, 18), juce::Justification::centred);
                g.setColour (col::cyan);
                g.drawText (s.getParameter (k == &retune ? pid::tuneRetune : pid::tuneHumanize)->getCurrentValueAsText(),
                            juce::Rectangle<float> (b.getCentreX() - 80, b.getBottom() + 16, 160, 18), juce::Justification::centred);
            }
        }
        void resized() override
        {
            offBtn.setBounds (18, 46, 90, 34); chromBtn.setBounds (116, 46, 150, 34); keyBtn.setBounds (274, 46, 148, 34);
            keyPick.setBounds (140, 92, 282, 38); typePick.setBounds (140, 136, 282, 38);
            retune.setBounds (90 - 36, 190, 72, 72); human.setBounds (330 - 36, 190, 72, 72);
        }
        juce::AudioProcessorValueTreeState& s;
        t2f::ui::HeaderButton offBtn { "OFF" }, chromBtn { "CHROMATIC" }, keyBtn { "KEY + SCALE" };
        t2f::ui::ChoicePicker keyPick, typePick;
        t2f::ui::ImageKnob retune, human;
    };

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
        { pid::compRatio,   240, 1084, 46, "RATIO",            kSmall, 10, 14, false },
        { pid::compAttack,  325, 1084, 46, "ATTACK",           kSmall, 10, 14, false },
        { pid::compRelease, 410, 1084, 46, "RELEASE",          kSmall, 10, 14, false },
        { pid::compMix,     495, 1084, 46, "MIX",              kSmall, 10, 14, false },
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
    // ---- bypass de chaque grand module (v2.0)
    {
        struct PB { const char* id; const char* en; const char* fr; juce::Rectangle<int> r; };
        const PB pbs[] = {
            { pid::bypClean, "CLEAN & RESTORE on/off (de-click, de-noise, de-reverb, resonances, clarity)", "NETTOYAGE & RESTAURATION marche/arrêt (de-click, débruitage, de-reverb, résonances, clarté)", { 486, 205, 32, 32 } },
            { pid::bypPitch, "PITCH & TUNE on/off", "PITCH & TUNE marche/arrêt", { 1614, 262, 30, 30 } },
            { pid::bypSpace, "VOCAL SPACE + DOUBLER on/off", "ESPACE VOCAL + DOUBLEUR marche/arrêt", { 1580, 480, 30, 30 } },
            { pid::bypDyn,   "CHARACTER & DYNAMICS on/off (saturation, compressor, de-esser, dynamic EQ, air)",
                             "CARACTÈRE & DYNAMIQUE marche/arrêt (saturation, compresseur, de-esser, EQ dynamique, air)", { 1170, 907, 32, 32 } },
            { pid::bypFinal, "FINAL LIMITER + AUTO-GAIN on/off", "LIMITEUR FINAL + AUTO-GAIN marche/arrêt", { 1452, 965, 30, 30 } },
        };
        for (auto& pb : pbs)
        {
            auto* b = powerBtns.add (new PowerButton (pr.apvts, pb.id, col::cyan));
            b->setTooltip (tt (pb.en, pb.fr));
            b->setBounds (pb.r);
            root.addAndMakeVisible (b);
        }
    }
    root.addAndMakeVisible (licenseBtn);
    licenseBtn.flat = true;
    licenseBtn.onClick = [this] { licensePanel.open(); };
    licenseBtn.setTooltip (tt ("License: activate T2F MASTER MIX", "Licence : activer T2F MASTER MIX"));
    root.addAndMakeVisible (aiBtn);
    aiBtn.accent = col::pink;
    aiBtn.onClick = [this] { if (aiPanel.isVisible()) aiPanel.setVisible (false); else openAiPanel(); };
    aiBtn.setTooltip (tt ("AI FX: backverb, reverse, echo, stutter, radio, tape stop, auto-pan and FX track", "AI FX : backverb, reverse, échos et stutter placés automatiquement"));
    root.addChildComponent (aiPanel);
    root.addChildComponent (licensePanel);
    updateLicenseButton();

    for (auto* s : { &voicesSlider, &spreadSlider, &compAmountSlider, &ceilingSlider, &loudnessSlider })
        s->onGestureStart = [this] { proc.undo.beginNewTransaction(); };

    satGroup.labels = { "Tube", "Tape", "Warmth" };
    satGroup.rowGap = 20.0f;
    heavyCheck.setTooltip (tt ("Stronger de-noise and de-reverb for very noisy takes", "Débruitage et de-reverb renforcés pour les prises très bruitées"));
    harmonicCheck.setTooltip (tt ("Rebuilds the high harmonics lost during cleaning", "Recrée les harmoniques aiguës perdues pendant le nettoyage"));
    liveCheck.setTooltip (tt ("Recording mode: zero latency (de-noise, de-reverb, resonances, auto-pitch and AI FX off, limiter without lookahead)", "Mode enregistrement : latence très faible (débruitage, de-reverb et auto-tune désactivés)"));
    autoGainCheck.setTooltip (tt ("Keeps the same perceived loudness as the input, whatever the settings", "Garde le même volume perçu qu'à l'entrée, quels que soient les réglages"));
    tubes.setTooltip (tt ("Drag up on the tubes for more saturation", "Glisse vers le haut sur les lampes pour plus de saturation"));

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
    prevBtn.setTooltip (tt ("Previous preset", "Preset précédent")); nextBtn.setTooltip (tt ("Next preset", "Preset suivant"));

    aBtn.onClick = [this] { proc.selectAB (0); };
    bBtn.onClick = [this] { proc.selectAB (1); };
    aBtn.setTooltip (tt ("Setting A (compare two settings)", "Réglage A (compare deux réglages)"));
    bBtn.setTooltip (tt ("Setting B (compare two settings)", "Réglage B (compare deux réglages)"));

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
    undoBtn.setTooltip (tt ("Undo", "Annuler")); redoBtn.setTooltip (tt ("Redo", "Rétablir"));

    bypassBtn.setClickingTogglesState (true);
    bypassBtn.accent = col::cyan;
    bypassAttach = std::make_unique<juce::ButtonParameterAttachment> (*pr.apvts.getParameter (pid::bypass), bypassBtn, &pr.undo);
    bypassBtn.setTooltip (tt ("Listen to the original sound (same latency, no offset)", "Écoute le son d'origine (même latence, sans décalage)"));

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
        neonText (g, proc.isAssistRunning() ? tr ("LISTENING…", "ÉCOUTE…") : juce::String ("AI ASSIST"),
                  r.withTrimmedLeft (34), juce::Justification::centredLeft, juce::Colour (0xffffb357));
    };
    assistBtn.onClick = [this] { proc.startAssist(); toast = tr ("AI Assist listens to your voice for 6 seconds: start playback.", "AI Assist écoute ta voix pendant 6 secondes : lance la lecture."); toastUntil = proc.clock() + 7000; };
    assistBtn.setTooltip (tt ("Listens to your voice for 6 seconds, then sets every module automatically", "Écoute ta voix 6 secondes puis règle tous les modules automatiquement"));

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
    presetBtn.setTooltip (tt ("Choose a preset", "Choisir un preset"));

    scaleBtn.drawContent = [this] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (r, 6.0f);
        const int idx = (int) proc.apvts.getRawParameterValue (pid::tuneScale)->load();
        const bool on = idx > 0;
        if (on) neonBox (g, r, 6.0f, col::cyan, 0.7f);
        else { g.setColour (juce::Colours::white.withAlpha (0.16f)); g.drawRoundedRectangle (r, 6.0f, 1.0f); }
        g.setColour (on ? col::cyan : juce::Colour (0xffc8cedb)); g.setFont (font (13.0f, W::semibold));
        juce::String txt = idx == 1 ? juce::String ("CHROM") : on ? t2f::scaleNames()[idx] : L ("SCALE");
        if (idx == 26)
            txt = t2f::keyNames()[(int) proc.apvts.getRawParameterValue (pid::tuneKey)->load()] + " "
                + t2f::tuneTypesShort()[(int) proc.apvts.getRawParameterValue (pid::tuneType)->load()];
        g.drawFittedText (txt, r.withTrimmedRight (12).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        juce::Path p; const float x = r.getRight() - 10, y = r.getCentreY();
        p.startNewSubPath (x - 3, y - 2); p.lineTo (x, y - 5); p.lineTo (x + 3, y - 2);
        p.startNewSubPath (x - 3, y + 2); p.lineTo (x, y + 5); p.lineTo (x + 3, y + 2);
        g.strokePath (p, juce::PathStrokeType (1.2f));
    };
    scaleBtn.onClick = [this]
    {
        auto panel = std::make_unique<PitchProPanel> (proc.apvts);
        juce::CallOutBox::launchAsynchronously (std::move (panel), scaleBtn.getScreenBounds(), nullptr);
    };
    scaleBtn.setTooltip (tt ("Auto-pitch key, scale, retune speed and humanize", "Gamme de l'auto-tune (OFF = désactivé)"));

    voicesBtn.drawContent = [this] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (r, 6.0f);
        const int v = juce::roundToInt (proc.apvts.getRawParameterValue (pid::dblVoices)->load());
        if (v > 0) neonBox (g, r, 6.0f, col::cyan, 0.7f);
        else { g.setColour (juce::Colours::white.withAlpha (0.16f)); g.drawRoundedRectangle (r, 6.0f, 1.0f); }
        g.setColour (v > 0 ? col::cyan : juce::Colour (0xffc8cedb)); g.setFont (font (14.0f, W::medium));
        g.drawText (v == 0 ? L ("VOICES") : juce::String (v) + " " + (v > 1 ? L ("VOICES") : L ("VOICE")), r, juce::Justification::centred);
    };
    voicesBtn.onClick = [this]
    {
        auto* prm = proc.apvts.getParameter (pid::dblVoices);
        const int v = (juce::roundToInt (prm->convertFrom0to1 (prm->getValue())) + 1) % 5;
        proc.undo.beginNewTransaction();
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v)); prm->endChangeGesture();
    };
    voicesBtn.setTooltip (tt ("Doubler voice count (click to change)", "Nombre de voix du doubler (clic pour changer)"));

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
    dynBtn.setTooltip (tt ("Dynamic mode: the EQ only acts when needed", "Mode dynamique : l'EQ n'agit que quand c'est nécessaire"));
    shelfBtn.setTooltip (tt ("Shelf air band (otherwise bell)", "Bande d'air en plateau (sinon en cloche)"));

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
    settingsBtn.setTooltip (tt ("Settings: quality, interface size, language", "Réglages : qualité, taille de l'interface"));

    osBtn.drawContent = [this] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const int os = (int) proc.apvts.getRawParameterValue (pid::oversampling)->load();
        g.setFont (font (17.0f, W::medium)); g.setColour (juce::Colour (0xffc8cedb));
        g.drawText (tr ("⇄  OVERSAMPLING:", "⇄  SURÉCHANT. :"), r, juce::Justification::centredLeft);
        g.setFont (font (17.0f, W::bold));
        neonText (g, t2f::osChoices[os], r.withTrimmedLeft (162), juce::Justification::centredLeft, col::cyan);
    };
    osBtn.onClick = [this]
    {
        auto* prm = proc.apvts.getParameter (pid::oversampling);
        const int os = (juce::roundToInt (prm->convertFrom0to1 (prm->getValue())) + 1) % 4;
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) os)); prm->endChangeGesture();
    };
    osBtn.setTooltip (tt ("Saturation quality (click to change): 4X recommended", "Qualité de la saturation (clic pour changer) : 4X recommandé"));

    osBtn.flat = true;   // pas de fond : simple texte cliquable

    inMeter.minDb = outMeter.minDb = -48.0f; inMeter.maxDb = outMeter.maxDb = 0.0f;
    lufsShort.minDb = lufsMomentary.minDb = -36.0f; lufsShort.maxDb = lufsMomentary.maxDb = 6.0f;
    lufsShort.border = lufsMomentary.border = true;

    // taille de l'interface : redimensionnable, proportions fixes
    setResizable (true, true);
    setResizeLimits ((int) (baseW * 0.4f), (int) (baseH * 0.4f), baseW, baseH);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / baseH);
    uiScale = juce::jlimit (0.4f, 1.0f, (float) (double) proc.apvts.state.getProperty ("uiScale", 0.65));
    langIndex() = juce::jlimit (0, 1, (int) proc.apvts.state.getProperty ("lang", langIndex().load()));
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

void T2FMasterMixEditor::setLanguage (int l)
{
    langIndex() = l;
    proc.apvts.state.setProperty ("lang", l, nullptr);
    background.repaint();
    root.repaint();
    aiPanel.repaint();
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
    for (int i = 0; i < 4; ++i) os.addItem (10 + i, t2f::osChoices[i] + (i == 2 ? tr ("  (recommended)", "  (recommandé)") : juce::String()), true, cur == i);
    for (int pct : { 50, 65, 80, 100 }) size.addItem (100 + pct, juce::String (pct) + " %", true, std::abs (uiScale * 100 - pct) < 1);
    m.addSectionHeader ("T2F MASTER MIX v2.0");
    m.addSubMenu (tr ("Quality (oversampling)", "Qualité (sur-échantillonnage)"), os);
    m.addSubMenu (tr ("Interface size", "Taille de l'interface"), size);
    juce::PopupMenu lang;
    lang.addItem (200, juce::String::fromUTF8 ("Français"), true, ! isEnglish());
    lang.addItem (201, "English", true, isEnglish());
    m.addSubMenu ("Langue / Language", lang);
    m.addSeparator();
    m.addItem (1, tr ("Current latency: ", "Latence actuelle : ") + juce::String (proc.getTotalLatency() * 1000.0 / std::max (1.0, proc.getCurrentSampleRate()), 1) + " ms", false, false);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&settingsBtn), [this] (int r)
    {
        if (r >= 10 && r < 14)
        {
            auto* prm = proc.apvts.getParameter (pid::oversampling);
            prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (r - 10))); prm->endChangeGesture();
        }
        else if (r == 200 || r == 201) setLanguage (r - 200);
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

    // étiquettes des potards du compresseur
    g.setFont (font (13.0f, W::condensed)); g.setColour (col::label);
    {
        const char* cl[4][2] = { { "RATIO", "RATIO" }, { "ATTACK", "ATTAQUE" }, { "RELEASE", "RELÂCHE" }, { "MIX", "MIX" } };
        const float cx[4] = { 240, 325, 410, 495 };
        for (int i = 0; i < 4; ++i) g.drawText (tr (cl[i][0], cl[i][1]), juce::Rectangle<float> (cx[i] - 42, 1110, 84, 16), juce::Justification::centred);
    }
    // latence réelle
    g.setFont (font (17.0f, W::medium));
    g.setColour (juce::Colour (0xffc8cedb));
    g.drawText (tr ("◷  LATENCY:", "◷  LATENCE :"), juce::Rectangle<float> (1532, 1104, 120, 28), juce::Justification::centredLeft);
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
            neonText (g, tr ("FREE VERSION", "VERSION GRATUITE"), r, juce::Justification::centredLeft, col::cyan, 0.7f);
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
    constexpr int colXs[5] = { 30, 407, 784, 1161, 1538 };
    constexpr int colW = 355;
    const juce::Colour colAccent[5] = { juce::Colour (0xff3fe0e6), juce::Colour (0xffb06cff), juce::Colour (0xff3aa8ff), juce::Colour (0xffffa53a), juce::Colour (0xffff4fc4) };
    // colonnes 5..7 (page 2) : tape stop, auto-pan, refrain — dessinées aux places 0..2
    inline int colX (int c) { return colXs[c < 5 ? c : c - 5]; }
    inline juce::Colour accentOf (int c)
    {
        static const juce::Colour extra[3] = { juce::Colour (0xffffd84a), juce::Colour (0xff5ef2a0), juce::Colour (0xffe8ecf4) };
        return c < 5 ? colAccent[juce::jlimit (0, 4, c)] : extra[juce::jlimit (0, 2, c - 5)];
    }
    // « ANGLAIS|FRANÇAIS » → texte de la langue choisie
    inline juce::String bi (const juce::String& s) { const int i = s.indexOfChar ('|'); return i < 0 ? s : (t2f::ui::isEnglish() ? s.substring (0, i) : s.substring (i + 1)); }
}

T2FMasterMixEditor::AiFxPanel::AiFxPanel (T2FMasterMixEditor& e) : ed (e)
{
    auto& s = ed.proc.apvts;
    // potards : colonne, centre x relatif, centre y (maquette)
    kspec = {
        { pid::bvDecay,  "SIZE|TAILLE",  0, 0 }, { pid::bvTone,  "TONE|COULEUR", 0, 1 }, { pid::bvLevel, "LEVEL|VOLUME", 0, 2 },
        { pid::rvReverb, "REVERB|RÉVERB", 1, 3 }, { pid::rvLevel, "LEVEL|VOLUME", 1, 4 },
        { pid::ecFeedback, "FEEDBACK|FEEDBACK", 2, 0 }, { pid::ecLevel, "LEVEL|VOLUME", 2, 1 }, { pid::ecTimeMs, "FREE TIME|TEMPS LIBRE", 2, 2 },
        { pid::ecLowCut, "LOW CUT|COUPE-BAS", 2, 5 }, { pid::ecHighCut, "HIGH CUT|COUPE-HAUT", 2, 6 },
        { pid::stRepeats, "REPEATS|RÉPÉTITIONS", 3, 0 }, { pid::stDecay, "FEEDBACK|FEEDBACK", 3, 1 }, { pid::stLevel, "LEVEL|VOLUME", 3, 2 },
        // page 2 : TAPE STOP (5), AUTO-PAN (6), REFRAIN (7)
        { pid::tsCurve, "CURVE|COURBE", 5, 7 }, { pid::panDepth, "DEPTH|PROFONDEUR", 6, 7 },
        { pid::refSpread, "+ SPREAD|+ VOIX", 7, 0 }, { pid::refReverb, "+ REVERB|+ RÉVERB", 7, 1 }, { pid::refWidth, "+ WIDTH|+ ESPACE", 7, 2 },
        { pid::refAir, "+ AIR|+ AIR", 7, 5 }, { pid::refDrive, "+ DRIVE|+ SATURATION", 7, 6 },
        { pid::aiAmount, "INTENSITY|INTENSITÉ", -1, 0 },
    };
    for (auto& k : kspec)
    {
        auto* kn = knobs.add (new ImageKnob (s, k.id, knobImage (k.id == pid::aiAmount ? kBig : kSmall), ImageKnob::Ring::neon));
        if (k.col >= 0) kn->setAccent (accentOf (k.col));
        kn->onGestureStart = [this] { ed.proc.undo.beginNewTransaction(); };
        addAndMakeVisible (kn);
    }
    auto pick = [&] (const char* id, int c, int row)
    {
        pickerSpec.push_back ({ id, { colX (c) + 112, Yi (626.0f + row * 56.0f) - 20, 225, 40 } });
        pickerCol.push_back (c);
        addAndMakeVisible (pickers.add (new ChoicePicker (s, id, accentOf (c))));
    };
    pick (pid::tsLen, 5, 0);
    pick (pid::panDiv, 6, 0);
    pick (pid::bvMode, 0, 0);   pick (pid::bvLength, 0, 1);
    pick (pid::rvMode, 1, 0);   pick (pid::rvLength, 1, 1); pick (pid::rvPosition, 1, 2);
    pick (pid::ecMode, 2, 0);   pick (pid::ecStyle, 2, 1);  pick (pid::ecDiv, 2, 2);
    pick (pid::stTarget, 3, 0); pick (pid::stDiv, 3, 1);    pick (pid::stFx, 3, 2);
    pickerSpec.push_back ({ pid::aiRate, { 690, Yi (232.0f), 366, 46 } });
    pickerCol.push_back (-1);
    addAndMakeVisible (pickers.add (new ChoicePicker (s, pid::aiRate, col::cyan)));

    auto chk = [&] (const char* id, const juce::String& cap, juce::Rectangle<int> r, NeonCheck::Style stl, juce::Colour a, float size, bool title, int colNo = -1)
    {
        checkRects.push_back (r);
        checkCol.push_back (colNo);
        auto* c = checks.add (new NeonCheck (s, id, cap, stl));
        c->accent = a; c->textSize = size; c->titleStyle = title;
        addAndMakeVisible (c);
    };
    chk (pid::aiOn, "ENABLE AI FX", { 47, Yi (255.0f) - 18, 300, 36 }, NeonCheck::Style::toggle, col::pink, 21.0f, false);
    const char* titles[] = { "BACKVERB", "REVERSE", "ECHO", "STUTTER" };
    const char* ids[] = { pid::bvOn, pid::rvOn, pid::ecOn, pid::stOn };
    for (int c = 0; c < 4; ++c)
        chk (ids[c], titles[c], { colXs[c] + 18, Yi (555.0f) - 18, 196, 36 }, NeonCheck::Style::check, colAccent[c], 24.0f, true, c);
    chk (pid::panOn, "AUTO-PAN", { colX (6) + 18, Yi (555.0f) - 18, 196, 36 }, NeonCheck::Style::check, accentOf (6), 24.0f, true, 6);
    const char* trigIds[] = { pid::bvTrig, pid::rvTrig, pid::ecTrig, pid::stTrig, pid::radioTrig, pid::tsTrig, pid::panTrig, pid::refTrig };
    for (int c = 0; c < 8; ++c)
    {
        auto* b = trig.add (new ParamPill (s, trigIds[c], "TRIGGER"));
        b->accent = accentOf (c);
        b->setTooltip (tt ("Turn it on (or draw its automation) where you want the effect. It also works when the effect's box is unticked.",
                           "Allume ce bouton (ou dessine son automation) là où tu veux l'effet. Marche même si la case de l'effet est décochée."));
        addAndMakeVisible (b);
    }

    // ---- page RADIO
    radioCheck = std::make_unique<NeonCheck> (s, pid::radioOn, "RADIO", NeonCheck::Style::check);
    radioCheck->accent = colAccent[4]; radioCheck->textSize = 24.0f; radioCheck->titleStyle = true;
    radioCheck->setTooltip (tt ("Ticked: radio voice on the whole song. For some parts only, use TRIGGER or the FX TRACK. Works even without ENABLE AI FX.",
                                "Coché : la voix radio sur tout le morceau. Pour certains passages seulement, utilise DÉCLENCHER ou la PISTE FX. Marche même sans ACTIVER AI FX."));
    addAndMakeVisible (*radioCheck);
    radioPicker = std::make_unique<ChoicePicker> (s, pid::radioType, colAccent[4]);
    addAndMakeVisible (*radioPicker);
    radioKnobIds = { pid::radioMix, pid::radioDrive, pid::radioNoise };
    radioKnobLabels = { "AMOUNT|DOSAGE", "DRIVE|SATURATION", "NOISE|BRUIT" };
    for (auto& id : radioKnobIds)
    {
        auto* kn = radioKnobs.add (new ImageKnob (s, id, knobImage (kSmall), ImageKnob::Ring::neon));
        kn->setAccent (colAccent[4]);
        kn->onGestureStart = [this] { ed.proc.undo.beginNewTransaction(); };
        addAndMakeVisible (kn);
    }

    // ---- PISTE FX (effets posés à la main sur les mesures) / détection IA
    trackView = std::make_unique<FxTrackView> (ed.proc.fxTrack);
    addAndMakeVisible (*trackView);
    tabTrack.accent = col::pink; tabDetect.accent = col::cyan;
    radioCheck->setName ("radio");
    for (auto* b : { &tabTrack, &tabDetect, &followBtn, &zoomOut, &zoomIn, &clearBtn }) addAndMakeVisible (b);
    tabTrack.onClick = [this] { setPage (0); };
    tabDetect.onClick = [this] { setPage (1); };
    followBtn.accent = col::cyan;
    followBtn.onClick = [this] { trackView->follow = ! trackView->follow; followBtn.lit = trackView->follow; followBtn.repaint(); };
    zoomOut.onClick = [this] { trackView->zoom (1.4); };
    zoomIn.onClick = [this] { trackView->zoom (1.0 / 1.4); };
    clearBtn.onClick = [this]
    {
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, tr ("FX TRACK", "PISTE FX"),
            tr ("Clear every effect block from the track?", "Effacer tous les blocs d'effets de la piste ?"), tr ("Clear", "Effacer"), tr ("Cancel", "Annuler"), this,
            juce::ModalCallbackFunction::create ([this] (int r) { if (r == 1) trackView->clearAll(); }));
    };
    tabTrack.setTooltip (tt ("Draw your effects on the song's bars: the plugin triggers them during playback", "Pose tes effets sur les mesures du morceau : le plugin les déclenche pendant la lecture"));
    followBtn.setTooltip (tt ("The track follows the playhead", "La piste suit la tête de lecture"));
    setPage (0);
    chk (pid::ecSync, "SYNC TEMPO", { colXs[2] + 23, Yi (785.0f) - 14, 160, 28 }, NeonCheck::Style::check, colAccent[2], 18.0f, false, 2);
    chk (pid::ecPingPong, "PING-PONG", { colXs[2] + 190, Yi (785.0f) - 14, 160, 28 }, NeonCheck::Style::check, colAccent[2], 18.0f, false, 2);
    chk (pid::ecDuck, "DUCKING", { colXs[2] + 23, Yi (814.0f) - 14, 160, 28 }, NeonCheck::Style::check, colAccent[2], 18.0f, false, 2);
    // onglets des colonnes : effets voix / tape stop, auto-pan, refrain
    tabVoice.accent = col::cyan; tabCreative.accent = juce::Colour (0xffffd84a);
    for (auto* b : { &tabVoice, &tabCreative }) addAndMakeVisible (b);
    tabVoice.onClick = [this] { setColPage (0); };
    tabCreative.onClick = [this] { setColPage (1); };
    setColPage (0);
    juce::ignoreUnused (closeBtn);
}

void T2FMasterMixEditor::AiFxPanel::resized()
{
    // positions des potards (centre x relatif à la colonne, centre y de la maquette)
    struct Pos { float x, y; };
    const Pos slots[8] = { { 63, 880 }, { 178, 880 }, { 293, 880 }, { 120, 880 }, { 235, 880 }, { 120, 1032 }, { 235, 1032 }, { 178, 880 } };
    for (int i = 0; i < (int) kspec.size(); ++i)
    {
        auto& k = kspec[(size_t) i];
        if (k.col < 0) { const int d = 152; knobs[i]->setBounds (1305 - d / 2, Yi (235.0f) - d / 2, d, d); continue; }
        auto p = slots[k.row];
        const int d = 100;
        knobs[i]->setBounds (colX (k.col) + juce::roundToInt (p.x) - d / 2, Yi (p.y) - d / 2, d, d);
    }
    for (int i = 0; i < pickers.size(); ++i) pickers[i]->setBounds (pickerSpec[(size_t) i].second);
    for (int i = 0; i < checks.size(); ++i) checks[i]->setBounds (checkRects[(size_t) i]);
    trackView->setBounds (47, Yi (340.0f), 1834, Yi (482.0f) - Yi (340.0f));
    tabTrack.setBounds (47, Yi (318.0f) - 14, 140, 28);
    tabDetect.setBounds (195, Yi (318.0f) - 14, 160, 28);
    clearBtn.setBounds (1881 - 150, Yi (318.0f) - 14, 150, 28);
    zoomIn.setBounds (1881 - 150 - 46, Yi (318.0f) - 14, 38, 28);
    zoomOut.setBounds (1881 - 150 - 92, Yi (318.0f) - 14, 38, 28);
    followBtn.setBounds (1881 - 150 - 92 - 118, Yi (318.0f) - 14, 110, 28);
    for (int c = 0; c < trig.size(); ++c) trig[c]->setBounds (colX (c) + 218, Yi (555.0f) - 17, 122, 34);
    tabVoice.setBounds (30, Yi (491.0f), 170, 26);
    tabCreative.setBounds (208, Yi (491.0f), 360, 26);
    radioCheck->setBounds (colXs[4] + 18, Yi (555.0f) - 18, 196, 36);
    radioPicker->setBounds (colXs[4] + 112, Yi (626.0f) - 20, 225, 40);
    for (int i = 0; i < radioKnobs.size(); ++i) radioKnobs[i]->setBounds (colXs[4] + juce::roundToInt (slots[i].x) - 50, Yi (880.0f) - 50, 100, 100);
}

void T2FMasterMixEditor::AiFxPanel::setColPage (int p)
{
    colPage = p;
    auto onPage = [p] (int c) { return c < 0 || (p == 0 ? c < 5 : c >= 5); };
    for (int i = 0; i < (int) kspec.size(); ++i) knobs[i]->setVisible (onPage (kspec[(size_t) i].col));
    for (int i = 0; i < pickers.size(); ++i) pickers[i]->setVisible (onPage (pickerCol[(size_t) i]));
    for (int i = 0; i < checks.size(); ++i) checks[i]->setVisible (onPage (checkCol[(size_t) i]));
    for (int c = 0; c < trig.size(); ++c) trig[c]->setVisible (onPage (c));
    radioCheck->setVisible (p == 0); radioPicker->setVisible (p == 0);
    for (auto* k : radioKnobs) k->setVisible (p == 0);
    tabVoice.lit = p == 0; tabCreative.lit = p == 1;
    tabVoice.repaint(); tabCreative.repaint();
    repaint();
}

void T2FMasterMixEditor::AiFxPanel::setPage (int p)
{
    page = p;
    const bool tr = page == 0;
    trackView->setVisible (tr);
    for (auto* b : { &followBtn, &zoomOut, &zoomIn, &clearBtn }) b->setVisible (tr);
    tabTrack.lit = tr; tabDetect.lit = ! tr;
    followBtn.lit = trackView->follow;
    for (auto* b : { &tabTrack, &tabDetect, &followBtn }) b->repaint();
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
    g.drawText (tr ("AUTOMATIC EFFECTS  •  the AI finds your phrases and places effects at the right spot", "EFFETS AUTOMATIQUES  •  l'IA repère les phrases et place les effets au bon endroit"),
                juce::Rectangle<float> (182, Y (172), 1100, 32), juce::Justification::centredLeft);
    g.setFont (font (20.0f, W::semibold)); g.setColour (col::label);
    g.drawText (tr ("FREQUENCY:", "FRÉQUENCE :"), juce::Rectangle<float> (520, Y (255) - 16, 160, 32), juce::Justification::centredRight);
    g.setFont (font (21.0f, W::semibold)); g.setColour (col::text);
    g.drawText (tr ("INTENSITY", "INTENSITÉ"), juce::Rectangle<float> (1385, Y (235) - 16, 200, 32), juce::Justification::centredLeft);

    g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (juce::Rectangle<float> (47, Y (306), 1834, 1.2f));
    g.setFont (font (20.0f, W::semibold)); g.setColour (col::label);
    // ---- affichage des phrases et des effets placés (onglet DÉTECTION IA)
    if (page == 1)
    {
        const juce::Rectangle<float> wb (47, Y (342), 1834, Y (480) - Y (342));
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
        const juce::String names[4] = { "[BACKVERB]", "[REVERSE]", tr ("[ECHO]", "[ÉCHO]"), "[STUTTER]" };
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
            if (m.type < 0 || m.type > 4) continue;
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
            g.drawText (tr ("COMING UP (AI is preparing)", "À VENIR (l'IA prépare)"), juce::Rectangle<float> (xp + 10, wb.getBottom() - 22, 260, 18), juce::Justification::centredLeft);
        }
        if (! any || ! ed.proc.apvts.getRawParameterValue (pid::aiOn)->load())
        {
            g.setFont (font (17.0f, W::medium)); g.setColour (col::dim);
            g.drawText (tr ("Turn on AI FX and press play: the effects placed by the AI show up here", "Active AI FX et lance la lecture : les effets placés par l'IA s'affichent ici"), wb, juce::Justification::centred);
        }
    }

    // ---- colonnes : page 0 = 5 effets voix, page 1 = tape stop / auto-pan / refrain (+ aide)
    {
        static const char* subs[8] = {
            "reverse reverb rising before the phrase|réverb inversée qui monte avant la phrase",
            "the word played backwards|le mot rejoué à l'envers",
            "tempo echo on the end of the phrase|écho au tempo sur la fin de phrase",
            "chopped voice « c-c-c-c'mon »|voix hachée « c-c-c-c'est »",
            "your voice through a radio, phone…|ta voix dans un poste : radio, téléphone…",
            "playback slows down to a stop|la lecture ralentit jusqu'à l'arrêt",
            "rhythmic left-right panning|panoramique gauche-droite au tempo",
            "the voice opens up in the chorus|la voix s'ouvre dans le refrain" };
        static const char* labels[8][3] = { { "MODE|MODE", "LENGTH|LONGUEUR", "" }, { "MODE|MODE", "LENGTH|LONGUEUR", "POSITION|POSITION" },
                                            { "MODE|MODE", "STYLE|STYLE", "DIVISION|DIVISION" }, { "TARGET|CIBLE", "DIVISION|DIVISION", "FX|FX" }, { "TYPE|TYPE", "", "" },
                                            { "LENGTH|LONGUEUR", "", "" }, { "DIVISION|DIVISION", "", "" }, { "", "", "" } };
        const int c0 = colPage == 0 ? 0 : 5, c1 = colPage == 0 ? 5 : 8;
        for (int c = c0; c < c1; ++c)
        {
            const auto a = accentOf (c);
            const juce::Rectangle<float> cb ((float) colX (c), Y (519), (float) colW, Y (1114) - Y (519));
            juce::ColourGradient fill (a.withAlpha (0.20f).overlaidWith (juce::Colour (0x00000000)), 0, cb.getY(), a.withAlpha (0.07f), 0, cb.getBottom(), false);
            g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (cb, 18.0f);
            g.setGradientFill (fill); g.fillRoundedRectangle (cb, 18.0f);
            neonBox (g, cb, 18.0f, a, 0.85f);
            if (c == 5 || c == 7)   // titres sans case (effets posés à la main seulement)
            {
                g.setFont (font (24.0f, W::bold)); g.setColour (a);
                g.drawText (c == 5 ? "TAPE STOP" : tr ("CHORUS", "REFRAIN"), juce::Rectangle<float> (cb.getX() + 22, Y (555.0f) - 18, 190, 36), juce::Justification::centredLeft);
            }
            g.setFont (font (17.0f, W::medium)); g.setColour (col::label);
            g.drawFittedText (bi (juce::String::fromUTF8 (subs[c])), juce::Rectangle<float> (cb.getX() + 20, Y (581) - 11, colW - 34, 22).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
            g.setFont (font (18.0f, W::medium)); g.setColour (col::label);
            for (int r = 0; r < 3; ++r)
                if (*labels[c][r]) g.drawFittedText (bi (juce::String::fromUTF8 (labels[c][r])), juce::Rectangle<float> (cb.getX() + 20, Y (626.0f + r * 56.0f) - 16, 92, 32).toNearestInt(),
                                                     juce::Justification::centredLeft, 1, 0.75f);
        }
        if (colPage == 1)
        {
            // aide : couplet / refrain et effets posés à la main
            const juce::Rectangle<float> hb ((float) colXs[3], Y (519), (float) (colXs[4] + colW - colXs[3]), Y (1114) - Y (519));
            g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (hb, 18.0f);
            g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (hb, 18.0f, 1.2f);
            g.setFont (font (26.0f, W::bold)); g.setColour (col::text);
            g.drawText (tr ("HOW IT WORKS", "MODE D'EMPLOI"), juce::Rectangle<float> (hb.getX() + 30, Y (560) - 18, hb.getWidth() - 60, 36), juce::Justification::centredLeft);
            const juce::String help = tr (
                "TAPE STOP: draw a TAPE STOP block on the FX TRACK (or turn TRIGGER on) just before a drop. The sound slows down to a stop, then stays silent until the end of the block.\n\n"
                "AUTO-PAN: ticked, the AI pans the ends of phrases to the tempo. Blocks on the FX TRACK pan exactly where you want.\n\n"
                "CHORUS: draw CHORUS blocks on the FX TRACK over your choruses. Outside = your normal settings (verse). Inside, the voice opens up smoothly (150 ms): "
                "wider doubler, more reverb and space, more air and drive, by the amounts set with these knobs.",
                "TAPE STOP : pose un bloc TAPE STOP sur la PISTE FX (ou allume DÉCLENCHER) juste avant un drop. Le son ralentit jusqu'à l'arrêt, puis reste muet jusqu'à la fin du bloc.\n\n"
                "AUTO-PAN : coché, l'IA fait voyager les fins de phrases gauche-droite au tempo. Les blocs de la PISTE FX le placent exactement où tu veux.\n\n"
                "REFRAIN : pose des blocs REFRAIN sur la PISTE FX sur tes refrains. En dehors = tes réglages normaux (couplet). Dedans, la voix s'ouvre en douceur (150 ms) : "
                "doubleur plus large, plus de réverb et d'espace, plus d'air et de saturation, des quantités réglées avec ces potards.");
            g.setFont (font (19.0f, W::medium)); g.setColour (col::label);
            g.drawFittedText (help, hb.reduced (30, 0).withTrimmedTop (Y (590) - hb.getY()).withTrimmedBottom (20).toNearestInt(), juce::Justification::topLeft, 20, 0.9f);
        }
        // étiquettes et valeurs des potards
        for (int i = 0; i < (int) kspec.size(); ++i)
        {
            const auto& k = kspec[(size_t) i];
            if (k.col < 0 || ! knobs[i]->isVisible()) continue;
            const auto b = knobs[i]->getBounds().toFloat();
            g.setFont (font (19.0f, W::semibold)); g.setColour (col::text);
            g.drawFittedText (bi (juce::String::fromUTF8 (k.label)), juce::Rectangle<float> (b.getCentreX() - 60, b.getBottom() - 6, 120, 22).toNearestInt(), juce::Justification::centred, 1, 0.75f);
            g.setFont (font (19.0f, W::semibold)); g.setColour (accentOf (k.col));
            g.drawText (ed.proc.apvts.getParameter (k.id)->getCurrentValueAsText(), juce::Rectangle<float> (b.getCentreX() - 80, b.getBottom() + 15, 160, 22), juce::Justification::centred);
        }
        if (colPage == 0)
            for (int i = 0; i < radioKnobs.size(); ++i)
            {
                const auto b = radioKnobs[i]->getBounds().toFloat();
                g.setFont (font (19.0f, W::semibold)); g.setColour (col::text);
                g.drawFittedText (bi (radioKnobLabels[i]), juce::Rectangle<float> (b.getCentreX() - 60, b.getBottom() - 6, 120, 22).toNearestInt(), juce::Justification::centred, 1, 0.75f);
                g.setColour (colAccent[4]);
                g.drawText (ed.proc.apvts.getParameter (radioKnobIds[i])->getCurrentValueAsText(), juce::Rectangle<float> (b.getCentreX() - 80, b.getBottom() + 15, 160, 22), juce::Justification::centred);
            }
    }
    {
        // aide : effets à la main (à droite de l'intensité)
        const juce::Rectangle<float> hb (1610, Y (170), 265, Y (296) - Y (170));
        g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (hb, 10.0f);
        g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (hb, 10.0f, 1.0f);
        g.setFont (font (17.0f, W::bold)); g.setColour (col::text);
        g.drawText (tr ("MANUAL EFFECTS", "EFFETS À LA MAIN"), hb.withHeight (30).translated (14, 6), juce::Justification::centredLeft);
        g.setFont (font (15.0f, W::medium)); g.setColour (col::label);
        g.drawFittedText (tr ("Drag in the FX TRACK to put an effect on your bars, or turn TRIGGER on. FREQUENCY « Manual »: only your effects.",
                              "Glisse dans la PISTE FX pour poser un effet sur tes mesures, ou allume DÉCLENCHER. FRÉQUENCE « Manuel » : seulement tes effets."),
                          hb.reduced (14, 0).withTrimmedTop (36).withTrimmedBottom (8).toNearestInt(), juce::Justification::topLeft, 4, 0.9f);
    }
    // ---- barre d'état
    {
        g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (juce::Rectangle<float> (0, Y (1128), (float) baseW, 1.0f));
        const auto& p = ed.proc;
        const juce::String os = t2f::osChoices[juce::jlimit (0, 3, p.getOversampling())];
        const juce::String lat = juce::String (p.getTotalLatency() * 1000.0 / std::max (1.0, p.getCurrentSampleRate()), 1) + " ms";
        juce::AttributedString as;
        auto add = [&] (const juce::String& t, juce::Colour c) { as.append (t, font (16.0f, W::medium), c); };
        add (tr ("OVERSAMPLING: ", "SURÉCHANTILLONNAGE : "), col::label); add (os, col::cyan); add (tr ("   |   LATENCY: ", "   |   LATENCE : "), col::label); add (lat, col::cyan);
        add (tr ("  (COMPENSATED)   |   ", "  (COMPENSÉE)   |   "), col::label);
        add ("AUTO-GAIN", p.apvts.getRawParameterValue (pid::autoGain)->load() > 0.5f ? col::text : col::dim);
        add ("   |   ", col::label);
        add ("LIVE MONITOR", p.apvts.getRawParameterValue (pid::liveMonitor)->load() > 0.5f ? col::cyan : col::dim);
        as.setJustification (juce::Justification::centredRight);
        as.draw (g, juce::Rectangle<float> (900, Y (1141) - 12, 998, 24));
    }
}

std::unique_ptr<juce::Component> T2FMasterMixEditor::makePitchPanel (juce::AudioProcessorValueTreeState& s)
{
    return std::make_unique<PitchProPanel> (s);
}
