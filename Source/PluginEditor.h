#pragma once

#include <juce_opengl/juce_opengl.h>
#include "PluginProcessor.h"
#include "ui/FxTrackView.h"
#include "ui/Displays.h"
#include "License.h"

class T2FMasterMixEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit T2FMasterMixEditor (T2FMasterMixProcessor&);
    ~T2FMasterMixEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    static constexpr int baseW = 1928, baseH = 1172;
    void refreshDisplays() { timerCallback(); }   // utilisé par les tests
    void openLicensePanel() { licensePanel.open(); }
    void openAiPanel() { aiPanel.setVisible (true); aiPanel.toFront (false); }
    void setAiPage (int p) { aiPanel.setPage (p); }
    void setAiColPage (int p) { aiPanel.setColPage (p); }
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
    struct AiFxPanel : public juce::Component
    {
        explicit AiFxPanel (T2FMasterMixEditor& e);
        void paint (juce::Graphics&) override;
        bool hitTest (int, int y) override { return y >= 154; }   // l'en-tête reste utilisable
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override {}
        T2FMasterMixEditor& ed;
        struct K { juce::String id; const char* label; int col, row; };
        std::vector<K> kspec;
        juce::OwnedArray<t2f::ui::ImageKnob> knobs;
        juce::OwnedArray<t2f::ui::ChoicePicker> pickers;
        std::vector<std::pair<juce::String, juce::Rectangle<int>>> pickerSpec;
        juce::OwnedArray<t2f::ui::NeonCheck> checks;
        std::vector<juce::Rectangle<int>> checkRects;
        t2f::ui::HeaderButton closeBtn { juce::String::fromUTF8 ("FERMER") };
        // page 0 : AI FX (4 colonnes) ; page 1 : RADIO
        int page = 0;   // 0 : PISTE FX, 1 : DÉTECTION IA (affichage du haut)
        std::unique_ptr<t2f::ui::FxTrackView> trackView;
        t2f::ui::HeaderButton tabTrack { "FX TRACK" }, tabDetect { "AI DETECTION" },
                              followBtn { "FOLLOW" }, zoomOut { juce::String::fromUTF8 ("−") }, zoomIn { "+" }, clearBtn { "CLEAR ALL" };
        void setPage (int p);
        // boutons DÉCLENCHER (paramètres automatisables)
        struct ParamPill : public t2f::ui::HeaderButton
        {
            ParamPill (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& cap) : HeaderButton (cap)
            { setClickingTogglesState (true); att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, id, *this); }
            std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
        };
        juce::OwnedArray<ParamPill> trig;
        // page RADIO
        std::unique_ptr<t2f::ui::NeonCheck> radioCheck;
        std::unique_ptr<t2f::ui::ChoicePicker> radioPicker;
        juce::OwnedArray<t2f::ui::ImageKnob> radioKnobs;
        juce::StringArray radioKnobIds, radioKnobLabels;
        // colonnes : page 0 = effets voix (5), page 1 = tape stop / auto-pan / refrain
        int colPage = 0;
        void setColPage (int p);
        std::vector<int> pickerCol, checkCol;
        t2f::ui::HeaderButton tabVoice { "VOICE FX" }, tabCreative { "TAPE STOP / AUTO-PAN / CHORUS" };
    };

    struct KnobSpec { juce::String id; float x, y, s; juce::String label; int kind; float ly; float fs; bool bipolar; };

    juce::Component root;
    Background background { *this };
    Overlay overlay { *this };
    LicensePanel licensePanel { *this };
    AiFxPanel aiPanel { *this };
    t2f::ui::HeaderButton aiBtn { "AI FX" };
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
    juce::String toast;
    juce::int64 toastUntil = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (T2FMasterMixEditor)
};
