#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <map>

namespace t2f::ui
{
    // =========================================================================
    // Langue de l'interface : 0 = Français, 1 = English (réglages ⚙). Tout le texte affiché passe par tr().
    // =========================================================================
    inline std::atomic<int>& langIndex() { static std::atomic<int> l { 0 }; return l; }
    inline bool isEnglish() { return langIndex().load() == 1; }

    // tr ("ANGLAIS", "FRANÇAIS")
    inline juce::String tr (const char* en, const char* fr) { return juce::String::fromUTF8 (isEnglish() ? en : fr); }
    inline juce::String tr (const juce::String& en, const juce::String& fr) { return isEnglish() ? en : fr; }

    // Mots de l'interface d'origine (en anglais) → français
    inline juce::String L (const juce::String& en)
    {
        if (isEnglish()) return en;
        static const std::map<juce::String, const char*> m {
            { "ACTIVE REDUCTION", "RÉDUCTION ACTIVE" }, { "ROOM ECHO", "ÉCHO DE PIÈCE" }, { "DAMPENING", "AMORTI" },
            { "CLARITY", "CLARTÉ" }, { "LUSH REVERB", "RÉVERB" }, { "SPACE WIDTH", "LARGEUR" },
            { "DETUNE", "DÉSACCORD" }, { "HIGH", "AIGUS" }, { "ATTACK", "ATTAQUE" }, { "RELEASE", "RELÂCHE" },
            { "HEAVY CLEANSE", "NETTOYAGE FORT" }, { "HARMONIC RECOVERY", "HARMONIQUES" }, { "LIVE MONITOR", "LIVE MONITOR" },
            { "AUTO-GAIN", "AUTO-GAIN" }, { "PURITY", "PURETÉ" }, { "DIMENSION", "DIMENSION" },
            { "DRIVE", "DRIVE" }, { "VOICES", "VOIX" }, { "VOICE", "VOIX" }, { "BYPASS", "BYPASS" },
            { "MALE", "HOMME" }, { "FEMALE", "FEMME" }, { "SPEECH", "PAROLE" }, { "RAP", "RAP" }, { "CINEMATIC", "CINÉMA" },
            { "CUSTOM", "PERSO" }, { "Tube", "Tube" }, { "Tape", "Bande" }, { "Warmth", "Chaleur" },
            { "SCALE", "GAMME" }, { "OVERSAMPLING", "SURÉCHANT." }, { "LATENCY", "LATENCE" },
            { "SENS.", "SENS." }, { "RATIO", "RATIO" }, { "AUTO-PITCH", "AUTO-PITCH" }, { "MIX", "MIX" },
            { "RETUNE", "RETUNE" }, { "HUMANIZE", "HUMANIZE" }, { "KEY", "TONALITÉ" },
            { "ENABLE AI FX", "ACTIVER AI FX" }, { "ECHO", "ÉCHO" }, { "TRIGGER", "DÉCLENCHER" },
            { "FX TRACK", "PISTE FX" }, { "AI DETECTION", "DÉTECTION IA" }, { "FOLLOW", "SUIVRE" },
            { "CLEAR ALL", "EFFACER TOUT" }, { "CLOSE", "FERMER" }, { "VOICE FX", "EFFETS VOIX" }, { "AUTO-PAN", "AUTO-PAN" },
            { "TAPE STOP", "TAPE STOP" }, { "SELECT", "SÉLECTION" }, { "PENCIL", "CRAYON" }, { "ERASER", "GOMME" },
            { "AUTO AI", "AUTO IA" }, { "LIVE AI", "IA EN DIRECT" }, { "MAIN", "MAIN" }, { "REFRAIN", "REFRAIN" }, { "RADIO", "RADIO" },
            { "TAPE STOP / AUTO-PAN / CHORUS", "TAPE STOP / AUTO-PAN / REFRAIN" }, { "CHROMATIC", "CHROMATIQUE" }, { "KEY + SCALE", "TONALITÉ + GAMME" }, { "ON", "ON" }, { "OFF", "OFF" },
        };
        auto it = m.find (en);
        return it != m.end() ? juce::String::fromUTF8 (it->second) : en;
    }

    // info-bulle bilingue : le texte de la langue choisie est pris au moment de l'affichage
    inline juce::String tt (const char* en, const char* fr) { return juce::String::fromUTF8 (en) + juce::String::charToString (0x1f) + juce::String::fromUTF8 (fr); }
    inline juce::String pickLang (const juce::String& s)
    {
        const int i = s.indexOfChar (0x1f);
        if (i < 0) return s;
        return isEnglish() ? s.substring (0, i) : s.substring (i + 1);
    }

