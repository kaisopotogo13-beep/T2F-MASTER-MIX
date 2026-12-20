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
    {
        auto& s = pr.apvts;
        auto pill = [&] (std::unique_ptr<ValuePill>& p, const char* id, const juce::String& lab, juce::Colour c, juce::Rectangle<int> r, const char* en, const char* fr)
        {
            p = std::make_unique<ValuePill> (s, id, lab, c);
            p->setTooltip (tt (en, fr));
            p->setBounds (r);
            root.addAndMakeVisible (*p);
        };
        pill (satMixPill, pid::satMix, "MIX", col::orange, { 1678, 426, 100, 22 },
              "Saturation MIX: blends the saturated voice with the clean voice (drag, double-click = 100 %)",
              "MIX de la saturation : mélange la voix saturée et la voix propre (glisse, double-clic = 100 %)");
        pill (spaceMixPill, pid::spaceMix, "MIX", col::cyan, { 1632, 483, 112, 24 },
              "Vocal Space MIX: dry / wet of the whole reverb + delay block",
              "MIX de l'Espace vocal : sec / traité de tout le bloc réverb + écho");
        pill (dblMixPill, pid::dblMix, "MIX", col::purple, { 1610, 702, 84, 22 },
              "Doubler MIX: how much of the doubled voices you hear",
              "MIX du doubleur : la quantité de voix doublées");
        pill (unmaskPill, pid::unmask, "UNMASK", col::cyan, { 872, 966, 250, 28 },
              "UNMASK: route your beat to the plugin's SIDECHAIN input (FL Studio: mixer, sidechain to this track). When the beat fills the 1-4 kHz zone while you sing, the voice presence opens up (up to +5 dB) so it cuts through without getting louder.",
              "UNMASK : envoie ton instru dans l'entrée SIDECHAIN du plugin (FL Studio : table de mixage, « Sidechain to this track »). Quand l'instru remplit la zone 1-4 kHz pendant que tu chantes, la présence de la voix s'ouvre (jusqu'à +5 dB) : elle perce sans monter le volume.");
        unmaskPill->glow = [this] { return proc.unmaskBoostDb() / 5.0f; };
        pill (riderPill, pid::rider, "RIDER", col::cyan, { 252, 266, 94, 22 },
              "VOCAL RIDER (auto-leveler): every word comes out at the same level, quiet words up to +8 dB, shouted ones down to -6 dB. Only while you sing: breaths and silences are never pushed up.",
              "VOCAL RIDER (niveleur auto) : chaque mot ressort au même niveau, les mots bas jusqu'à +8 dB, les mots criés jusqu'à -6 dB. Seulement quand tu chantes : les souffles et les silences ne sont jamais remontés.");
        riderPill->glow = [this] { return std::abs (proc.riderGainDb()) / 6.0f; };
        unmaskPill->extra = [this] { return proc.sidechainConnected.load() ? juce::String ("SC") : juce::String::fromUTF8 ("SC ✕"); };
        routing = std::make_unique<RoutingBar> (s, pid::chainOrder);
        routing->title = tr ("CHAIN", "CHAÎNE");
        routing->setTooltip (tt ("Processing order: drag a block to move it (no click in the sound). Double-click = factory order.",
                                 "Ordre du traitement : glisse un bloc pour le déplacer (aucun clic dans le son). Double-clic = ordre d'usine."));
        routing->setBounds (34, 906, 772, 36);
        root.addAndMakeVisible (*routing);
    }
    root.addAndMakeVisible (licenseBtn);
    licenseBtn.flat = true;
    licenseBtn.onClick = [this] { licensePanel.open(); };
    licenseBtn.setTooltip (tt ("License: activate T2F MASTER MIX", "Licence : activer T2F MASTER MIX"));
    // onglets MAIN / AI FX
    root.addAndMakeVisible (aiBtn);
    root.addAndMakeVisible (mainBtn);
    aiBtn.accent = col::pink; mainBtn.accent = col::cyan;
    aiBtn.onClick = [this] { openAiPanel(); };
    mainBtn.onClick = [this] { aiPanel.setVisible (false); };
    mainBtn.setTooltip (tt ("Main vocal suite", "Suite vocale principale"));
    // langue FR / EN dans l'en-tête
    for (auto* b : { &frBtn, &enBtn }) { b->accent = col::cyan; root.addAndMakeVisible (b); }
    frBtn.onClick = [this] { setLanguage (0); };
    enBtn.onClick = [this] { setLanguage (1); };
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

    // logiciel autonome : barre Voix / Prod / lecture / export en haut (jamais dans le VST3 / AU)
    if (proc.engine.isEnabled())
    {
        sbar = std::make_unique<t2f::ui::StandaloneBar> (proc);
        addAndMakeVisible (*sbar);
    }
    // taille de l'interface : redimensionnable, proportions fixes
    setResizable (true, true);
    setResizeLimits ((int) (baseW * 0.4f), (int) (fullH() * 0.4f), baseW, fullH());
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / fullH());
    uiScale = juce::jlimit (0.4f, 1.0f, (float) (double) proc.apvts.state.getProperty ("uiScale", 0.65));
    langIndex() = juce::jlimit (0, 1, (int) proc.apvts.state.getProperty ("lang", langIndex().load()));
    setSize ((int) (baseW * uiScale), (int) (fullH() * uiScale));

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
    if (routing != nullptr) routing->title = tr ("CHAIN", "CHAÎNE");
    background.repaint();
    root.repaint();
    aiPanel.buildInspector();
    for (auto* c : aiPanel.cards) c->repaint();
    aiPanel.repaint();
}

