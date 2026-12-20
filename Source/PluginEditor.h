#pragma once

#include <juce_opengl/juce_opengl.h>
#include "PluginProcessor.h"
#include "ui/FxTrackView.h"
#include "ui/WaveformFxEditor.h"
#include "ui/Displays.h"
#include "License.h"

#include "ui/StandaloneBar.h"

class T2FMasterMixEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit T2FMasterMixEditor (T2FMasterMixProcessor&);
    ~T2FMasterMixEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    static constexpr int baseW = 1928, baseH = 1172;
    // logiciel autonome : barre d'import / lecture / export au-dessus de l'interface
    std::unique_ptr<t2f::ui::StandaloneBar> sbar;
    int topH() const { return sbar != nullptr ? t2f::ui::StandaloneBar::barH : 0; }
    int fullH() const { return baseH + topH(); }
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        if (sbar == nullptr) return false;
        for (auto& f : files) if (t2f::ui::StandaloneBar::isAudio (f)) return true;
        return false;
    }
    void fileDragEnter (const juce::StringArray&, int, int) override { if (sbar) { sbar->dropHover = true; sbar->repaint(); } }
    void fileDragExit (const juce::StringArray&) override { if (sbar) { sbar->dropHover = false; sbar->repaint(); } }
    void filesDropped (const juce::StringArray& files, int, int) override { if (sbar) { sbar->dropHover = false; sbar->filesDropped (files); } }
    void refreshDisplays() { timerCallback(); }   // utilisé par les tests
    void openLicensePanel() { licensePanel.open(); }
    void openAiPanel() { aiPanel.setVisible (true); aiPanel.toFront (false); }
    void setAiPage (int p) { aiPanel.setPage (p); }
    void setAiColPage (int p) { aiPanel.setColPage (p); }
    void setAiViewForTest (double q0, double qn) { aiPanel.wave->setViewForTest (q0, qn / std::max (1.0f, aiPanel.wave->mainWidthForTest())); }
    static std::unique_ptr<juce::Component> makePitchPanel (juce::AudioProcessorValueTreeState& s);