    // Textes des listes de choix (définis en français dans les paramètres) → anglais
    inline juce::String trChoice (const juce::String& fr)
    {
        if (! isEnglish()) return fr;
        static const std::map<juce::String, juce::String> m {
            { "Classique", "Classic" }, { juce::String::fromUTF8 ("Doux (montée lente)"), "Soft (slow rise)" },
            { "Shimmer (+1 octave)", "Shimmer (+1 octave)" }, { "Sombre", "Dark" }, { juce::String::fromUTF8 ("Gaté (coupé net)"), "Gated (hard cut)" },
            { juce::String::fromUTF8 ("Écho inversé (après)"), "Reverse echo (after)" }, { "Remplacer le dernier mot", "Replace last word" },
            { juce::String::fromUTF8 ("Montée avant la phrase"), "Rise before phrase" },
            { "Mot entier", "Whole word" }, { juce::String::fromUTF8 ("Juste après"), "Right after" },
            { juce::String::fromUTF8 ("Après 1/16"), "After 1/16" }, { juce::String::fromUTF8 ("Après 1/8"), "After 1/8" }, { juce::String::fromUTF8 ("Après 1/4"), "After 1/4" },
            { "Dernier mot", "Last word" }, { "Premier mot", "First word" }, { "Les deux", "Both" },
            { "Fin de phrase", "End of phrase" }, { "Continu", "Continuous" },
            { juce::String::fromUTF8 ("Numérique (propre)"), "Digital (clean)" }, { "Bande (tape)", "Tape" }, { juce::String::fromUTF8 ("Radio (filtré)"), "Radio (filtered)" },
            { "Tape (chaud)", "Tape (warm)" }, { "Lo-fi (sale)", "Lo-fi (dirty)" }, { "Premier mot (avant la phrase)", "First word (before phrase)" }, { "Pitch qui monte", "Pitch up" }, { "Pitch qui descend", "Pitch down" },
            { "Filtre qui s'ouvre", "Filter opens" }, { "Filtre qui se ferme", "Filter closes" }, { "Tape stop", "Tape stop" },
            { juce::String::fromUTF8 ("Reverse alterné"), "Alternating reverse" },
            { juce::String::fromUTF8 ("Roll progressif G/D"), "Progressive L/R roll" },
            { juce::String::fromUTF8 ("Glitch (CD rayé)"), "Glitch (skipping CD)" },
            { "Auto (IA)", "Auto (AI)" }, { juce::String::fromUTF8 ("Toutes les phrases"), "Every phrase" },
            { "1 phrase sur 2", "Every 2nd phrase" }, { "1 phrase sur 4", "Every 4th phrase" }, { juce::String::fromUTF8 ("Manuel (déclencheurs)"), "Manual (triggers)" },
            { "Radio", "Radio" }, { juce::String::fromUTF8 ("Téléphone"), "Telephone" }, { juce::String::fromUTF8 ("Mégaphone"), "Megaphone" }, { "Talkie-walkie", "Walkie-talkie" },
            { "1/4 temps", "1/4 beat" }, { "1/2 temps", "1/2 beat" }, { "1 temps", "1 beat" }, { "2 temps", "2 beats" }, { "1 mesure", "1 bar" }, { "Tout le bloc", "Whole block" }, { "Libre", "Free" },
            { "Majeure", "Major" }, { "Mineure", "Minor" }, { "Mineure harmonique", "Harmonic minor" }, { "Penta majeure", "Major pentatonic" },
            { "Penta mineure", "Minor pentatonic" }, { "Blues", "Blues" }, { "Dorien", "Dorian" }, { "Phrygien", "Phrygian" }, { "Chromatique", "Chromatic" },
        };
        auto it = m.find (fr);
        if (it != m.end()) return it->second;
        if (fr.contains (juce::String::fromUTF8 ("pointée"))) return fr.replace (juce::String::fromUTF8 ("pointée"), "dotted");
        if (fr.contains ("triolet")) return fr.replace ("triolet", "triplet");
        if (fr.endsWith (" mesures")) return fr.replace (" mesures", " bars");
        if (fr.endsWith (" mesure")) return fr.replace (" mesure", " bar");
        return fr;
    }
}