void T2FMasterMixEditor::setUiScale (float s)
{
    uiScale = s;
    proc.apvts.state.setProperty ("uiScale", s, nullptr);
    setSize ((int) (baseW * s), (int) (fullH() * s));
}

//==============================================================================
void T2FMasterMixEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    root.setBounds (0, 0, baseW, baseH);
    root.setTransform (juce::AffineTransform::scale (s).translated (0.0f, (float) topH() * s));
    if (sbar != nullptr)
    {
        sbar->setBounds (0, 0, baseW, t2f::ui::StandaloneBar::barH);
        sbar->setTransform (juce::AffineTransform::scale (s));
    }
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
    mainBtn.setBounds (1262, 118, 54, 34);
    aiBtn.setBounds (1320, 118, 58, 34);
    frBtn.setBounds (492, 116, 44, 28);
    enBtn.setBounds (540, 116, 44, 28);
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
    if (unmaskPill != nullptr) unmaskPill->repaint();
    if (riderPill != nullptr) riderPill->repaint();
    overlay.repaint();
    if (++licenseTick % 60 == 0) updateLicenseButton();
    if (aiPanel.isVisible() && licenseTick % 2 == 0) aiPanel.repaint();
    { const bool on = aiPanel.isVisible(); if (aiBtn.lit != on || mainBtn.lit == on) { aiBtn.lit = on; mainBtn.lit = ! on; aiBtn.repaint(); mainBtn.repaint(); } }
    { const bool en = isEnglish(); if (enBtn.lit != en || frBtn.lit == en) { enBtn.lit = en; frBtn.lit = ! en; enBtn.repaint(); frBtn.repaint(); } }
}