private:
    void timerCallback() override;
    void showPresetMenu();
    void showSettingsMenu();
    void setUiScale (float s);

    T2FMasterMixProcessor& proc;
    t2f::ui::FontsHolder fontsHolder;
    t2f::ui::LookAndFeel lnf;
    juce::OpenGLContext gl;
    juce::TooltipWindow tooltips { this, 600 };

    // fond fixe (panneaux, titres, étiquettes) dessiné une fois puis mis en cache
    struct Background : public juce::Component
    {
        explicit Background (T2FMasterMixEditor& e) : ed (e) { setInterceptsMouseClicks (false, false); setBufferedToImage (true); }
        void paint (juce::Graphics&) override;
        T2FMasterMixEditor& ed;
    };

    // texte dynamique (CPU, valeurs, messages)
    struct Overlay : public juce::Component
    {
        explicit Overlay (T2FMasterMixEditor& e) : ed (e) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
        T2FMasterMixEditor& ed;
    };

    // fenêtre d'activation de la licence
    struct LicensePanel : public juce::Component
    {
        explicit LicensePanel (T2FMasterMixEditor& e);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override {}
        void open();
        T2FMasterMixEditor& ed;
        juce::TextEditor keyBox;
        t2f::ui::HeaderButton activateBtn { juce::String::fromUTF8 ("ACTIVER") }, buyBtn { juce::String::fromUTF8 ("ACHETER UNE LICENCE") },
                              closeBtn { juce::String::fromUTF8 ("FERMER") };
        juce::String status;
        bool statusOk = false, busy = false;
    };

    // panneau AI FX (effets automatiques)
    // ONGLET AI FX : éditeur peint (forme d'onde + blocs de couleur), rack de 6 cartes, inspecteur
    struct AiFxPanel : public juce::Component
    {
        explicit AiFxPanel (T2FMasterMixEditor& e);
        void paint (juce::Graphics&) override;
        bool hitTest (int, int y) override { return y >= 154; }   // l'en-tête reste utilisable
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override {}
        T2FMasterMixEditor& ed;

        std::unique_ptr<t2f::ui::WaveformFxEditor> wave;
        t2f::ui::HeaderButton toolSel { "SELECT" }, toolPen { "PENCIL" }, toolErase { "ERASER" }, snapBtn { "snap" },
                              autoBtn { "AUTO AI" }, clearBtn { "CLEAR ALL" }, followBtn { "FOLLOW" }, zoomOut { juce::String::fromUTF8 ("−") }, zoomIn { "+" };
        std::unique_ptr<t2f::ui::NeonCheck> aiLive;
        std::unique_ptr<t2f::ui::ChoicePicker> aiRate;
        std::unique_ptr<t2f::ui::ImageKnob> aiAmount;

        // rack : 0 THROW/ÉCHO, 1 REVERSE/BACKVERB, 2 STUTTER, 3 TAPE STOP, 4 DEMON, 5 RADIO ; 6 REFRAIN, 7 AUTO-PAN (inspecteur seulement)
        struct Card : public juce::Component
        {
            Card (AiFxPanel& p, int index);
            void paint (juce::Graphics&) override;
            void resized() override;
            void mouseDown (const juce::MouseEvent&) override { owner.select (idx); }
            void rebindMix();
            AiFxPanel& owner; int idx;
            std::unique_ptr<t2f::ui::ParamLed> led;
            std::unique_ptr<t2f::ui::ImageKnob> mix;
            juce::String mixId;
        };
        juce::OwnedArray<Card> cards;
        int selected = 0, blueMode = 0;   // blueMode : 0 backverb (montée), 1 reverse (mot inversé)
        void select (int i);
        void setTool (int t);
        int paintTypeFor (int card) const;
        juce::String mixIdFor (int card) const;
        static juce::Colour cardColour (int card);
        static juce::String cardName (int card);
        void runAutoAi();

        // inspecteur
        juce::OwnedArray<juce::Component> insp;
        struct Lbl { juce::String text; juce::Rectangle<float> r; int style; };   // 0 étiquette, 1 valeur (paramètre)
        std::vector<Lbl> inspLabels;
        std::vector<std::pair<juce::Rectangle<float>, juce::String>> inspValues;   // valeur de paramètre sous un potard
        void buildInspector();
        juce::Rectangle<int> inspArea() const { return { 1364, 228, 540, 884 }; }

        void setPage (int p) { select (p); }
        void setColPage (int) {}
    };

    struct KnobSpec { juce::String id; float x, y, s; juce::String label; int kind; float ly; float fs; bool bipolar; };

    juce::Component root;
    Background background { *this };
    Overlay overlay { *this };
    LicensePanel licensePanel { *this };
    AiFxPanel aiPanel { *this };
    t2f::ui::HeaderButton aiBtn { "AI FX" }, mainBtn { "MAIN" }, frBtn { "FR" }, enBtn { "EN" };
    friend struct AiFxPanel;
    t2f::ui::HeaderButton licenseBtn { "licence" };
    void updateLicenseButton();
    int licenseTick = 0;
    bool shownExpired = false;

    juce::OwnedArray<t2f::ui::ImageKnob> knobs;
    std::vector<KnobSpec> knobSpecs;

    t2f::ui::NoiseGraph noiseGraph;
    t2f::ui::DeEssGraph deessGraph;
    t2f::ui::ResonanceGraph resGraph;
    t2f::ui::DynEqGraph dynEqGraph;
    t2f::ui::Spectrum3D spectrum3D;
    t2f::ui::PurityRing purity;
    t2f::ui::XYPad xyPad;
    t2f::ui::TubesControl tubes;
    t2f::ui::ImageToggle declickToggle;
    t2f::ui::ChoiceGroup profileGroup, satGroup;
    t2f::ui::NeonCheck heavyCheck, harmonicCheck, liveCheck, autoGainCheck;
    t2f::ui::NeonSlider voicesSlider, spreadSlider, compAmountSlider, ceilingSlider, loudnessSlider;
    t2f::ui::SegmentBar inMeter, outMeter, lufsShort, lufsMomentary;
    t2f::ui::VMeter gainL, gainR;
    t2f::ui::HLevelBar compBar;

    t2f::ui::HeaderButton prevBtn { "prev" }, nextBtn { "next" }, aBtn { "A" }, bBtn { "B" }, undoBtn { "undo" }, redoBtn { "redo" },
                          bypassBtn { "BYPASS" }, assistBtn { "AI ASSIST" }, presetBtn { "preset" }, scaleBtn { "scale" },
                          voicesBtn { "voices" }, dynBtn { "dyn" }, shelfBtn { "shelf" }, settingsBtn { "settings" }, osBtn { "os" };
    std::unique_ptr<juce::ButtonParameterAttachment> bypassAttach, dynAttach, shelfAttach;

    float uiScale = 0.65f;
    void setLanguage (int l);
    juce::OwnedArray<t2f::ui::PowerButton> powerBtns;
    // v2.0c : MIX des modules, UNMASK (sidechain d'instru), ordre de la chaîne
    std::unique_ptr<t2f::ui::ValuePill> satMixPill, dblMixPill, spaceMixPill, unmaskPill, riderPill;
    std::unique_ptr<t2f::ui::RoutingBar> routing;
    juce::String toast;
    juce::int64 toastUntil = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (T2FMasterMixEditor)
};
