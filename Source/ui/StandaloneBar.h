#pragma once
// Barre du LOGICIEL AUTONOME (visible seulement dans l'application, jamais dans le VST3 / AU) :
// importer voix / prod (ou glisser-déposer), lecture, boucle, progression, volume prod, calage voix,
// MIX IA AUTO, export WAV 24 bits.
#include "Controls.h"
#include "Lang.h"
#include "../PluginProcessor.h"

namespace t2f::ui
{
    // petit réglage glissé (valeur hors paramètres du plugin : volume prod, calage voix)
    class DragValue : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        DragValue (juce::String label_, float mn, float mx, float def, juce::String unit_, juce::Colour c)
            : label (std::move (label_)), unit (std::move (unit_)), lo (mn), hi (mx), dflt (def), accent (c)
        { setMouseCursor (juce::MouseCursor::UpDownLeftRightResizeCursor); }
        std::function<float()> get;
        std::function<void (float)> set;
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            const float v = get ? get() : dflt, f = (v - lo) / (hi - lo);
            g.setColour (juce::Colour (0xff12151c)); g.fillRoundedRectangle (r, 8.0f);
            g.saveState(); g.reduceClipRegion (r.withWidth (r.getWidth() * juce::jlimit (0.0f, 1.0f, f)).toNearestInt());
            g.setColour (accent.withAlpha (0.22f)); g.fillRoundedRectangle (r, 8.0f); g.restoreState();
            g.setColour (accent.withAlpha (0.7f)); g.drawRoundedRectangle (r, 8.0f, 1.2f);
            g.setFont (font (13.0f, W::bold)); g.setColour (col::label);
            g.drawText (label, r.reduced (10, 2).removeFromTop (r.getHeight() * 0.45f), juce::Justification::centredLeft);
            g.setFont (font (17.0f, W::bold)); g.setColour (col::text);
            g.drawText ((v > 0 && unit == " dB" ? "+" : "") + juce::String (v, unit == " dB" ? 1 : 0) + unit, r.reduced (10, 2).removeFromBottom (r.getHeight() * 0.55f), juce::Justification::centredLeft);
        }
        void mouseDown (const juce::MouseEvent&) override { start = get ? get() : dflt; }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            const float d = (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / (e.mods.isShiftDown() ? 800.0f : 200.0f);
            if (set) set (juce::jlimit (lo, hi, start + d * (hi - lo)));
            repaint();
        }
        void mouseDoubleClick (const juce::MouseEvent&) override { if (set) set (dflt); repaint(); }
    private:
        juce::String label, unit;
        float lo, hi, dflt, start = 0;
        juce::Colour accent;
    };

    class StandaloneBar : public juce::Component, private juce::Timer
    {
    public:
        static constexpr int barH = 104;

        explicit StandaloneBar (T2FMasterMixProcessor& p) : proc (p), eng (p.engine)
        {
            for (auto* b : { &voiceBtn, &prodBtn, &swapBtn, &playBtn, &stopBtn, &loopBtn, &aiBtn, &exportBtn }) addAndMakeVisible (*b);
            voiceBtn.accent = col::cyan; prodBtn.accent = col::orange; aiBtn.accent = col::pink; exportBtn.accent = col::cyan;
            voiceBtn.onClick = [this] { choose (StandaloneEngine::Slot::voice); };
            prodBtn.onClick  = [this] { choose (StandaloneEngine::Slot::prod); };
            swapBtn.onClick  = [this] { eng.swapTracks(); status = tr ("Voice and beat swapped", "Voix et prod inversées"); };
            playBtn.onClick  = [this] { if (eng.playing.load()) eng.pause(); else eng.play(); };
            stopBtn.onClick  = [this] { eng.stop(); };
            loopBtn.setClickingTogglesState (true);
            loopBtn.onClick  = [this] { eng.loop = loopBtn.getToggleState(); };
            aiBtn.onClick    = [this] { runAutoMix(); };
            exportBtn.onClick = [this] { askExport(); };
            playBtn.drawContent = [this] (juce::Graphics& g, juce::Rectangle<float> r) { drawPlay (g, r); };
            stopBtn.drawContent = [] (juce::Graphics& g, juce::Rectangle<float> r) { g.setColour (col::text); g.fillRoundedRectangle (r.withSizeKeepingCentre (14, 14), 2.0f); };
            loopBtn.drawContent = [this] (juce::Graphics& g, juce::Rectangle<float> r)
            {
                // flèche en boucle dessinée (pas de caractère spécial : s'affiche partout)
                const auto c = r.getCentre();
                juce::Path p; p.addCentredArc (c.x, c.y, 9, 9, 0, 0.6f, 5.6f, true);
                g.setColour (loopBtn.getToggleState() ? col::cyan : col::text);
                g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                juce::Path head; head.addTriangle (c.x + 2, c.y - 13, c.x + 9, c.y - 9, c.x + 2, c.y - 5);
                g.fillPath (head);
            };
            swapBtn.drawContent = [] (juce::Graphics& g, juce::Rectangle<float> r)
            {
                const auto c = r.getCentre();
                juce::Path p;
                p.startNewSubPath (c.x - 10, c.y - 4); p.lineTo (c.x + 10, c.y - 4);
                p.startNewSubPath (c.x + 10, c.y + 4); p.lineTo (c.x - 10, c.y + 4);
                g.setColour (col::text);
                g.strokePath (p, juce::PathStrokeType (2.0f));
                juce::Path h; h.addTriangle (c.x + 10, c.y - 8, c.x + 15, c.y - 4, c.x + 10, c.y); h.addTriangle (c.x - 10, c.y, c.x - 15, c.y + 4, c.x - 10, c.y + 8);
                g.fillPath (h);
            };
            voiceBtn.setButtonText (tr ("IMPORT VOCAL", "IMPORTER VOIX"));
            prodBtn.setButtonText (tr ("IMPORT BEAT", "IMPORTER PROD"));
            aiBtn.setButtonText (tr ("AI AUTO MIX", "MIX IA AUTO"));
            exportBtn.setButtonText (tr ("EXPORT WAV", "EXPORTER WAV"));
            voiceBtn.setTooltip (tt ("Import the vocal (WAV, MP3, FLAC, AIFF) — or drop 1 or 2 files anywhere on the window", "Importer la voix (WAV, MP3, FLAC, AIFF) — ou glisse 1 ou 2 fichiers n'importe où sur la fenêtre"));
            prodBtn.setTooltip (tt ("Import the beat", "Importer la prod (l'instru)"));
            swapBtn.setTooltip (tt ("Swap voice and beat", "Inverser voix et prod"));
            aiBtn.setTooltip (tt ("AI: finds the tempo and the key, levels the voice and sits it in front of the beat", "IA : trouve le tempo et la tonalité, nivelle la voix et la pose devant la prod"));
            exportBtn.setTooltip (tt ("Export a 24-bit WAV: full mix or processed vocal alone", "Exporter un WAV 24 bits : mix complet ou voix traitée seule"));

            addAndMakeVisible (prodVol); addAndMakeVisible (syncVal);
            prodVol.get = [this] { return eng.prodGainDb.load(); };
            prodVol.set = [this] (float v) { eng.prodGainDb = v; };
            prodVol.setTooltip (tt ("Beat volume (drag; double-click = 0 dB)", "Volume de la prod (glisse ; double-clic = 0 dB)"));
            syncVal.get = [this] { return eng.syncMs.load(); };
            syncVal.set = [this] (float v) { eng.syncMs = std::round (v); };
            syncVal.setTooltip (tt ("Shift the vocal against the beat, in milliseconds (+ = later)", "Décaler la voix par rapport à la prod, en millisecondes (+ = plus tard)"));
            startTimerHz (15);
        }

        void resized() override
        {
            voiceBtn.setBounds (24, 16, 176, 40);
            prodBtn.setBounds (208, 16, 176, 40);
            swapBtn.setBounds (392, 16, 44, 40);
            playBtn.setBounds (470, 16, 52, 40);
            stopBtn.setBounds (528, 16, 44, 40);
            loopBtn.setBounds (578, 16, 44, 40);
            progressArea = { 640.0f, 18.0f, 640.0f, 36.0f };
            prodVol.setBounds (1300, 12, 150, 48);
            syncVal.setBounds (1460, 12, 136, 48);
            aiBtn.setBounds (1612, 12, 150, 48);
            exportBtn.setBounds (1770, 12, 140, 48);
        }

        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            juce::ColourGradient bg (juce::Colour (0xff1d222c), 0, 0, juce::Colour (0xff14171e), 0, r.getHeight(), false);
            g.setGradientFill (bg); g.fillRect (r);
            g.setColour (col::cyan.withAlpha (0.35f)); g.fillRect (r.withTop (r.getBottom() - 1.5f));
            // noms des fichiers
            g.setFont (font (13.0f, W::medium));
            auto nameOf = [] (const juce::String& s, const juce::String& empty) { return s.isEmpty() ? empty : s; };
            g.setColour (eng.hasVoice() ? col::cyan : col::dim);
            g.drawFittedText (nameOf (eng.voiceName(), tr ("no vocal", "aucune voix")), { 24, 62, 176, 18 }, juce::Justification::centred, 1, 0.7f);
            g.setColour (eng.hasProd() ? col::orange : col::dim);
            g.drawFittedText (nameOf (eng.prodName(), tr ("no beat", "aucune prod")), { 208, 62, 176, 18 }, juce::Justification::centred, 1, 0.7f);
            // progression
            const auto pa = progressArea;
            g.setColour (juce::Colour (0xff10131a)); g.fillRoundedRectangle (pa, 8.0f);
            const double len = eng.lengthSec(), at = eng.positionSec();
            const float f = len > 0 ? (float) juce::jlimit (0.0, 1.0, at / len) : 0.0f;
            if (f > 0)
            {
                juce::ColourGradient pg (col::cyan, pa.getX(), 0, col::pink, pa.getRight(), 0, false);
                g.setGradientFill (pg); g.fillRoundedRectangle (pa.withWidth (std::max (16.0f, pa.getWidth() * f)), 8.0f);
            }
            g.setColour (juce::Colours::white.withAlpha (0.14f)); g.drawRoundedRectangle (pa, 8.0f, 1.0f);
            auto mmss = [] (double s) { const int t = (int) s; return juce::String::formatted ("%02d:%02d", t / 60, t % 60); };
            g.setFont (font (15.0f, W::bold)); g.setColour (col::text);
            g.drawText (mmss (at) + " / " + mmss (len), pa.reduced (12, 0), juce::Justification::centredRight);
            // état : analyse / export / conseils
            g.setFont (font (14.0f, W::medium)); g.setColour (col::label);
            juce::String st = status;
            if (eng.busy() && working.isNotEmpty()) st = working + juce::String::formatted ("  %d %%", (int) (eng.progress.load() * 100.0f));
            if (st.isEmpty()) st = tr ("Drop your vocal and your beat here (1 or 2 files)", "Glisse ta voix et ta prod ici (1 ou 2 fichiers)");
            g.drawFittedText (st, { 470, 62, 820, 20 }, juce::Justification::centredLeft, 1, 0.8f);
            // tempo / tonalité trouvés
            g.setColour (col::dim); g.setFont (font (13.0f, W::medium));
            g.drawText (juce::String::formatted ("%.1f BPM", eng.bpmA.load()), juce::Rectangle<float> (1300, 66, 150, 18), juce::Justification::centred);
            g.drawText (keyText, juce::Rectangle<float> (1460, 66, 136, 18), juce::Justification::centred);
            if (dropHover) { g.setColour (col::cyan.withAlpha (0.12f)); g.fillRect (getLocalBounds()); }
        }

        void mouseDown (const juce::MouseEvent& e) override { if (progressArea.contains (e.position)) seekTo (e.position.x); }
        void mouseDrag (const juce::MouseEvent& e) override { if (progressArea.contains (e.mouseDownPosition)) seekTo (e.position.x); }

        // appelé par l'éditeur (glisser-déposer sur toute la fenêtre)
        void filesDropped (const juce::StringArray& files)
        {
            juce::StringArray audio;
            for (auto& f : files) if (isAudio (f)) audio.add (f);
            if (audio.isEmpty()) { status = tr ("Not an audio file", "Ce n'est pas un fichier audio"); return; }
            load (audio, StandaloneEngine::Slot::autoDetect);
        }
        static bool isAudio (const juce::String& f)
        {
            return f.endsWithIgnoreCase (".wav") || f.endsWithIgnoreCase (".mp3") || f.endsWithIgnoreCase (".flac") || f.endsWithIgnoreCase (".aif")
                || f.endsWithIgnoreCase (".aiff") || f.endsWithIgnoreCase (".ogg");
        }
        bool dropHover = false;

    private:
        void timerCallback() override { repaint(); playBtn.repaint(); }

        void drawPlay (juce::Graphics& g, juce::Rectangle<float> r)
        {
            g.setColour (col::cyan);
            if (eng.playing.load())
            {
                const auto c = r.getCentre();
                g.fillRoundedRectangle (c.x - 9, c.y - 9, 6, 18, 1.5f); g.fillRoundedRectangle (c.x + 3, c.y - 9, 6, 18, 1.5f);
            }
            else
            {
                juce::Path t; const auto c = r.getCentre();
                t.addTriangle (c.x - 7, c.y - 10, c.x - 7, c.y + 10, c.x + 10, c.y);
                g.fillPath (t);
            }
        }

        void seekTo (float x)
        {
            eng.seek ((x - progressArea.getX()) / progressArea.getWidth());
            repaint();
        }

        void choose (StandaloneEngine::Slot slot)
        {
            chooser = std::make_unique<juce::FileChooser> (slot == StandaloneEngine::Slot::voice ? tr ("Choose the vocal", "Choisir la voix") : tr ("Choose the beat", "Choisir la prod"),
                                                           juce::File(), "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, slot] (const juce::FileChooser& fc)
            {
                if (fc.getResult() != juce::File()) load ({ fc.getResult().getFullPathName() }, slot);
            });
        }

        void load (const juce::StringArray& paths, StandaloneEngine::Slot slot)
        {
            working = tr ("Loading", "Chargement");
            juce::Component::SafePointer<StandaloneBar> safe (this);
            eng.loadFiles (paths, slot, [safe] (juce::String msg)
            {
                if (safe == nullptr) return;
                safe->status = msg; safe->working.clear();
                // voix + prod présentes : l'IA règle le mix tout de suite
                if (safe->eng.hasVoice() && safe->eng.hasProd()) safe->runAutoMix();
            });
        }

        void runAutoMix()
        {
            if (! (eng.hasVoice() && eng.hasProd())) { status = tr ("Import a vocal AND a beat first", "Importe d'abord une voix ET une prod"); return; }
            working = tr ("AI analysis", "Analyse IA");
            juce::MemoryBlock st; proc.getStateInformation (st);
            juce::Component::SafePointer<StandaloneBar> safe (this);
            eng.autoMix (st, [safe] (AutoMixResult r)
            {
                if (safe == nullptr) return;
                safe->working.clear();
                safe->apply (r);
            });
        }

        void apply (const AutoMixResult& r)
        {
            if (! r.ok) { status = r.message; return; }
            auto set = [this] (const char* id, float v)
            {
                if (auto* prm = proc.apvts.getParameter (id)) { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); prm->endChangeGesture(); }
            };
            set (pid::rider, 70.0f);
            set (pid::riderTarget, r.riderTargetDb);
            set (pid::unmask, 50.0f);
            static const char* notesFr[12] = { "Do", "Do#", "Ré", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" };
            static const char* notesEn[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
            if (r.keyConfidence > 0.25f && r.keyRoot >= 0)
            {
                set (pid::tuneKey, (float) r.keyRoot);
                set (pid::tuneType, r.minor ? 1.0f : 0.0f);
                if (auto* ts = proc.apvts.getRawParameterValue (pid::tuneScale); ts != nullptr && ts->load() > 0.5f) set (pid::tuneScale, 26.0f);   // l'auto-tune suit la tonalité trouvée
                keyText = juce::String::fromUTF8 (langIndex() == 0 ? notesEn[r.keyRoot] : notesFr[r.keyRoot]) + (r.minor ? tr (" minor", " mineur") : tr (" major", " majeur"));
            }
            else keyText = tr ("key: unsure", "tonalité : incertaine");
            eng.bpmA = r.bpm; eng.beatOffset = r.beatOffset;
            eng.prodGainDb = r.prodGainDb; eng.carve = 1.0f;
            status = (r.swapped ? tr ("Files swapped (voice / beat). ", "Fichiers remis dans l'ordre (voix / prod). ") : juce::String())
                   + tr ("AI mix ready: ", "Mix IA prêt : ") + juce::String::formatted ("%.1f BPM, ", r.bpm) + keyText
                   + tr (", beat ", ", prod ") + juce::String::formatted ("%+.1f dB", r.prodGainDb) + tr (", Vocal Rider on", ", Vocal Rider activé");
        }

        void askExport()
        {
            if (! eng.hasVoice()) { status = tr ("Import a vocal first", "Importe d'abord une voix"); return; }
            juce::PopupMenu m;
            m.addSectionHeader (tr ("EXPORT 24-BIT WAV", "EXPORTER EN WAV 24 BITS"));
            m.addItem (1, tr ("Full mix (vocal + beat)", "Mix complet (voix + prod)"), eng.hasProd());
            m.addItem (2, tr ("Processed vocal alone (acapella)", "Voix traitée seule (acapella)"));
            juce::Component::SafePointer<StandaloneBar> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&exportBtn), [safe] (int r)
            {
                if (safe == nullptr || r == 0) return;
                const bool full = r == 1;
                const auto base = juce::File::getSpecialLocation (juce::File::userMusicDirectory)
                                      .getChildFile (juce::File (safe->eng.voiceName()).getFileNameWithoutExtension() + (full ? " - T2F mix.wav" : " - T2F voix.wav"));
                safe->chooser = std::make_unique<juce::FileChooser> (tr ("Save the WAV", "Enregistrer le WAV"), base, "*.wav");
                safe->chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                            | juce::FileBrowserComponent::warnAboutOverwriting, [safe, full] (const juce::FileChooser& fc)
                {
                    if (safe == nullptr || fc.getResult() == juce::File()) return;
                    auto f = fc.getResult().withFileExtension (".wav");
                    safe->working = tr ("Export", "Export");
                    juce::MemoryBlock st; safe->proc.getStateInformation (st);
                    safe->eng.exportWav (f, full, st, [safe, f] (bool ok, juce::String err)
                    {
                        if (safe == nullptr) return;
                        safe->working.clear();
                        safe->status = ok ? tr ("Exported: ", "Exporté : ") + f.getFullPathName() : err;
                    });
                });
            });
        }

        T2FMasterMixProcessor& proc;
        StandaloneEngine& eng;
        HeaderButton voiceBtn { "VOICE" }, prodBtn { "BEAT" }, swapBtn { "SWAP" },
                     playBtn { "PLAY" }, stopBtn { "STOP" }, loopBtn { "LOOP" }, aiBtn { "AI" }, exportBtn { "EXPORT" };
        DragValue prodVol { "VOLUME PROD", -24.0f, 6.0f, 0.0f, " dB", col::orange }, syncVal { "SYNC VOIX", -200.0f, 200.0f, 0.0f, " ms", col::cyan };
        juce::Rectangle<float> progressArea;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::String status, working, keyText;
    };
}