//==============================================================================
void T2FMasterMixEditor::showPresetMenu()
{
    juce::PopupMenu m;
    // les 8 presets d'usine d'abord, prêts à l'emploi ; les autres dans « Plus de presets »
    m.addSectionHeader (tr ("FACTORY PRESETS", "PRESETS D'USINE"));
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        if (T2FMasterMixProcessor::presetCategory (i) == "USINE")
            m.addItem (i + 1, proc.getProgramName (i), true, i == proc.currentPreset);
    m.addSeparator();
    juce::StringArray cats;
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        if (T2FMasterMixProcessor::presetCategory (i) != "USINE") cats.addIfNotAlreadyThere (T2FMasterMixProcessor::presetCategory (i));
    juce::PopupMenu more;
    bool hasMore = false;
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
        more.addSubMenu (c, sub, true, nullptr, has);
        hasMore |= has;
    }
    m.addSubMenu (tr ("More presets", "Plus de presets"), more, true, nullptr, hasMore);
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
        licenseBtn.setVisible (false);   // v2.0 : plus de mention Pro / Gratuit dans l'en-tête (la place sert au choix FR / EN)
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
// ONGLET AI FX — éditeur peint façon ToneDraw : forme d'onde + blocs colorés, rack de 6 cartes, inspecteur
namespace
{
    constexpr float panelTop = 166.0f;
    inline juce::String bi (const juce::String& s) { const int i = s.indexOfChar ('|'); return i < 0 ? s : (t2f::ui::isEnglish() ? s.substring (0, i) : s.substring (i + 1)); }
    inline juce::String biU (const char* s) { return bi (juce::String::fromUTF8 (s)); }
    void setParamValue (juce::AudioProcessorValueTreeState& s, const juce::String& id, float v)
    {
        if (auto* p = s.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
    }
    constexpr int rackX = 24, rackY = 802, rackW = 1328, rackH = 310;
}

juce::Colour T2FMasterMixEditor::AiFxPanel::cardColour (int c)
{
    static const int type[9] = { 2, 0, 3, 5, 8, 4, 7, 6, 9 };
    return t2f::ui::WaveformFxEditor::colourOf (type[juce::jlimit (0, 8, c)]);
}

juce::String T2FMasterMixEditor::AiFxPanel::cardName (int c)
{
    switch (c)
    {
        case 0: return tr ("THROW / ECHO", "THROW / ÉCHO");
        case 1: return "REVERSE / BACKVERB";
        case 2: return "STUTTER";
        case 3: return "TAPE STOP";
        case 4: return "DEMON";
        case 5: return "RADIO";
        case 6: return tr ("CHORUS (VERSE / CHORUS)", "REFRAIN (COUPLET / REFRAIN)");
        case 7: return "AUTO-PAN";
        case 8: return "AD-LIB";
        default: return {};
    }
}

int T2FMasterMixEditor::AiFxPanel::paintTypeFor (int c) const
{
    switch (c) { case 0: return 2; case 1: return blueMode == 0 ? 0 : 1; case 2: return 3; case 3: return 5; case 4: return 8; case 5: return 4; case 6: return 7; case 7: return 6; case 8: return 9; default: return 2; }
}

juce::String T2FMasterMixEditor::AiFxPanel::mixIdFor (int c) const
{
    switch (c) { case 0: return pid::ecLevel; case 1: return blueMode == 0 ? pid::bvLevel : pid::rvLevel; case 2: return pid::stLevel;
                 case 3: return pid::tsMix; case 4: return pid::demonMix; case 8: return pid::adLevel; default: return pid::radioMix; }
}

//------------------------------------------------------------------------------
T2FMasterMixEditor::AiFxPanel::Card::Card (AiFxPanel& p, int index) : owner (p), idx (index)
{
    static const char* en[9] = { pid::enEcho, pid::enBlue, pid::enStutter, pid::enTape, pid::enDemon, pid::enRadio, pid::enRadio, pid::enRadio, pid::enAdlib };
    led = std::make_unique<t2f::ui::ParamLed> (owner.ed.proc.apvts, en[juce::jlimit (0, 8, idx)], cardColour (idx));
    led->setTooltip (tt ("Effect on/off (painted blocks and AI)", "Effet allumé / éteint (blocs peints et IA)"));
    addAndMakeVisible (*led);
    rebindMix();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void T2FMasterMixEditor::AiFxPanel::Card::rebindMix()
{
    const auto id = owner.mixIdFor (idx);
    if (mix != nullptr && id == mixId) return;
    mixId = id;
    mix = std::make_unique<t2f::ui::ImageKnob> (owner.ed.proc.apvts, mixId, knobImage (kBig), t2f::ui::ImageKnob::Ring::neon);
    mix->setAccent (cardColour (idx));
    mix->onGestureStart = [this] { owner.ed.proc.undo.beginNewTransaction(); owner.select (idx); };
    addAndMakeVisible (*mix);
    resized();
}

void T2FMasterMixEditor::AiFxPanel::Card::resized()
{
    led->setBounds (getWidth() - 40, 12, 28, 28);
    if (mix != nullptr) mix->setBounds (getWidth() / 2 - 60, 92, 120, 120);
}

void T2FMasterMixEditor::AiFxPanel::Card::paint (juce::Graphics& g)
{
    const auto c = cardColour (idx);
    const bool sel = owner.selected == idx, on = led->isOn();
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (juce::Colour (0xff161a22)); g.fillRoundedRectangle (r, 14.0f);
    juce::ColourGradient fill (c.withAlpha (sel ? 0.30f : 0.14f), 0, r.getY(), c.withAlpha (0.04f), 0, r.getBottom(), false);
    g.setGradientFill (fill); g.fillRoundedRectangle (r, 14.0f);
    if (sel) neonBox (g, r, 14.0f, c, 1.0f);
    else { g.setColour (c.withAlpha (on ? 0.55f : 0.25f)); g.drawRoundedRectangle (r, 14.0f, 1.4f); }
    g.setFont (font (idx == 1 ? 15.0f : 18.0f, W::bold)); g.setColour (on ? c : c.withAlpha (0.5f));
    g.drawFittedText (cardName (idx), juce::Rectangle<int> (14, 12, getWidth() - 60, 28), juce::Justification::centredLeft, 1, 0.7f);
    g.setFont (font (13.0f, W::medium)); g.setColour (col::label);
    juce::String sub;
    switch (idx)
    {
        case 0: sub = tr ("tempo echo, throws", "écho au tempo, throws"); break;
        case 1: sub = owner.blueMode == 0 ? tr ("rising reverse reverb", "réverb inversée qui monte") : tr ("word played backwards", "mot rejoué à l'envers"); break;
        case 2: sub = tr ("rhythmic chopped voice", "voix hachée rythmique"); break;
        case 3: sub = tr ("slows down to a stop", "ralentit jusqu'à l'arrêt"); break;
        case 4: sub = tr ("deep monster voice", "voix grave de monstre"); break;
        case 8: sub = tr ("phone backing, left / right", "backing téléphone, gauche / droite"); break;
        default: sub = tr ("radio, phone, megaphone", "radio, téléphone, mégaphone"); break;
    }
    g.drawFittedText (sub, juce::Rectangle<int> (14, 42, getWidth() - 28, 20), juce::Justification::centredLeft, 1, 0.8f);
    g.setFont (font (16.0f, W::semibold)); g.setColour (col::text);
    g.drawText ("MIX", juce::Rectangle<float> (0, 216, (float) getWidth(), 20), juce::Justification::centred);
    g.setColour (c);
    g.drawText (owner.ed.proc.apvts.getParameter (mixId)->getCurrentValueAsText(), juce::Rectangle<float> (0, 238, (float) getWidth(), 22), juce::Justification::centred);
    g.setFont (font (12.0f, W::medium)); g.setColour (col::dim);
    g.drawFittedText (sel ? tr ("selected: the PENCIL paints this effect", "choisi : le CRAYON peint cet effet") : tr ("click to select", "clique pour choisir"),
                      juce::Rectangle<int> (8, getHeight() - 34, getWidth() - 16, 22), juce::Justification::centred, 1, 0.8f);
}

//------------------------------------------------------------------------------
T2FMasterMixEditor::AiFxPanel::AiFxPanel (T2FMasterMixEditor& e) : ed (e)
{
    auto& s = ed.proc.apvts;
    blueMode = juce::jlimit (0, 1, (int) s.state.getProperty ("blueMode", 0));

    wave = std::make_unique<WaveformFxEditor> (ed.proc.fxTrack);
    wave->onStripClicked = [this] (int type) { select (type == 7 ? 6 : 7); };
    addAndMakeVisible (*wave);

    for (auto* b : { &toolSel, &toolPen, &toolErase, &snapBtn, &autoBtn, &clearBtn, &followBtn, &zoomOut, &zoomIn }) { b->accent = col::cyan; addAndMakeVisible (b); }
    autoBtn.accent = juce::Colour (0xff9b51e0); clearBtn.accent = col::pink;
    toolSel.onClick = [this] { setTool (0); };
    toolPen.onClick = [this] { setTool (1); };
    toolErase.onClick = [this] { setTool (2); };
    snapBtn.drawContent = [this] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        static const char* names[4] = { "Free|Libre", "1/4", "1/8", "1/16" };
        g.setFont (font (15.0f, W::semibold)); g.setColour (col::text);
        g.drawText ("SNAP  " + biU (names[juce::jlimit (0, 3, wave->snapIndex)]) + juce::String::fromUTF8 ("  ▾"), r, juce::Justification::centred);
    };
    snapBtn.onClick = [this]
    {
        juce::PopupMenu m;
        static const char* names[4] = { "Free|Libre", "1/4", "1/8", "1/16" };
        for (int i = 0; i < 4; ++i) m.addItem (i + 1, biU (names[i]), true, wave->snapIndex == i);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&snapBtn), [this] (int r) { if (r > 0) { wave->snapIndex = r - 1; snapBtn.repaint(); wave->repaint(); } });
    };
    autoBtn.onClick = [this] { runAutoAi(); };
    autoBtn.setTooltip (tt ("Fills the recorded waveform with effects placed by the AI (your blocks are kept)",
                            "Remplit la forme d'onde enregistrée avec des effets placés par l'IA (tes blocs sont gardés)"));
    clearBtn.onClick = [this]
    {
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "AI FX",
            tr ("Clear every painted effect?", "Effacer tous les effets peints ?"), tr ("Clear", "Effacer"), tr ("Cancel", "Annuler"), this,
            juce::ModalCallbackFunction::create ([this] (int r) { if (r == 1) wave->clearAll(); }));
    };
    followBtn.onClick = [this] { wave->follow = ! wave->follow; followBtn.lit = wave->follow; followBtn.repaint(); };
    followBtn.lit = true;
    zoomOut.onClick = [this] { wave->zoom (1.4); };
    zoomIn.onClick = [this] { wave->zoom (1.0 / 1.4); };
    toolSel.setTooltip (tt ("SELECT: move blocks, stretch their edges", "SÉLECTION : déplace les blocs, étire leurs bords"));
    toolPen.setTooltip (tt ("PENCIL: paint the selected effect on a word", "CRAYON : peins l'effet choisi sur un mot"));
    toolErase.setTooltip (tt ("ERASER: click or drag over blocks (right-click also erases)", "GOMME : clique ou glisse sur les blocs (le clic droit efface aussi)"));

    // IA en direct (placement automatique pendant la lecture)
    aiLive = std::make_unique<NeonCheck> (s, pid::aiOn, "LIVE AI", NeonCheck::Style::toggle);
    aiLive->textSize = 17.0f;
    aiLive->setTooltip (tt ("The AI also places effects by itself during playback (adds 2 s latency, compensated by your DAW)",
                            "L'IA place aussi des effets toute seule pendant la lecture (ajoute 2 s de latence, compensée par ton logiciel)"));
    addAndMakeVisible (*aiLive);
    aiRate = std::make_unique<ChoicePicker> (s, pid::aiRate, col::cyan);
    addAndMakeVisible (*aiRate);
    aiAmount = std::make_unique<ImageKnob> (s, pid::aiAmount, knobImage (kSmall), ImageKnob::Ring::neon);
    aiAmount->setTooltip (tt ("AI intensity", "Intensité de l'IA"));
    addAndMakeVisible (*aiAmount);

    for (int i : { 0, 1, 2, 3, 4, 5, 8 }) addAndMakeVisible (cards.add (new Card (*this, i)));   // 8 : AD-LIB (v2.0c)
    setTool (1);
    select (juce::jlimit (0, 8, (int) s.state.getProperty ("aiSel", 0)));
}

void T2FMasterMixEditor::AiFxPanel::setTool (int t)
{
    wave->tool = (WaveformFxEditor::Tool) t;
    toolSel.lit = t == 0; toolPen.lit = t == 1; toolErase.lit = t == 2;
    for (auto* b : { &toolSel, &toolPen, &toolErase }) b->repaint();
    wave->repaint();
}

void T2FMasterMixEditor::AiFxPanel::select (int i)
{
    selected = juce::jlimit (0, 8, i);
    ed.proc.apvts.state.setProperty ("aiSel", selected, nullptr);
    wave->paintType = paintTypeFor (selected);
    for (auto* c : cards) { c->rebindMix(); c->repaint(); }
    buildInspector();
    repaint();
}

//------------------------------------------------------------------------------
void T2FMasterMixEditor::AiFxPanel::buildInspector()
{
    insp.clear();
    inspLabels.clear();
    inspValues.clear();
    auto& s = ed.proc.apvts;
    const auto area = inspArea().toFloat();
    const auto c = cardColour (selected);
    const float x0 = area.getX() + 24, w = area.getWidth() - 48;
    float y = area.getY() + 118;

    auto label = [&] (const juce::String& t, juce::Rectangle<float> r) { inspLabels.push_back ({ t, r, 0 }); };
    auto preset = [&] (std::vector<std::pair<juce::String, std::function<void()>>> items)
    {
        label (tr ("QUICK PRESETS", "PRESETS RAPIDES"), { x0, y, w, 22 });
        y += 28;
        const float bw = (w - 2 * 10) / 3.0f;
        for (int k = 0; k < (int) items.size(); ++k)
        {
            auto* b = new HeaderButton (items[(size_t) k].first);
            b->accent = c;
            auto fn = items[(size_t) k].second;
            b->onClick = [this, fn] { fn(); for (auto* cd : cards) { cd->rebindMix(); cd->repaint(); } repaint(); };
            b->setBounds (juce::roundToInt (x0 + k * (bw + 10)), juce::roundToInt (y), juce::roundToInt (bw), 40);
            addAndMakeVisible (insp.add (b));
        }
        y += 64;
    };
    auto picker = [&] (const char* id, const juce::String& lab)
    {
        label (lab, { x0, y + 8, 150, 24 });
        auto* p = new ChoicePicker (s, id, c);
        p->setBounds (juce::roundToInt (x0 + 160), juce::roundToInt (y), juce::roundToInt (w - 160), 40);
        addAndMakeVisible (insp.add (p));
        y += 54;
    };
    auto check = [&] (const char* id, const juce::String& lab, float x, float yy, float ww)
    {
        auto* k = new NeonCheck (s, id, lab, NeonCheck::Style::check);
        k->accent = c; k->textSize = 16.0f;
        k->setBounds (juce::roundToInt (x), juce::roundToInt (yy), juce::roundToInt (ww), 30);
        addAndMakeVisible (insp.add (k));
    };
    std::vector<std::pair<const char*, juce::String>> knobsRow;
    auto knobs = [&] (std::vector<std::pair<const char*, juce::String>> ks)
    {
        const int n = (int) ks.size();
        const float cw = w / (float) std::max (3, n);
        for (int k = 0; k < n; ++k)
        {
            const float cx = x0 + cw * (k + 0.5f) + (n < 3 ? (w - cw * n) * 0.5f : 0.0f);
            auto* kn = new ImageKnob (s, ks[(size_t) k].first, knobImage (kSmall), ImageKnob::Ring::neon);
            kn->setAccent (c);
            kn->onGestureStart = [this] { ed.proc.undo.beginNewTransaction(); };
            kn->setBounds (juce::roundToInt (cx - 44), juce::roundToInt (y), 88, 88);
            addAndMakeVisible (insp.add (kn));
            inspLabels.push_back ({ ks[(size_t) k].second, { cx - 80, y + 88, 160, 20 }, 2 });
            inspValues.push_back ({ { cx - 80, y + 108, 160, 20 }, ks[(size_t) k].first });
        }
        y += 140;
    };
    auto aiCheck = [&] (const char* id)
    {
        check (id, tr ("The AI also places it (LIVE AI)", "L'IA le place aussi (IA EN DIRECT)"), x0, area.getBottom() - 50, w);
    };

    switch (selected)
    {
        case 0:   // THROW / ÉCHO
            preset ({ { tr ("Throw 1/8 dot.", "Throw 1/8 p."), [&s] { setParamValue (s, pid::ecSync, 1); setParamValue (s, pid::ecDiv, 7); setParamValue (s, pid::ecFeedback, 40); setParamValue (s, pid::ecPingPong, 0); setParamValue (s, pid::ecStyle, 0); } },
                      { "Ping-Pong", [&s] { setParamValue (s, pid::ecSync, 1); setParamValue (s, pid::ecDiv, 5); setParamValue (s, pid::ecFeedback, 50); setParamValue (s, pid::ecPingPong, 1); } },
                      { "Slapback", [&s] { setParamValue (s, pid::ecSync, 0); setParamValue (s, pid::ecTimeMs, 110); setParamValue (s, pid::ecFeedback, 10); setParamValue (s, pid::ecStyle, 1); setParamValue (s, pid::ecPingPong, 0); } } });
            picker (pid::ecDiv, "DIVISION");
            picker (pid::ecStyle, "STYLE");
            check (pid::ecPingPong, "PING-PONG", x0, y, 160); check (pid::ecDuck, "DUCKING", x0 + 170, y, 150); check (pid::ecSync, "SYNC", x0 + 330, y, 120);
            y += 46;
            knobs ({ { pid::ecFeedback, "FEEDBACK" }, { pid::ecLowCut, tr ("LOW CUT", "COUPE-BAS") }, { pid::ecHighCut, tr ("HIGH CUT", "COUPE-HAUT") }, { pid::ecTimeMs, tr ("FREE TIME", "TEMPS LIBRE") } });
            aiCheck (pid::ecOn);
            break;
        case 1:   // REVERSE / BACKVERB
            preset ({ { tr ("Rise 1/4", "Montée 1/4"), [this, &s] { blueMode = 0; s.state.setProperty ("blueMode", 0, nullptr); setParamValue (s, pid::bvLength, 5); select (1); } },
                      { tr ("Rise 1/2", "Montée 1/2"), [this, &s] { blueMode = 0; s.state.setProperty ("blueMode", 0, nullptr); setParamValue (s, pid::bvLength, 2); select (1); } },
                      { tr ("Reversed word", "Mot inversé"), [this, &s] { blueMode = 1; s.state.setProperty ("blueMode", 1, nullptr); setParamValue (s, pid::rvMode, 1); select (1); } } });
            {
                // type peint : backverb ou reverse
                label (tr ("PAINTS", "PEINT"), { x0, y + 8, 150, 24 });
                auto* b0 = new HeaderButton ("BACKVERB"); auto* b1 = new HeaderButton ("REVERSE");
                for (auto* b : { b0, b1 }) { b->accent = c; addAndMakeVisible (insp.add (b)); }
                b0->lit = blueMode == 0; b1->lit = blueMode == 1;
                b0->setBounds (juce::roundToInt (x0 + 160), juce::roundToInt (y), juce::roundToInt ((w - 170) / 2), 40);
                b1->setBounds (juce::roundToInt (x0 + 170 + (w - 170) / 2), juce::roundToInt (y), juce::roundToInt ((w - 170) / 2), 40);
                b0->onClick = [this] { blueMode = 0; ed.proc.apvts.state.setProperty ("blueMode", 0, nullptr); select (1); };
                b1->onClick = [this] { blueMode = 1; ed.proc.apvts.state.setProperty ("blueMode", 1, nullptr); select (1); };
                y += 54;
            }
            if (blueMode == 0)
            {
                picker (pid::bvMode, "MODE");
                picker (pid::bvLength, tr ("LENGTH", "LONGUEUR"));
                knobs ({ { pid::bvDecay, tr ("SIZE", "TAILLE") }, { pid::bvTone, tr ("TONE", "COULEUR") } });
                aiCheck (pid::bvOn);
            }
            else
            {
                picker (pid::rvMode, "MODE");
                picker (pid::rvPosition, "POSITION");
                knobs ({ { pid::rvReverb, tr ("REVERB", "RÉVERB") } });
                aiCheck (pid::rvOn);
            }
            break;
        case 2:   // STUTTER
            // Afro : simple et posé (« tout, tout, tout-niqué » avant le mot) ; Trap / Drill : haché rapide
            preset ({ { tr ("Afro (tout, tout)", "Afro (tout, tout)"), [&s] { setParamValue (s, pid::stGrid, 1); setParamValue (s, pid::stPattern, 255); setParamValue (s, pid::stTarget, 1); setParamValue (s, pid::stFx, 0); } },
                      { tr ("Trap 1/16", "Trap 1/16"), [&s] { setParamValue (s, pid::stGrid, 2); setParamValue (s, pid::stPattern, 255); setParamValue (s, pid::stTarget, 0); } },
                      { tr ("Drill burst 1/32", "Rafale drill 1/32"), [&s] { setParamValue (s, pid::stGrid, 3); setParamValue (s, pid::stPattern, 51); setParamValue (s, pid::stTarget, 0); } } });
            label (tr ("RHYTHM GRID (8 steps)", "GRILLE RYTHMIQUE (8 pas)"), { x0, y, w, 22 });
            y += 28;
            {
                auto* grid = new StepGrid (s, pid::stPattern, c);
                grid->setBounds (juce::roundToInt (x0), juce::roundToInt (y), juce::roundToInt (w), 56);
                addAndMakeVisible (insp.add (grid));
                y += 72;
            }
            picker (pid::stGrid, tr ("GRID", "GRILLE"));
            picker (pid::stTarget, tr ("TARGET", "CIBLE"));
            picker (pid::stFx, "FX");
            knobs ({ { pid::stDecay, "FEEDBACK" } });
            aiCheck (pid::stOn);
            break;
        case 3:   // TAPE STOP
            preset ({ { tr ("Whole block", "Tout le bloc"), [&s] { setParamValue (s, pid::tsLen, 5); setParamValue (s, pid::tsCurve, 50); } },
                      { tr ("Stop 1/2 beat", "Arrêt 1/2 temps"), [&s] { setParamValue (s, pid::tsLen, 1); setParamValue (s, pid::tsCurve, 60); } },
                      { tr ("Brake 1 beat", "Frein 1 temps"), [&s] { setParamValue (s, pid::tsLen, 2); setParamValue (s, pid::tsCurve, 30); } } });
            picker (pid::tsLen, tr ("LENGTH", "LONGUEUR"));
            knobs ({ { pid::tsDepth, tr ("DEPTH", "PROFONDEUR") }, { pid::tsCurve, tr ("CURVE", "COURBE") } });
            label (tr ("Paint it just before a drop: the playback slows down to 0 over the block.",
                       "Peins-le juste avant un drop : la lecture ralentit jusqu'à 0 sur la durée du bloc."), { x0, y, w, 44 });
            break;
        case 4:   // DEMON
            preset ({ { tr ("Demon -12", "Démon -12"), [&s] { setParamValue (s, pid::demonPitch, -12); setParamValue (s, pid::demonDrive, 30); } },
                      { tr ("Monster -7", "Monstre -7"), [&s] { setParamValue (s, pid::demonPitch, -7); setParamValue (s, pid::demonDrive, 50); } },
                      { tr ("Abyss -19", "Abîme -19"), [&s] { setParamValue (s, pid::demonPitch, -19); setParamValue (s, pid::demonDrive, 60); } } });
            knobs ({ { pid::demonPitch, tr ("PITCH", "HAUTEUR") }, { pid::demonDrive, "SATURATION" } });
            break;
        case 5:   // RADIO
            preset ({ { tr ("Telephone", "Téléphone"), [&s] { setParamValue (s, pid::radioType, 1); } },
                      { tr ("Megaphone", "Mégaphone"), [&s] { setParamValue (s, pid::radioType, 2); } },
                      { "Talkie", [&s] { setParamValue (s, pid::radioType, 3); } } });
            picker (pid::radioType, "TYPE");
            knobs ({ { pid::radioDrive, "SATURATION" }, { pid::radioNoise, tr ("NOISE", "BRUIT") } });
            check (pid::radioOn, tr ("On the whole song", "Sur tout le morceau"), x0, area.getBottom() - 50, w);
            break;
        case 6:   // REFRAIN
            label (tr ("Paint CHORUS zones in the top strip of the waveform. Inside, the voice opens up smoothly (150 ms):",
                       "Peins des zones REFRAIN dans la bande du haut de la forme d'onde. Dedans, la voix s'ouvre en douceur (150 ms) :"), { x0, y - 30, w, 48 });
            y += 30;
            knobs ({ { pid::refSpread, tr ("+ SPREAD", "+ VOIX") }, { pid::refReverb, tr ("+ REVERB", "+ RÉVERB") }, { pid::refWidth, tr ("+ WIDTH", "+ ESPACE") } });
            knobs ({ { pid::refAir, "+ AIR" }, { pid::refDrive, tr ("+ DRIVE", "+ SATURATION") } });
            break;
        case 8:   // AD-LIB
            preset ({ { tr ("Rap 1/8", "Rap 1/8"), [&s] { setParamValue (s, pid::adDiv, 0); setParamValue (s, pid::adVerb, 25); setParamValue (s, pid::adWidth, 65); } },
                      { tr ("Afro 1/4", "Afro 1/4"), [&s] { setParamValue (s, pid::adDiv, 1); setParamValue (s, pid::adVerb, 40); setParamValue (s, pid::adWidth, 55); } },
                      { tr ("Wide", "Large"), [&s] { setParamValue (s, pid::adDiv, 0); setParamValue (s, pid::adVerb, 55); setParamValue (s, pid::adWidth, 100); } } });
            picker (pid::adDiv, tr ("DELAY", "RETARD"));
            knobs ({ { pid::adVerb, tr ("REVERB", "RÉVERB") }, { pid::adWidth, tr ("LEFT / RIGHT", "GAUCHE / DROITE") } });
            label (tr ("Paint it on a word or the end of a phrase: it comes back as a phone-filtered backing, on the tempo, alternating left / right.",
                       "Peins-le sur un mot ou une fin de phrase : il revient comme un backing filtré téléphone, au tempo, une fois à gauche, une fois à droite."), { x0, y, w, 48 });
            aiCheck (pid::adOn);
            break;
        default:  // AUTO-PAN
            label (tr ("Paint AUTO-PAN zones in the second strip, or let the AI pan the ends of phrases.",
                       "Peins des zones AUTO-PAN dans la 2e bande, ou laisse l'IA faire voyager les fins de phrases."), { x0, y - 30, w, 48 });
            y += 30;
            picker (pid::panDiv, "DIVISION");
            knobs ({ { pid::panDepth, tr ("DEPTH", "PROFONDEUR") } });
            check (pid::panOn, tr ("The AI pans the ends of phrases", "L'IA fait voyager les fins de phrases"), x0, area.getBottom() - 50, w);
            break;
    }
    repaint();
}

//------------------------------------------------------------------------------
// AUTO IA : repère les phrases sur la forme d'onde enregistrée et y pose des effets (les blocs existants restent)
void T2FMasterMixEditor::AiFxPanel::runAutoAi()
{
    auto& tr8 = ed.proc.fxTrack;
    const double end = tr8.waveEndQn();
    if (end <= 0.0)
    {
        ed.toast = tr ("Press play first: the AI needs to hear your voice", "Lance d'abord la lecture : l'IA doit entendre ta voix");
        ed.toastUntil = juce::Time::currentTimeMillis() + 3500;
        return;
    }
    const int per = t2f::FxTrack::envPerQn, nBins = (int) std::ceil (end * per);
    float mx = 0.0f;
    for (int i = 0; i < nBins; ++i) mx = std::max (mx, tr8.levelAt (i));
    const float thr = mx * 0.35f;
    struct Ph { double a, b; };
    std::vector<Ph> ph;
    int i = 0;
    const int gapBins = (int) (0.45 * per), minBins = (int) (0.5 * per);
    while (i < nBins)
    {
        while (i < nBins && tr8.levelAt (i) < thr) ++i;
        if (i >= nBins) break;
        const int a = i; int last = i, quiet = 0;
        while (i < nBins && quiet <= gapBins) { if (tr8.levelAt (i) >= thr) { last = i; quiet = 0; } else ++quiet; ++i; }
        if (last - a >= minBins) ph.push_back ({ (double) a / per, (double) (last + 1) / per });
    }
    auto snap8 = [] (double q) { return std::round (q * 2.0) / 2.0; };
    auto blocks = wave->getAll();
    auto freeAt = [&] (int type, double a, double b) { for (auto& x : blocks) if (x.type == type && x.a < b && a < x.b) return false; return true; };
    for (int k = 0; k < (int) ph.size(); ++k)
    {
        const double a = snap8 (ph[(size_t) k].a), b = std::max (a + 0.5, snap8 (ph[(size_t) k].b));
        const double gapBefore = k == 0 ? 4.0 : ph[(size_t) k].a - ph[(size_t) k - 1].b;
        if (k % 4 == 0 && gapBefore >= 0.25 && freeAt (0, a, a + 0.5)) blocks.push_back ({ 0, a, a + 0.5 });
        if (k % 2 == 1 && freeAt (2, b - 0.5, b)) blocks.push_back ({ 2, b - 0.5, b });
        if (k % 6 == 3 && freeAt (1, b - 0.5, b)) blocks.push_back ({ 1, b - 0.5, b });
        if (k % 8 == 6 && b - a >= 2.0 && freeAt (3, b - 1.0, b)) blocks.push_back ({ 3, b - 1.0, b });
        if (k % 4 == 2 && freeAt (9, b - 0.5, b) && freeAt (2, b - 0.5, b)) blocks.push_back ({ 9, b - 0.5, b });   // ad-lib sur certaines fins de phrase
    }
    wave->setAll (blocks);
    ed.toast = tr ("AUTO AI: ", "AUTO IA : ") + juce::String ((int) ph.size()) + tr (" phrases found, effects placed", " phrases trouvées, effets posés");
    ed.toastUntil = juce::Time::currentTimeMillis() + 3500;
}

//------------------------------------------------------------------------------
void T2FMasterMixEditor::AiFxPanel::resized()
{
    const int ty = 176, th = 40;
    toolSel.setBounds (170, ty, 128, th); toolPen.setBounds (304, ty, 118, th); toolErase.setBounds (428, ty, 108, th);
    snapBtn.setBounds (552, ty, 136, th);
    autoBtn.setBounds (704, ty, 124, th); clearBtn.setBounds (834, ty, 150, th);
    followBtn.setBounds (1000, ty, 106, th); zoomOut.setBounds (1112, ty, 40, th); zoomIn.setBounds (1158, ty, 40, th);
    aiLive->setBounds (1226, ty + 2, 176, 36);
    aiRate->setBounds (1408, ty, 300, th);
    aiAmount->setBounds (1722, ty - 6, 52, 52);
    wave->setBounds (24, 228, 1328, 562);
    const int nc = std::max (1, cards.size());
    const int cw = (rackW - (nc - 1) * 10) / nc;
    for (int k = 0; k < cards.size(); ++k) cards[k]->setBounds (rackX + k * (cw + 10), rackY, cw, rackH);
}

void T2FMasterMixEditor::AiFxPanel::paint (juce::Graphics& g)
{
    {
        juce::ColourGradient bg (juce::Colour (0xff1c212b), 0, panelTop - 10, juce::Colour (0xff141821), 0, (float) baseH, false);
        g.setGradientFill (bg);
        g.fillRect (juce::Rectangle<float> (0, panelTop - 12, (float) baseW, (float) baseH - panelTop + 12));
    }
    // titre
    g.setFont (font (40.0f, W::bold));
    {
        juce::ColourGradient gr (col::pink, 30, 0, col::cyan, 150, 0, false);
        g.setGradientFill (gr);
        g.drawText ("AI FX", juce::Rectangle<float> (28, 172, 140, 46), juce::Justification::centredLeft);
    }
    g.setFont (font (14.0f, W::semibold)); g.setColour (col::label);
    g.drawText (tr ("INTENSITY", "INTENSITÉ"), juce::Rectangle<float> (1780, 184, 120, 24), juce::Justification::centredLeft);

    // inspecteur
    {
        const auto a = inspArea().toFloat();
        const auto c = cardColour (selected);
        g.setColour (juce::Colour (0xff171b24)); g.fillRoundedRectangle (a, 14.0f);
        neonBox (g, a, 14.0f, c, 0.7f);
        g.setFont (font (26.0f, W::bold)); g.setColour (c);
        g.drawFittedText (cardName (selected), juce::Rectangle<float> (a.getX() + 24, a.getY() + 18, a.getWidth() - 48, 34).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        g.setFont (font (14.0f, W::medium)); g.setColour (col::dim);
        g.drawText (tr ("SETTINGS OF THE SELECTED EFFECT", "RÉGLAGES DE L'EFFET CHOISI"), juce::Rectangle<float> (a.getX() + 24, a.getY() + 56, a.getWidth() - 48, 20), juce::Justification::centredLeft);
        g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (juce::Rectangle<float> (a.getX() + 20, a.getY() + 92, a.getWidth() - 40, 1.0f));
        for (auto& l : inspLabels)
        {
            if (l.style == 2) { g.setFont (font (15.0f, W::semibold)); g.setColour (col::text); g.drawFittedText (l.text, l.r.toNearestInt(), juce::Justification::centred, 1, 0.7f); }
            else { g.setFont (font (15.0f, W::medium)); g.setColour (col::label); g.drawFittedText (l.text, l.r.toNearestInt(), juce::Justification::topLeft, 3, 0.85f); }
        }
        g.setFont (font (15.0f, W::semibold)); g.setColour (c);
        for (auto& v : inspValues)
            if (auto* p = ed.proc.apvts.getParameter (v.second)) g.drawText (p->getCurrentValueAsText(), v.first, juce::Justification::centred);
    }

    // barre d'état
    {
        g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (juce::Rectangle<float> (0, 1126, (float) baseW, 1.0f));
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
        as.draw (g, juce::Rectangle<float> (900, 1138, 998, 24));
        g.setFont (font (15.0f, W::medium)); g.setColour (col::dim);
        g.drawText (tr ("Tip: drag the blocks' edges with SELECT  •  right-click = erase  •  Ctrl + wheel = zoom",
                        "Astuce : tire les bords des blocs avec SÉLECTION  •  clic droit = effacer  •  Ctrl + molette = zoom"),
                    juce::Rectangle<float> (24, 1138, 900, 24), juce::Justification::centredLeft);
    }
}

std::unique_ptr<juce::Component> T2FMasterMixEditor::makePitchPanel (juce::AudioProcessorValueTreeState& s)
{
    return std::make_unique<PitchProPanel> (s);
}
