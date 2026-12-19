// Rendu de la vidéo de démonstration : la vraie voix passe dans le vrai plugin,
// l'interface est dessinée image par image, le son traité est enregistré.
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/PluginEditor.h"
#include "../Source/ui/WaveformFxEditor.h"
#include <cstdio>
#include <cstdlib>
#ifdef _WIN32
 #define popen _popen
 #define pclose _pclose
#endif

using namespace t2f::ui;

namespace
{
    constexpr int VW = 1080, VH = 1920, FPS = 30;
    constexpr double SR = 48000.0;
    constexpr int SPF = (int) (SR / FPS);   // échantillons par image

    struct Section
    {
        juce::String title, subtitle, tag;
        double dur = 7.0;
        juce::Rectangle<float> crop;            // vide = plugin entier
        int prep = 0;                           // 0 aucun, 1 bruit ajouté, 2 pièce ajoutée
        int preset = 0;
        bool abSplit = true;                    // AVANT / APRÈS au milieu
        bool bypassBefore = false;              // AVANT = son d'origine (bypass)
        bool repeat = false;
        bool showAi = false;
        bool useStart = false;
        bool triple = false;                    // brute / avec T2F / avec T2F + prod (même phrase 3 fois)                    // APRÈS rejoue exactement la même phrase
        std::function<void (T2FMasterMixProcessor&, double /*t*/, double /*dur*/)> automate;
        int kind = 0;                           // 0 module, 1 intro, 2 outro, 3 preset, 7 AI FX peint, 8 options
        std::vector<t2f::FxBlock> blocks;       // kind 7 : effets peints (en noires)
    };

    void setP (T2FMasterMixProcessor& p, const char* id, float v)
    {
        if (auto* prm = p.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    }
    double bpmV2() { return std::getenv ("T2F_BPM") ? std::atof (std::getenv ("T2F_BPM")) : 120.0; }
    double ppq0V2() { return std::getenv ("T2F_PPQ0") ? std::atof (std::getenv ("T2F_PPQ0")) : 0.0; }
    double qOf (double sec) { return (sec + ppq0V2()) * bpmV2() / 60.0; }
    const char* fxName (int type)
    {
        static const char* n[] = { "BACKVERB", "REVERSE", "\xc3\x89" "CHO", "STUTTER", "RADIO", "TAPE STOP", "AUTO-PAN", "REFRAIN", "DEMON" };
        return n[juce::jlimit (0, 8, type)];
    }
    int cardOf (int type) { switch (type) { case 2: return 0; case 0: case 1: return 1; case 3: return 2; case 5: return 3; case 8: return 4; case 4: return 5; case 6: return 7; case 7: return 6; default: return 0; } }
    juce::Colour fxCol (int type)
    {
        static const juce::uint32 c[] = { 0xff2b9bff, 0xff2b9bff, 0xffff6b2b, 0xffffd12b, 0xffff3b8d, 0xffc8d0dc, 0xff5ef2a0, 0xffe8ecf4, 0xff9b51e0 };
        return juce::Colour (c[juce::jlimit (0, 8, type)]);
    }
    float ramp (double t, double t0, double len) { return (float) juce::jlimit (0.0, 1.0, (t - t0) / len); }
    float ease (float x) { return x * x * (3 - 2 * x); }

    // réglages de base pour les démonstrations : voix propre, sans effets d'espace
    void baseState (T2FMasterMixProcessor& p)
    {
        p.loadPreset (0);
        for (auto id : { pid::reverbMix, pid::spaceDelay }) setP (p, id, 0.0f);
        setP (p, pid::bypass, 0.0f);
    }

    void drawBackground (juce::Graphics& g)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0b0d14), 0, 0, juce::Colour (0xff05060a), 0, (float) VH, false));
        g.fillAll();
        auto blob = [&] (float x, float y, float r, juce::Colour c)
        {
            g.setGradientFill (juce::ColourGradient (c.withAlpha (0.28f), x, y, c.withAlpha (0.0f), x + r, y, true));
            g.fillEllipse (x - r, y - r, r * 2, r * 2);
        };
        blob (120, 260, 620, col::purple);
        blob (980, 1500, 700, col::blue);
        blob (900, 380, 420, col::pink);
        g.setColour (juce::Colours::white.withAlpha (0.025f));
        for (int x = 0; x < VW; x += 60) g.drawVerticalLine (x, 0, (float) VH);
        for (int y = 0; y < VH; y += 60) g.drawHorizontalLine (y, 0, (float) VW);
    }

    void neonTitle (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float size, juce::Colour c)
    {
        g.setFont (font (size, W::bold));
        for (auto d : { 10.0f, 6.0f, 3.0f })
        {
            g.setColour (c.withAlpha (0.10f));
            for (int k = 0; k < 8; ++k)
            {
                const float a = juce::MathConstants<float>::twoPi * k / 8.0f;
                g.drawFittedText (s, r.translated (std::cos (a) * d, std::sin (a) * d).toNearestInt(), juce::Justification::centred, 1);
            }
        }
        g.setColour (c.interpolatedWith (juce::Colours::white, 0.35f));
        g.drawFittedText (s, r.toNearestInt(), juce::Justification::centred, 1);
    }
}

int promoMain (const char* voicePath, const char* outDir)
{
    FontsHolder fonts;
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (voicePath)));
    if (rd == nullptr) { std::printf ("lecture impossible\n"); return 1; }
    juce::AudioBuffer<float> voice (2, (int) rd->lengthInSamples);
    rd->read (&voice, 0, (int) rd->lengthInSamples, 0, true, true);
    const int vlen = voice.getNumSamples();

    // ---- matières de démonstration (bruit de pièce, réverbération de salle)
    juce::Random rnd (11);
    juce::AudioBuffer<float> noise (2, vlen);
    {
        float b0 = 0, b1 = 0, b2 = 0;
        for (int i = 0; i < vlen; ++i)
        {
            const float w = rnd.nextFloat() * 2 - 1;
            b0 = 0.99765f * b0 + w * 0.0990460f; b1 = 0.96300f * b1 + w * 0.2965164f; b2 = 0.57000f * b2 + w * 1.0526913f;
            const float pink = (b0 + b1 + b2 + w * 0.1848f) * 0.05f;
            const float hum = 0.4f * (float) std::sin (2 * juce::MathConstants<double>::pi * 50 * i / SR) + 0.2f * (float) std::sin (2 * juce::MathConstants<double>::pi * 100 * i / SR);
            const float v = pink * 0.9f + hum * 0.02f;
            noise.setSample (0, i, v); noise.setSample (1, i, v * 0.9f + (rnd.nextFloat() * 2 - 1) * 0.004f);
        }
    }
    juce::AudioBuffer<float> roomy (voice);
    {
        // salle : réverbération dense (filtres en peigne + passe-tout), environ 1,4 s
        const int D[6] = { 1601, 1867, 2053, 2251, 2399, 2617 };
        for (int c = 0; c < 2; ++c)
        {
            std::vector<std::vector<float>> lines (6);
            for (int k = 0; k < 6; ++k) lines[(size_t) k].assign ((size_t) D[k] + c * 23, 0.0f);
            int idx[6] {};
            float lp[6] {};
            const float* in = voice.getReadPointer (c);
            float* out = roomy.getWritePointer (c);
            for (int i = 0; i < vlen; ++i)
            {
                float acc = 0;
                for (int k = 0; k < 6; ++k)
                {
                    auto& l = lines[(size_t) k];
                    const float o = l[(size_t) idx[k]];
                    lp[k] = o + 0.35f * (lp[k] - o);
                    l[(size_t) idx[k]] = in[i] + 0.86f * lp[k];
                    idx[k] = (idx[k] + 1) % (int) l.size();
                    acc += o;
                }
                out[i] = in[i] * 0.8f + acc * 0.11f;
            }
        }
    }

    // ---- les scènes
    std::vector<Section> S;
    auto mod = [&] (juce::String t, juce::String st, juce::Rectangle<float> crop, std::function<void (T2FMasterMixProcessor&, double, double)> a,
                    int prep = 0, bool bypassBefore = false, double dur = 7.0)
    {
        Section s; s.title = t; s.subtitle = st; s.crop = crop; s.automate = std::move (a); s.prep = prep; s.bypassBefore = bypassBefore; s.dur = dur;
        S.push_back (s);
    };
    // une rampe visible du potard au milieu de la scène
    auto knobTo = [] (const char* id, float from, float to) {
        return [=] (T2FMasterMixProcessor& p, double t, double d) { setP (p, id, from + (to - from) * ease (ramp (t, d * 0.5, 0.7))); }; };

    { Section s; s.kind = 1; s.dur = 6.0; s.abSplit = false; s.title = "T2F MASTER MIX"; s.subtitle = juce::String::fromUTF8 ("Nouvelle version : son pro, zéro artefact");
      s.automate = [] (T2FMasterMixProcessor& p, double, double) { juce::ignoreUnused (p); }; s.preset = 0; S.push_back (s); }
    { Section s; s.dur = 12.0; s.title = juce::String::fromUTF8 ("AVANT / APRÈS"); s.subtitle = juce::String::fromUTF8 ("Ta voix brute, puis la même voix dans T2F Master Mix (preset Lead Vocal)");
      s.bypassBefore = true; s.automate = [] (T2FMasterMixProcessor& p, double t, double d) { setP (p, pid::bypass, t < d * 0.5 ? 1.0f : 0.0f); };
      s.preset = 0; s.kind = 4; S.push_back (s); }
    { Section s; s.dur = 10.0; s.title = juce::String::fromUTF8 ("AVANT / APRÈS"); s.subtitle = juce::String::fromUTF8 ("Même test avec le preset Rap FR - Drill Sombre");
      s.bypassBefore = true; s.automate = [] (T2FMasterMixProcessor& p, double t, double d) { setP (p, pid::bypass, t < d * 0.5 ? 1.0f : 0.0f); };
      s.preset = juce::jmax (0, T2FMasterMixProcessor::presetNames().indexOf (juce::String::fromUTF8 ("Rap FR - Drill Sombre"))); s.kind = 4; S.push_back (s); }

    mod ("NEURAL DE-NOISE", juce::String::fromUTF8 ("Un réseau de neurones enlève le bruit de la pièce (bruit ajouté pour la démo)"),
         { 20, 244, 503, 220 }, [&] (T2FMasterMixProcessor& p, double t, double d) { setP (p, pid::dnAmount, 90.0f * ease (ramp (t, d * 0.5, 0.6))); setP (p, pid::heavyCleanse, t > d * 0.5 ? 1.0f : 0.0f); }, 1);
    mod ("DE-REVERB", juce::String::fromUTF8 ("Supprime l'écho d'une pièce qui résonne (salle ajoutée pour la démo)"),
         { 20, 462, 251, 218 }, knobTo (pid::drvAmount, 0, 85), 2);
    mod ("SPECTRAL DE-ESS", juce::String::fromUTF8 ("Adoucit les « S » et les « CH » qui sifflent"),
         { 200, 250, 330, 210 }, knobTo (pid::deessAmount, 0, 70));
    mod ("CLARITY & RESONANCES", juce::String::fromUTF8 ("Enlève la boue et les résonances : la voix passe devant"),
         { 20, 680, 505, 200 }, [&] (T2FMasterMixProcessor& p, double t, double d) { const float k = ease (ramp (t, d * 0.5, 0.7));
             setP (p, pid::clarity, 75 * k); setP (p, pid::resLow, 40 * k); setP (p, pid::resMid, 30 * k); setP (p, pid::resHigh, 40 * k); });
    mod ("AUTO-PITCH", juce::String::fromUTF8 ("Auto-tune intégré : correction douce ou effet à fond"),
         { 1404, 244, 250, 220 }, [&] (T2FMasterMixProcessor& p, double t, double d) { setP (p, pid::tuneScale, t > d * 0.5 ? 1.0f : 0.0f); setP (p, pid::tuneAmount, 100 * ease (ramp (t, d * 0.5, 0.6))); });
    mod ("FORMANT SHIFT", juce::String::fromUTF8 ("Change le timbre sans changer la note : voix de monstre… ou de chipmunk"),
         { 1404, 244, 250, 220 }, [&] (T2FMasterMixProcessor& p, double t, double d) {
             const float f = t < d * 0.2 ? 0.0f : t < d * 0.58 ? -7.0f * ease (ramp (t, d * 0.2, 0.5)) : -7.0f + 14.0f * ease (ramp (t, d * 0.58, 0.6));
             setP (p, pid::formant, f); }, 0, false, 8.0);
    mod ("TUBE & SATURATION", juce::String::fromUTF8 ("Chaleur des lampes, de la bande ou douceur analogique"),
         { 1654, 244, 252, 220 }, [&] (T2FMasterMixProcessor& p, double t, double d) { setP (p, pid::satDrive, 60 * ease (ramp (t, d * 0.5, 0.7))); setP (p, pid::satMode, t > d * 0.78 ? 1.0f : 0.0f); });
    mod ("VOCAL SPACE", juce::String::fromUTF8 ("Réverb « lush » et delay calé sur le tempo, à placer dans l'espace"),
         { 1404, 462, 502, 218 }, [&] (T2FMasterMixProcessor& p, double t, double d) { const float k = ease (ramp (t, d * 0.5, 0.8));
             setP (p, pid::reverbMix, 45 * k); setP (p, pid::spaceDelay, 15 + 30 * k); setP (p, pid::spaceSize, 40 + 40 * k); setP (p, pid::spaceWidth, 70 + 30 * k); }, 0, false, 8.0);
    mod ("DOUBLER & CHORUS", juce::String::fromUTF8 ("Jusqu'à 4 voix doublées, larges et vivantes"),
         { 1404, 680, 302, 200 }, [&] (T2FMasterMixProcessor& p, double t, double d) { const float k = ease (ramp (t, d * 0.5, 0.8));
             setP (p, pid::dblVoices, std::round (4 * k)); setP (p, pid::dblSpread, 60 + 40 * k); setP (p, pid::dblDetune, 8 + 8 * k); });
    mod ("AIR & SHINE", juce::String::fromUTF8 ("De l'air et de la brillance dans les aigus"),
         { 1705, 680, 201, 200 }, knobTo (pid::air, 0, 95));
    mod ("OPTICAL COMPRESSOR", juce::String::fromUTF8 ("Compression optique : une voix régulière et collée au micro"),
         { 20, 947, 638, 208 }, [&] (T2FMasterMixProcessor& p, double t, double d) { const float k = ease (ramp (t, d * 0.5, 0.7));
             setP (p, pid::compAmount, 80 * k); setP (p, pid::compRatio, 3 + 3 * k); });
    mod ("DYNAMIC EQ / AIR BAND", juce::String::fromUTF8 ("Un EQ qui n'agit que quand il le faut"),
         { 657, 947, 611, 208 }, [&] (T2FMasterMixProcessor& p, double t, double d) { const float k = ease (ramp (t, d * 0.5, 0.8));
             setP (p, pid::deq1Gain, -6 * k); setP (p, pid::deq2Gain, 5 * k); setP (p, pid::deq3Gain, 7 * k); setP (p, pid::deq2Freq, 1800 + 1400 * k); });
    mod ("FINAL LIMITER", juce::String::fromUTF8 ("Plus fort sans écraser la voix, mesure LUFS en direct"),
         { 1267, 947, 639, 208 }, knobTo (pid::limDrive, 0, 8));

    { Section s; s.kind = 5; s.dur = 9.0; s.abSplit = false; s.title = "AI ASSIST";
      s.subtitle = juce::String::fromUTF8 ("Il écoute ta voix 6 secondes et règle tout le plugin tout seul");
      s.automate = [] (T2FMasterMixProcessor& p, double t, double) { juce::ignoreUnused (p, t); }; S.push_back (s); }

    // ---- presets
    struct PS { int idx; };
    const juce::StringArray names = T2FMasterMixProcessor::presetNames();
    const char* pick[] = { "Rap FR - Drill Sombre", "Rap FR - Marseille Auto-Tune", "Rap FR - Afro Mélodique", "Cloud Rap - Planant",
                           "Trap - Melodic Auto-Tune", "Boom Bap - Old School Warm", "R&B - Silky Harmonies", "Cinematic Voice - Wide Space",
                           "Chiptune - 8-Bit Robot", "Monster Voice (Formant -)", "Podcast / Speech - Broadcast Clean", "Lead Vocal - Pure Clarity & Lush Depth" };
    int pnum = 0;
    for (auto* n : pick)
    {
        const int idx = names.indexOf (juce::String::fromUTF8 (n));
        if (idx < 0) { std::printf ("preset introuvable %s\n", n); continue; }
        Section s; s.kind = 3; s.dur = 4.5; s.abSplit = false; s.preset = idx;
        s.title = names[idx]; s.subtitle = T2FMasterMixProcessor::presetCategory (idx);
        s.tag = "PRESET " + juce::String (++pnum) + " / " + juce::String (juce::numElementsInArray (pick)) + juce::String::fromUTF8 ("  •  39 au total");
        s.automate = [] (T2FMasterMixProcessor&, double, double) {};
        S.push_back (s);
    }
    { Section s; s.kind = 2; s.dur = 7.0; s.abSplit = false; s.preset = 0; s.title = "T2F MASTER MIX";
      s.automate = [] (T2FMasterMixProcessor&, double, double) {}; S.push_back (s); }

    if (std::getenv ("T2F_PROMO_V2") != nullptr)
    {
        S.clear();
        const juce::StringArray nm = T2FMasterMixProcessor::presetNames();
        const int pv = juce::jmax (0, nm.indexOf ("Rap FR - Voix Devant"));
        // starts (secondes dans la chanson) : T2F_STARTS ; blocs en secondes : T2F_FX1 / T2F_FX2 = "type:debut:fin,..."
        auto blocksFrom = [] (const char* env)
        {
            std::vector<t2f::FxBlock> v;
            if (auto* e = std::getenv (env))
                for (auto& item : juce::StringArray::fromTokens (e, ",", ""))
                {
                    auto f = juce::StringArray::fromTokens (item, ":", "");
                    if (f.size() == 3) v.push_back ({ f[0].getIntValue(), qOf (f[1].getDoubleValue()), qOf (f[2].getDoubleValue()) });
                }
            return v;
        };
        { Section s; s.kind = 1; s.dur = 3.5; s.abSplit = false; s.useStart = true; s.preset = pv;
          s.title = "T2F MASTER MIX V2.0"; s.subtitle = juce::String::fromUTF8 ("Le plugin vocal gratuit : nettoyage, auto-tune, effets IA, mastering");
          s.tag = "NOUVEAU"; s.automate = [] (T2FMasterMixProcessor&, double, double) {}; S.push_back (s); }
        { Section s; s.kind = 4; s.dur = 10.8; s.repeat = true; s.bypassBefore = true; s.useStart = true; s.preset = pv;
          s.title = juce::String::fromUTF8 ("AVANT / APRÈS"); s.subtitle = juce::String::fromUTF8 ("Ta voix brute, puis la même phrase dans T2F (preset Rap FR - Voix Devant)");
          s.automate = [] (T2FMasterMixProcessor& p, double t, double d) { setP (p, pid::bypass, t < d * 0.5 ? 1.0f : 0.0f); };
          S.push_back (s); }
        { Section s; s.kind = 4; s.dur = 8.0; s.repeat = true; s.useStart = true; s.preset = pv; s.crop = { 1404, 244, 250, 220 };
          s.title = "AUTO-PITCH PRO"; s.subtitle = juce::String::fromUTF8 ("Tonalité, gamme, vitesse, humanize : du naturel à l'effet à fond");
          s.automate = [] (T2FMasterMixProcessor& p, double t, double d)
          { setP (p, pid::bypass, 0.0f); const bool on = t >= d * 0.5; setP (p, pid::tuneScale, on ? 1.0f : 0.0f); setP (p, pid::tuneAmount, on ? 95.0f : 0.0f);
            setP (p, pid::tuneRetune, on ? 0.0f : 101.0f); };
          S.push_back (s); }
        // un effet par scène : T2F_FXLIST = "type|debut|fin|titre|sous-titre|id=v,id=v;..." (temps en secondes dans la chanson)
        if (auto* e = std::getenv ("T2F_FXLIST"))
        {
            auto list = juce::StringArray::fromTokens (juce::String::fromUTF8 (e), ";", "");
            int num = 0;
            for (auto& item : list)
            {
                auto f = juce::StringArray::fromTokens (item, "|", "");
                if (f.size() < 6) continue;
                Section s; s.kind = 7; s.dur = 5.5; s.useStart = true; s.preset = pv; s.showAi = true; s.abSplit = false;
                s.blocks = { { f[0].getIntValue(), qOf (f[1].getDoubleValue()), qOf (f[2].getDoubleValue()) } };
                s.title = f[3]; s.subtitle = f[4];
                s.tag = "AI FX  " + juce::String::fromUTF8 ("•") + "  EFFET " + juce::String (++num) + " / " + juce::String (list.size());
                std::vector<std::pair<juce::String, float>> sets;
                for (auto& kv : juce::StringArray::fromTokens (f[5], ",", ""))
                    if (kv.contains ("=")) sets.push_back ({ kv.upToFirstOccurrenceOf ("=", false, false), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue() });
                s.automate = [sets] (T2FMasterMixProcessor& p, double, double)
                {
                    setP (p, pid::bypass, 0.0f);
                    for (auto& kv : sets) setP (p, kv.first.toRawUTF8(), kv.second);
                };
                S.push_back (s);
            }
        }
        { Section s; s.kind = 8; s.dur = 7.5; s.useStart = true; s.preset = pv; s.abSplit = false;
          s.title = "TOUTES LES OPTIONS"; s.subtitle = juce::String::fromUTF8 ("Tout ce qu'il faut pour ta voix, dans un seul plugin");
          s.automate = [] (T2FMasterMixProcessor&, double, double) {}; S.push_back (s); }
        { Section s; s.kind = 2; s.dur = 5.0; s.abSplit = false; s.useStart = true; s.preset = pv; s.title = "T2F MASTER MIX";
          s.tag = juce::String::fromUTF8 ("100 % GRATUIT"); s.automate = [] (T2FMasterMixProcessor&, double, double) {}; S.push_back (s); }
    }
    else if (std::getenv ("T2F_PROMO_AD") != nullptr)
    {
        S.clear();
        { Section s; s.kind = 1; s.dur = 3.5; s.abSplit = false; s.useStart = true; s.preset = 0;
          s.title = juce::String::fromUTF8 ("TA VOIX SONNE AMATEUR ?"); s.subtitle = juce::String::fromUTF8 ("Écoute la différence.");
          s.tag = juce::String::fromUTF8 ("AVANT  ➜  APRÈS  •  1 CLIC");
          s.automate = [] (T2FMasterMixProcessor& p, double, double) { setP (p, pid::bypass, 1.0f); }; S.push_back (s); }
        const char* ab[][2] = { { "Rap FR - Drill Sombre", "Preset Drill Sombre" }, { "Rap FR - Afro Mélodique", "Preset Afro Mélodique" } };
        const juce::StringArray nm = T2FMasterMixProcessor::presetNames();
        for (auto& a : ab)
        {
            Section s; s.kind = 4; s.dur = 7.8; s.repeat = true; s.bypassBefore = true; s.useStart = true;
            s.preset = juce::jmax (0, nm.indexOf (juce::String::fromUTF8 (a[0])));
            s.title = juce::String::fromUTF8 ("AVANT / APRÈS"); s.subtitle = juce::String::fromUTF8 (a[1]);
            s.automate = [] (T2FMasterMixProcessor& p, double t, double d) { setP (p, pid::bypass, t < d * 0.5 ? 1.0f : 0.0f); };
            S.push_back (s);
        }
        { Section s; s.kind = 4; s.dur = 7.8; s.repeat = true; s.showAi = true; s.preset = 0; s.abSplit = false;
          s.title = "AI FX"; s.subtitle = juce::String::fromUTF8 ("Même phrase : sans effets  ➜  avec AI FX");
          s.automate = [] (T2FMasterMixProcessor& p, double t, double d)
          {
              setP (p, pid::bypass, 0.0f); setP (p, pid::aiOn, 1.0f); setP (p, pid::aiRate, 1.0f); setP (p, pid::aiAmount, 50.0f);
              setP (p, pid::bvLength, 2.0f); setP (p, pid::ecDiv, 7.0f);
              setP (p, pid::stFx, 1.0f);
              const float on = t >= d * 0.5 - t2f::dsp::AiFx::lookSec ? 1.0f : 0.0f;   // l'IA décide 2 s en avance
              setP (p, pid::bvOn, on); setP (p, pid::ecOn, on); setP (p, pid::stOn, on); setP (p, pid::rvOn, 0.0f);
          };
          S.push_back (s); }
        { Section s; s.kind = 2; s.dur = 5.0; s.abSplit = false; s.useStart = true; s.preset = 0; s.title = "T2F MASTER MIX";
          s.tag = juce::String::fromUTF8 ("100 % GRATUIT");
          s.automate = [] (T2FMasterMixProcessor&, double, double) {}; S.push_back (s); }
    }
    else if (std::getenv ("T2F_PROMO_MODES") != nullptr)
    {
        S.clear();
        { Section s; s.kind = 1; s.dur = 4.0; s.abSplit = false; s.title = "AI FX";
          s.subtitle = juce::String::fromUTF8 ("Tous les modes, sur ta voix et ta prod");
          s.automate = [] (T2FMasterMixProcessor&, double, double) {}; s.preset = 0; S.push_back (s); }
        // famille, mode, description, réglages, effet activé
        struct M { const char* fam; const char* mode; const char* sub; std::function<void (T2FMasterMixProcessor&)> cfg; const char* flag; };
        auto bv = [] (int m) { return [m] (T2FMasterMixProcessor& p) { setP (p, pid::bvMode, (float) m); setP (p, pid::bvLength, 2); setP (p, pid::bvLevel, 75); }; };
        auto rv = [] (int m) { return [m] (T2FMasterMixProcessor& p) { setP (p, pid::rvMode, (float) m); setP (p, pid::rvReverb, 40); setP (p, pid::rvLevel, 65); }; };
        auto ecS = [] (int st) { return [st] (T2FMasterMixProcessor& p) { setP (p, pid::ecMode, 0); setP (p, pid::ecStyle, (float) st); setP (p, pid::ecDiv, 7); setP (p, pid::ecFeedback, 45); setP (p, pid::ecLevel, 85); }; };
        auto ecM = [] (int m) { return [m] (T2FMasterMixProcessor& p) { setP (p, pid::ecMode, (float) m); setP (p, pid::ecStyle, 0); setP (p, pid::ecDiv, 8); setP (p, pid::ecFeedback, 40); setP (p, pid::ecLevel, m == 2 ? 45.0f : 80.0f); }; };
        auto stF = [] (int fx, int tgt) { return [fx, tgt] (T2FMasterMixProcessor& p) { setP (p, pid::stTarget, (float) tgt); setP (p, pid::stFx, (float) fx); setP (p, pid::stDiv, 4); setP (p, pid::stRepeats, 4); setP (p, pid::stDecay, 70); setP (p, pid::stLevel, 60); }; };
        std::vector<M> modes = {
            { "BACKVERB", "Classique",            "La réverb inversée monte jusqu'au premier mot", bv (0), pid::bvOn },
            { "BACKVERB", "Doux (montée lente)",  "Montée plus progressive et plus discrète",      bv (1), pid::bvOn },
            { "BACKVERB", "Shimmer (+1 octave)",  "La montée scintille une octave au-dessus",      bv (2), pid::bvOn },
            { "BACKVERB", "Sombre",               "Montée filtrée, plus grave et plus dark",       bv (3), pid::bvOn },
            { "BACKVERB", "Gaté (coupé net)",     "Montée pleine puis coupure nette sur le mot",   bv (4), pid::bvOn },
            { "REVERSE", "Écho inversé (après)",  "Le dernier mot rejoué à l'envers après la phrase", rv (0), pid::rvOn },
            { "REVERSE", "Remplacer le dernier mot", "Le dernier mot est remplacé par sa version inversée", rv (1), pid::rvOn },
            { "REVERSE", "Montée avant la phrase", "Le premier mot à l'envers monte avant la phrase", rv (2), pid::rvOn },
            { "ÉCHO", "Style Numérique (propre)", "1/8 pointée, ping-pong, feedback 45 %",          ecS (0), pid::ecOn },
            { "ÉCHO", "Style Tape (chaud)",       "Répétitions chaudes et légèrement ondulées",     ecS (1), pid::ecOn },
            { "ÉCHO", "Style Radio (filtré)",     "Répétitions filtrées comme une vieille radio",   ecS (2), pid::ecOn },
            { "ÉCHO", "Style Lo-fi (sale)",       "Répétitions granuleuses et dégradées",           ecS (3), pid::ecOn },
            { "ÉCHO", "Mode Fin de phrase",       "Toute la fin de phrase part en écho (1/8)",      ecM (1), pid::ecOn },
            { "ÉCHO", "Mode Continu",             "Écho permanent qui baisse quand tu rappes",      ecM (2), pid::ecOn },
            { "STUTTER", "FX Classique",          "Le dernier mot haché en 1/16, 4 fois",           stF (0, 0), pid::stOn },
            { "STUTTER", "FX Pitch qui monte",    "Chaque répétition monte d'un demi-ton",          stF (1, 0), pid::stOn },
            { "STUTTER", "FX Pitch qui descend",  "Chaque répétition descend d'un demi-ton",        stF (2, 0), pid::stOn },
            { "STUTTER", "FX Filtre qui s'ouvre", "Les répétitions s'éclaircissent",                stF (3, 0), pid::stOn },
            { "STUTTER", "FX Filtre qui se ferme", "Les répétitions s'assombrissent",               stF (4, 0), pid::stOn },
            { "STUTTER", "FX Tape stop",          "Les répétitions ralentissent comme une cassette", stF (5, 0), pid::stOn },
            { "STUTTER", "FX Reverse alterné",    "Une répétition sur deux à l'envers",             stF (6, 0), pid::stOn },
            { "STUTTER", "Cible Premier mot",     "« c-c-c-c'est » : le hachage arrive avant la phrase", stF (0, 1), pid::stOn },
        };
        for (auto& m : modes)
        {
            Section s; s.kind = 6; s.dur = 9.76; s.showAi = true; s.preset = 0; s.abSplit = false;
            s.title = juce::String::fromUTF8 (m.fam); s.tag = juce::String::fromUTF8 (m.mode); s.subtitle = juce::String::fromUTF8 (m.sub);
            auto cfg = m.cfg; const juce::String flag (m.flag);
            s.automate = [cfg, flag] (T2FMasterMixProcessor& p, double, double)
            {
                setP (p, pid::bypass, 0.0f);
                setP (p, pid::aiOn, 1.0f); setP (p, pid::aiRate, 1.0f); setP (p, pid::aiAmount, 55.0f);
                for (auto id : { pid::bvOn, pid::rvOn, pid::ecOn, pid::stOn }) setP (p, id, 0.0f);
                cfg (p);
                setP (p, flag.toRawUTF8(), 1.0f);
            };
            S.push_back (s);
        }
        { Section s; s.kind = 2; s.dur = 5.0; s.abSplit = false; s.preset = 0; s.title = "T2F MASTER MIX";
          s.automate = [] (T2FMasterMixProcessor&, double, double) {}; S.push_back (s); }
    }
    else if (std::getenv ("T2F_PROMO_AI") != nullptr)
    {
        S.clear();
        { Section s; s.kind = 1; s.dur = 4.0; s.abSplit = false; s.title = "AI FX";
          s.subtitle = juce::String::fromUTF8 ("Backverb • Reverse • Écho • Stutter, placés par l'IA");
          s.automate = [] (T2FMasterMixProcessor&, double, double) {}; s.preset = 0; S.push_back (s); }
        struct Demo { const char* title; const char* sub; std::function<void (T2FMasterMixProcessor&)> cfg; std::vector<const char*> flags; };
        std::vector<Demo> demos = {
            { "BACKVERB", "Mode Classique, longueur 1/2 : la réverb monte avant chaque phrase",
              [] (T2FMasterMixProcessor& p) { setP (p, pid::bvMode, 0); setP (p, pid::bvLength, 2); setP (p, pid::bvLevel, 70); }, { pid::bvOn } },
            { "REVERSE", "Écho inversé avec réverb, juste après le dernier mot",
              [] (T2FMasterMixProcessor& p) { setP (p, pid::rvMode, 0); setP (p, pid::rvReverb, 45); setP (p, pid::rvLevel, 60); }, { pid::rvOn } },
            { "ÉCHO", "1/8 pointée, ping-pong, style Tape, feedback 45 %, toutes les phrases",
              [] (T2FMasterMixProcessor& p) { setP (p, pid::ecMode, 0); setP (p, pid::ecDiv, 7); setP (p, pid::ecStyle, 1); setP (p, pid::ecFeedback, 45); setP (p, pid::ecLevel, 85); setP (p, pid::aiRate, 1); }, { pid::ecOn } },
            { "STUTTER", "Dernier mot, 1/16, 4 répétitions, pitch qui monte",
              [] (T2FMasterMixProcessor& p) { setP (p, pid::stTarget, 0); setP (p, pid::stDiv, 4); setP (p, pid::stRepeats, 4); setP (p, pid::stFx, 1); setP (p, pid::stLevel, 55); }, { pid::stOn } },
            { "TOUT ENSEMBLE", "Fréquence Auto (IA) : l'IA choisit où mettre chaque effet",
              [] (T2FMasterMixProcessor& p) { setP (p, pid::bvLength, 2); setP (p, pid::ecDiv, 7); setP (p, pid::rvReverb, 45); }, { pid::bvOn, pid::rvOn, pid::ecOn, pid::stOn } },
        };
        for (auto& d : demos)
        {
            Section s; s.kind = 4; s.dur = 15.6; s.repeat = true; s.showAi = true; s.preset = 0;
            s.title = juce::String::fromUTF8 (d.title); s.subtitle = juce::String::fromUTF8 (d.sub);
            auto cfg = d.cfg; auto flags = d.flags;
            s.automate = [cfg, flags] (T2FMasterMixProcessor& p, double t, double dd)
            {
                setP (p, pid::bypass, 0.0f);
                setP (p, pid::aiOn, 1.0f); setP (p, pid::aiRate, 0.0f); setP (p, pid::aiAmount, 55.0f);
                cfg (p);
                for (auto id : { pid::bvOn, pid::rvOn, pid::ecOn, pid::stOn }) setP (p, id, 0.0f);
                if (t >= dd * 0.5) for (auto id : flags) setP (p, id, 1.0f);
            };
            S.push_back (s);
        }
        { Section s; s.kind = 2; s.dur = 5.0; s.abSplit = false; s.preset = 0; s.title = "T2F MASTER MIX";
          s.automate = [] (T2FMasterMixProcessor&, double, double) {}; S.push_back (s); }
    }
    else if (std::getenv ("T2F_PROMO_3") != nullptr)
    {
        S.clear();
        { Section s; s.kind = 1; s.dur = 4.0; s.abSplit = false; s.title = juce::String::fromUTF8 ("TA VOIX SONNE PRO");
          s.subtitle = juce::String::fromUTF8 ("Voix brute  •  avec T2F  •  sur la prod");
          s.automate = [] (T2FMasterMixProcessor&, double, double) {}; s.preset = 0; S.push_back (s); }
        const char* ab[] = { "Lead Vocal - Pure Clarity & Lush Depth", "Rap FR - Drill Sombre", "Rap FR - Sombre & Intime",
                             "Rap FR - Afro Mélodique", "R&B - Silky Harmonies" };
        const juce::StringArray nm = T2FMasterMixProcessor::presetNames();
        for (auto* n : ab)
        {
            const int idx = nm.indexOf (juce::String::fromUTF8 (n));
            if (idx < 0) { std::printf ("preset introuvable %s\n", n); continue; }
            Section s; s.kind = 4; s.dur = 17.6; s.triple = true; s.bypassBefore = true; s.preset = idx;
            s.title = nm[idx].upToFirstOccurrenceOf (" - ", false, false).length() < 8 ? nm[idx] : nm[idx].upToFirstOccurrenceOf (" - ", false, false);
            s.title = nm[idx];
            s.subtitle = T2FMasterMixProcessor::presetCategory (idx);
            s.automate = [] (T2FMasterMixProcessor& p, double t, double d) { setP (p, pid::bypass, t < d / 3.0 ? 1.0f : 0.0f); };
            S.push_back (s);
        }
        { Section s; s.kind = 2; s.dur = 5.0; s.abSplit = false; s.preset = 0; s.title = "T2F MASTER MIX";
          s.automate = [] (T2FMasterMixProcessor&, double, double) {}; S.push_back (s); }
    }
    else if (std::getenv ("T2F_PROMO_AB") != nullptr)
    {
        S.clear();
        { Section s; s.kind = 1; s.dur = 5.0; s.abSplit = false; s.title = juce::String::fromUTF8 ("TA VOIX SONNE PRO");
          s.subtitle = juce::String::fromUTF8 ("Avant / après avec T2F Master Mix");
          s.automate = [] (T2FMasterMixProcessor&, double, double) {}; s.preset = 0; S.push_back (s); }
        const char* ab[] = { "Lead Vocal - Pure Clarity & Lush Depth", "Rap FR - Drill Sombre", "Rap FR - Marseille Auto-Tune",
                             "Rap FR - Afro Mélodique", "R&B - Silky Harmonies", "Cloud Rap - Planant" };
        const juce::StringArray nm = T2FMasterMixProcessor::presetNames();
        for (auto* n : ab)
        {
            const int idx = nm.indexOf (juce::String::fromUTF8 (n));
            if (idx < 0) { std::printf ("preset introuvable %s\n", n); continue; }
            Section s; s.kind = 4; s.dur = 12.0; s.repeat = true; s.bypassBefore = true; s.preset = idx;
            s.title = juce::String::fromUTF8 ("AVANT / APRÈS");
            s.subtitle = juce::String::fromUTF8 ("La même phrase, puis avec : ") + nm[idx];
            s.automate = [] (T2FMasterMixProcessor& p, double t, double d) { setP (p, pid::bypass, t < d * 0.5 ? 1.0f : 0.0f); };
            S.push_back (s);
        }
        { Section s; s.kind = 2; s.dur = 6.0; s.abSplit = false; s.preset = 0; s.title = "T2F MASTER MIX";
          s.automate = [] (T2FMasterMixProcessor&, double, double) {}; S.push_back (s); }
    }

    // ---- extraits de la voix (on avance dans la chanson, en évitant les silences)
    auto loudAt = [&] (double t) {
        const int a = (int) (t * SR); float m = 0;
        for (int i = a; i < std::min (vlen, a + (int) SR / 2); ++i) m = std::max (m, std::abs (voice.getSample (0, i)));
        return m; };
    double cursor = 0.9;
    double total = 0; for (auto& s : S) total += s.dur;
    std::printf ("%d scènes, %.1f s\n", (int) S.size(), total);

    double videoT = 0;
    for (size_t si = 0; si < S.size(); ++si)
    {
        auto& sec = S[si];
        if (cursor + sec.dur + 0.5 > vlen / SR) cursor = 15.6;
        static juce::StringArray fixedStarts = juce::StringArray::fromTokens (std::getenv ("T2F_STARTS") ? std::getenv ("T2F_STARTS") : "", ",", "");
        static int fixedIdx = 0;
        if ((sec.triple || sec.showAi || sec.useStart) && fixedIdx < fixedStarts.size()) cursor = fixedStarts[fixedIdx++].getDoubleValue();
        else if (sec.showAi && fixedStarts.size() > 0) cursor = fixedStarts[fixedStarts.size() - 1].getDoubleValue();
        else
        while (loudAt (cursor) < 0.02f && cursor < vlen / SR - sec.dur - 1) cursor += 0.25;
        const double start = cursor; cursor += sec.triple ? sec.dur / 3.0 : sec.repeat ? sec.dur * 0.5 : sec.dur;

        auto proc = std::make_unique<T2FMasterMixProcessor>();
        proc->setPlayConfigDetails (2, 2, SR, SPF);
        struct Tempo : juce::AudioPlayHead
        {
            double bpm = 120, ppq = 0; bool play = false;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo i; i.setBpm (bpm);
                if (play) { i.setIsPlaying (true); i.setPpqPosition (ppq); i.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 }); }
                return i;
            }
        };
        static Tempo tempoHead;
        if (auto* b = std::getenv ("T2F_BPM")) tempoHead.bpm = std::atof (b);
        proc->setPlayHead (&tempoHead);
        tempoHead.play = sec.kind == 7;
        if (sec.kind == 7)
        {
            proc->fxTrack.setBlocks (sec.blocks);
            // forme d'onde de toute la voix, comme après une lecture complète
            const double qps = bpmV2() / 60.0 / SR;
            for (int a = 0; a < vlen; a += 4096)
                proc->fxTrack.recordBlock (qOf (a / SR), qps, voice.getReadPointer (0) + a, voice.getReadPointer (1) + a, std::min (4096, vlen - a));
        }
        proc->prepareToPlay (SR, SPF);
        double fakeNow = 0;
        proc->clock = [&fakeNow] { return (juce::int64) (fakeNow * 1000.0); };
        if (sec.kind == 0 || sec.kind == 5) baseState (*proc); else proc->loadPreset (sec.preset);
        if (auto* bs = std::getenv ("T2F_BASESET"))
            for (auto& kv : juce::StringArray::fromTokens (bs, ",", ""))
                if (kv.contains ("=")) setP (*proc, kv.upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        if (sec.kind == 5) for (auto id : { pid::dnAmount, pid::clarity, pid::deessAmount, pid::air, pid::compAmount }) setP (*proc, id, 5.0f);
        sec.automate (*proc, 0.0, sec.dur);
        if (sec.kind == 4) setP (*proc, pid::bypass, 1.0f);
        if (sec.showAi) { sec.automate (*proc, 0.0, sec.dur); proc->prepareToPlay (SR, SPF); }
        if (auto* key = std::getenv ("T2F_KEY"))
            if (auto* sp = proc->apvts.getRawParameterValue (pid::tuneScale); sp != nullptr && sp->load() > 0.5f) setP (*proc, pid::tuneScale, (float) std::atoi (key));
        std::unique_ptr<T2FMasterMixEditor> ed (dynamic_cast<T2FMasterMixEditor*> (proc->createEditor()));
        ed->setSize (T2FMasterMixEditor::baseW, T2FMasterMixEditor::baseH);
        if (sec.showAi) ed->openAiPanel();
        int curCard = -1;
        if (sec.kind == 7)
        {
            const double span = sec.dur * bpmV2() / 60.0;
            ed->setAiViewForTest (qOf (start) - span * 0.12, span * 1.25);
            if (! sec.blocks.empty()) { curCard = cardOf (sec.blocks[0].type); ed->setAiPage (curCard); }
        }

        const juce::AudioBuffer<float>& src = sec.prep == 1 ? voice : sec.prep == 2 ? roomy : voice;
        const int L = proc->getLatencySamples();
        const double warm = 3.0;
        const int s0 = std::max (0, (int) ((start - warm) * SR));
        const int sStart = (int) (start * SR);
        const int nOut = (int) (sec.dur * SR);
        juce::AudioBuffer<float> out (2, nOut); out.clear();
        juce::AudioBuffer<float> blk (2, SPF);
        juce::MidiBuffer midi;

        auto feed = [&] (int pos)   // traite SPF échantillons à partir de pos (indice d'entrée)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < SPF; ++i)
                {
                    int k = pos + i;
                    if (sec.repeat && k >= sStart + nOut / 2) k -= nOut / 2;
                    if (sec.triple && k >= sStart) k = sStart + (k - sStart) % (nOut / 3);   // l'APRÈS rejoue la même phrase
                    float v = k < vlen ? src.getSample (c, k) : 0.0f;
                    if (sec.prep == 1 && k < vlen) v += noise.getSample (c, k);
                    blk.setSample (c, i, v);
                }
            tempoHead.ppq = qOf (pos / SR);
            proc->processBlock (blk, midi);
            if (sec.kind == 7) proc->fxTrack.playPpq = qOf ((pos - L) / SR);   // tête de lecture = ce qu'on entend
            // la sortie correspond à l'entrée retardée de L
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < SPF; ++i)
                {
                    const int o = pos + i - L - sStart;
                    if (o >= 0 && o < nOut) out.setSample (c, o, blk.getSample (c, i));
                }
        };

        // préchauffage jusqu'au début de la scène (+ latence)
        int pos = s0;
        while (pos + SPF <= sStart + L) { feed (pos); pos += SPF; }

        const juce::String tmp = juce::String (outDir) + "/scene_" + juce::String ((int) si).paddedLeft ('0', 2) + "_tmp.mp4";
        const juce::String fin = tmp.replace ("_tmp.mp4", ".mp4");
        const juce::String cmd = "ffmpeg -v error -y -f rawvideo -pix_fmt bgra -s 1080x1920 -r 30 -i - -c:v libx264 -crf 18 -preset veryfast -pix_fmt yuv420p \"" + tmp + "\"";
        FILE* ff = popen (cmd.toRawUTF8(), "w");
        juce::Image frame (juce::Image::ARGB, VW, VH, true);
        const int nFrames = (int) std::round (sec.dur * FPS);
        bool assistStarted = false;

        for (int f = 0; f < nFrames; ++f)
        {
            const double t = (double) f / FPS;
            fakeNow = t;
            sec.automate (*proc, t, sec.dur);
            if (sec.kind == 5 && ! assistStarted && t > 0.8) { proc->startAssist(); assistStarted = true; }
            feed (pos); pos += SPF;
            int activeType = -1;
            if (sec.kind == 7)
            {
                const double qNow = qOf (start + t);
                for (auto& b : sec.blocks) if (qNow >= b.a && qNow < b.b) activeType = b.type;
                if (activeType >= 0 && cardOf (activeType) != curCard) { curCard = cardOf (activeType); ed->setAiPage (curCard); }
            }
            ed->refreshDisplays();

            juce::Graphics g (frame);
            drawBackground (g);

            // ---- en-tête
            {
                auto logo = image (BinaryData::logo_png, BinaryData::logo_pngSize);
                const juce::Rectangle<float> lr (60, 66, 110, 110.0f * logo.getHeight() / logo.getWidth());
                g.setGradientFill (juce::ColourGradient (col::purple.withAlpha (0.35f), lr.getCentreX(), lr.getCentreY(), col::purple.withAlpha (0.0f), lr.getRight() + 24, lr.getCentreY(), true));
                g.fillEllipse (lr.expanded (24, 30));
                g.setOpacity (1.0f);
                g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                g.drawImage (logo, lr);
                g.setFont (font (44, W::bold)); g.setColour (col::text);
                g.drawText ("T2F MASTER", juce::Rectangle<float> (190, 70, 330, 60), juce::Justification::centredLeft);
                g.setFont (font (44, W::bold));
                neonText (g, "MIX", { 455, 70, 120, 60 }, juce::Justification::centredLeft, col::cyan);
                g.setFont (font (22, W::medium)); g.setColour (col::label);
                g.drawText ("VOCAL RESTORATION & CREATIVE FX ENGINE", juce::Rectangle<float> (192, 126, 700, 30), juce::Justification::centredLeft);
            }

            const float appear = ease (ramp (t, 0.0, 0.5));
            // ---- titre de la scène
            if (sec.kind != 2)
            {
                if (sec.tag.isNotEmpty())
                {
                    g.setFont (font (28, W::semibold));
                    neonText (g, sec.tag, { 0, 238, (float) VW, 40 }, juce::Justification::centred, col::orange, appear);
                }
                const float ts = sec.kind == 3 ? (sec.title.length() > 26 ? 50.0f : 60.0f) : 76.0f;
                neonTitle (g, sec.title, { 30, 280, (float) VW - 60, 110 }, ts * (0.9f + 0.1f * appear), sec.kind == 3 ? col::pink : (sec.kind == 7 && ! sec.blocks.empty() && sec.tag.isNotEmpty()) ? fxCol (sec.blocks[0].type) : col::cyan);
                g.setFont (font (34, W::medium)); g.setColour (col::text.withAlpha (appear));
                g.drawFittedText (sec.subtitle, juce::Rectangle<int> (70, 398, VW - 140, 96), juce::Justification::centred, 2);
            }

            // ---- le plugin (entier ou zoom sur le module)
            juce::Rectangle<float> crop = sec.kind == 7 ? juce::Rectangle<float> (10, 160, 1350, 960)
                                       : sec.crop.isEmpty() ? juce::Rectangle<float> (0, 0, 1928, 1172) : sec.crop.expanded (10);
            float zoomIn = 1.0f;
            if (sec.kind == 1) zoomIn = 0.86f + 0.14f * ease (ramp (t, 0.0, 3.0));
            const float maxW = 1000.0f * zoomIn, maxH = sec.kind == 8 ? 400.0f : 780.0f;
            const float sc = std::min (maxW / crop.getWidth(), maxH / crop.getHeight());
            const float vw = crop.getWidth() * sc, vh = crop.getHeight() * sc;
            const float cy = sec.kind == 2 ? 1000.0f : sec.kind == 8 ? 740.0f : 940.0f;
            juce::Rectangle<float> view ((VW - vw) * 0.5f, cy - vh * 0.5f, vw, vh);
            {
                // cadre lumineux
                for (auto e : { 26.0f, 16.0f, 8.0f })
                {
                    g.setColour (col::purple.withAlpha (0.06f));
                    g.fillRoundedRectangle (view.expanded (e), 18 + e);
                }
                juce::Graphics::ScopedSaveState ss (g);
                juce::Path clip; clip.addRoundedRectangle (view, 16.0f);
                g.reduceClipRegion (clip);
                g.addTransform (juce::AffineTransform::translation (-crop.getX(), -crop.getY()).scaled (sc).translated (view.getX(), view.getY()));
                g.reduceClipRegion (crop.toNearestInt());
                ed->paintEntireComponent (g, true);
            }
            neonBox (g, view, 16.0f, sec.kind == 3 ? col::pink : col::cyan, 0.8f);

            // ---- AVANT / APRÈS
            const bool before = (sec.kind == 0 || sec.kind == 4) && t < sec.dur * 0.5;
            if (sec.kind == 0 || sec.kind == 4)
            {
                auto pill = [&] (juce::Rectangle<float> r, const juce::String& s, bool on, juce::Colour c)
                {
                    g.setColour (juce::Colour (0xff12151c)); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
                    if (on) { neonBox (g, r, r.getHeight() * 0.5f, c, 1.0f); g.setFont (font (36, W::bold)); neonText (g, s, r, juce::Justification::centred, c); }
                    else { g.setColour (juce::Colours::white.withAlpha (0.15f)); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.5f);
                           g.setFont (font (36, W::bold)); g.setColour (col::dim); g.drawText (s, r, juce::Justification::centred); }
                };
                if (sec.triple)
                {
                    const int part = juce::jlimit (0, 2, (int) (t / (sec.dur / 3.0)));
                    pill ({ 60, 1380, 300, 80 }, "VOIX BRUTE", part == 0, juce::Colour (0xffb9c0cf));
                    pill ({ 390, 1380, 300, 80 }, "AVEC T2F", part == 1, col::cyan);
                    pill ({ 720, 1380, 300, 80 }, "+ LA PROD", part == 2, col::pink);
                }
                else
                {
                    pill ({ 150, 1380, 360, 80 }, "AVANT", before, juce::Colour (0xffb9c0cf));
                    pill ({ 570, 1380, 360, 80 }, juce::String::fromUTF8 ("APRÈS"), ! before, col::cyan);
                }
                // barre de progression de la scène
                const float pr = (float) (t / sec.dur);
                g.setColour (juce::Colours::white.withAlpha (0.1f)); g.fillRoundedRectangle (150, 1480, 780, 6, 3);
                juce::Path bar; bar.startNewSubPath (150, 1483); bar.lineTo (150 + 780 * pr, 1483);
                neonStroke (g, bar, blueToPink (150, 0, 930, 0), 4.0f, 0.9f);
            }
            else if (sec.kind == 7)
            {
                static const juce::uint32 cols[] = { 0xff2b9bff, 0xff2b9bff, 0xffff6b2b, 0xffffd12b, 0xffff3b8d, 0xffc8d0dc, 0xff5ef2a0, 0xffe8ecf4, 0xff9b51e0 };
                const juce::Rectangle<float> r (240, 1370, 600, 96);
                g.setColour (juce::Colour (0xff12151c)); g.fillRoundedRectangle (r, 48);
                if (activeType >= 0)
                {
                    const auto c = juce::Colour (cols[activeType]);
                    neonBox (g, r, 48, c, 1.0f);
                    g.setFont (font (50, W::bold));
                    neonText (g, juce::String::fromUTF8 (fxName (activeType)), r, juce::Justification::centred, c);
                }
                else
                {
                    g.setColour (juce::Colours::white.withAlpha (0.15f)); g.drawRoundedRectangle (r, 48, 1.5f);
                    g.setFont (font (36, W::bold)); g.setColour (col::dim);
                    g.drawText (juce::String::fromUTF8 ("VOIX + PROD"), r, juce::Justification::centred);
                }
                const float pr = (float) (t / sec.dur);
                g.setColour (juce::Colours::white.withAlpha (0.1f)); g.fillRoundedRectangle (150, 1490, 780, 6, 3);
                juce::Path bar; bar.startNewSubPath (150, 1493); bar.lineTo (150 + 780 * pr, 1493);
                neonStroke (g, bar, blueToPink (150, 0, 930, 0), 4.0f, 0.9f);
            }
            else if (sec.kind == 8)
            {
                static const char* items[] = {
                    "Débruitage neuronal", "De-reverb", "De-esser", "Anti-résonances",
                    "Auto-Pitch Pro", "Formant", "Saturation lampe / bande", "Compresseur + Mix",
                    "EQ dynamique 3 bandes", "Doubleur & chorus", "Réverb & écho", "Limiteur LUFS",
                    "AI FX peints", "Écho • Backverb • Reverse", "Stutter 8 pas", "Tape Stop • Demon • Radio",
                    "Auto-Pan • Couplet / Refrain", "Live Monitor 0 latence", "39 presets • A/B", "AI Assist • FR / EN" };
                const juce::Colour ic[] = { col::cyan, col::cyan, col::cyan, col::cyan, col::purple, col::purple, col::orange, col::orange,
                                            col::orange, col::purple, col::purple, col::orange, col::pink, col::pink, col::pink, col::pink,
                                            col::pink, col::cyan, col::cyan, col::cyan };
                for (int k = 0; k < 20; ++k)
                {
                    const float a = ease (ramp (t, 0.3 + k * 0.17, 0.35));
                    if (a <= 0.0f) continue;
                    const int row = k / 2, colm = k % 2;
                    juce::Rectangle<float> r (60.0f + colm * 490.0f, 975.0f + row * 54.0f + (1.0f - a) * 14.0f, 470.0f, 44.0f);
                    g.setColour (juce::Colour (0xff12151c).withAlpha (0.9f * a)); g.fillRoundedRectangle (r, 22);
                    neonBox (g, r, 22, ic[k], 0.55f * a);
                    g.setFont (font (25, W::semibold)); g.setColour (col::text.withAlpha (a));
                    g.drawFittedText (juce::String::fromUTF8 (items[k]), r.reduced (14, 0).toNearestInt(), juce::Justification::centred, 1);
                }
            }
            else if (sec.kind == 6)
            {
                g.setFont (font (sec.tag.length() > 24 ? 46.0f : 54.0f, W::bold));
                neonText (g, sec.tag, { 0, 1380, (float) VW, 76 }, juce::Justification::centred, col::orange);
                const float pr = (float) (t / sec.dur);
                g.setColour (juce::Colours::white.withAlpha (0.1f)); g.fillRoundedRectangle (150, 1480, 780, 6, 3);
                juce::Path bar; bar.startNewSubPath (150, 1483); bar.lineTo (150 + 780 * pr, 1483);
                neonStroke (g, bar, blueToPink (150, 0, 930, 0), 4.0f, 0.9f);
            }
            else if (sec.kind == 3 || sec.kind == 5)
            {
                g.setFont (font (30, W::medium)); g.setColour (col::label);
                const juce::String info = sec.kind == 3 ? juce::String::fromUTF8 ("Un clic, et toute la chaîne se règle")
                                                        : (proc->isAssistRunning() ? juce::String::fromUTF8 ("AI Assist écoute…  ") + juce::String (juce::roundToInt (proc->assistProgress() * 100)) + " %"
                                                                                   : (assistStarted ? juce::String::fromUTF8 ("Réglages appliqués automatiquement ✓") : juce::String::fromUTF8 ("Appuie sur AI ASSIST…")));
                if (sec.kind == 5) { g.setFont (font (38, W::bold)); neonText (g, info, { 0, 1385, (float) VW, 70 }, juce::Justification::centred, col::orange); }
                else g.drawText (info, juce::Rectangle<float> (0, 1395, (float) VW, 50), juce::Justification::centred);
            }
            else if (sec.kind == 1)
            {
                g.setFont (font (40, W::semibold));
                neonText (g, sec.tag.isNotEmpty() ? juce::String::fromUTF8 ("100 % GRATUIT  •  Windows & Mac") : juce::String::fromUTF8 ("20 modules  •  39 presets  •  AI Assist"), { 0, 1390, (float) VW, 60 }, juce::Justification::centred, col::cyan, appear);
            }
            else if (sec.kind == 2)
            {
                neonTitle (g, "T2F MASTER MIX", { 30, 260, (float) VW - 60, 130 }, 92.0f, col::cyan);
                g.setFont (font (36, W::medium)); g.setColour (col::text);
                g.drawFittedText (juce::String::fromUTF8 ("Nettoyage • Auto-tune • Effets • Mastering\nTout dans un seul plugin"), juce::Rectangle<int> (60, 400, VW - 120, 110), juce::Justification::centred, 2);
                if (sec.tag.isNotEmpty())
                {
                    g.setFont (font (84, W::bold));
                    neonText (g, sec.tag, { 0, 1330, (float) VW, 100 }, juce::Justification::centred, col::pink, 0.6f + 0.4f * (float) std::abs (std::sin (t * 4.0)));
                    g.setFont (font (34, W::semibold)); g.setColour (col::text);
                    g.drawText (juce::String::fromUTF8 ("VST3 • AU • Standalone • Windows • Mac  —  lien en bio"), juce::Rectangle<float> (0, 1440, (float) VW, 50), juce::Justification::centred);
                }
                else
                {
                g.setFont (font (40, W::bold));
                neonText (g, juce::String::fromUTF8 ("VST3  •  AU  •  WINDOWS  •  MAC"), { 0, 1380, (float) VW, 60 }, juce::Justification::centred, col::pink);
                g.setFont (font (30, W::medium)); g.setColour (col::label);
                g.drawText (juce::String::fromUTF8 ("FL Studio • Ableton • Logic • Cubase • Reaper"), juce::Rectangle<float> (0, 1450, (float) VW, 50), juce::Justification::centred);
                }
            }

            // ---- onde sonore néon (ce que l'on entend)
            {
                const juce::Rectangle<float> wr (60, 1560, (float) VW - 120, 190);
                const int centre = (int) (t * SR);
                const int span = (int) (SR * 1.6);
                juce::Path top, bot;
                const int pts = 220;
                for (int k = 0; k <= pts; ++k)
                {
                    const int a = centre - span + span * k / pts, b = a + span / pts;
                    float m = 0;
                    for (int i = std::max (0, a); i < std::min (nOut, std::min (b, centre)); ++i) m = std::max (m, std::abs (out.getSample (0, i)));
                    const float x = wr.getX() + wr.getWidth() * (float) k / pts;
                    const float h = juce::jlimit (0.02f, 1.0f, (t2f::dsp::gainToDb (m, -100.0f) + 42.0f) / 42.0f) * wr.getHeight() * 0.5f;
                    if (k == 0) { top.startNewSubPath (x, wr.getCentreY() - h); bot.startNewSubPath (x, wr.getCentreY() + h); }
                    else { top.lineTo (x, wr.getCentreY() - h); bot.lineTo (x, wr.getCentreY() + h); }
                }
                const auto wc = before ? juce::ColourGradient (juce::Colour (0xff8a93a5), wr.getX(), 0, juce::Colour (0xffb9c0cf), wr.getRight(), 0, false)
                                       : blueToPink (wr.getX(), 0, wr.getRight(), 0);
                neonStroke (g, top, wc, 2.0f, 0.9f);
                neonStroke (g, bot, wc, 2.0f, 0.9f);
                g.setFont (font (24, W::medium)); g.setColour (col::dim);
                g.drawText ((std::getenv ("T2F_CAPTION") ? juce::String::fromUTF8 (std::getenv ("T2F_CAPTION")) : juce::String::fromUTF8 ("SON RÉEL : la voix de T2F passée dans le plugin")), juce::Rectangle<float> (0, 1770, (float) VW, 34), juce::Justification::centred);
            }

            // ---- progression de toute la vidéo
            {
                const float gp = (float) ((videoT + t) / total);
                g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (0.0f, (float) VH - 10, (float) VW, 10.0f);
                g.setGradientFill (blueToPink (0, 0, (float) VW, 0)); g.fillRect (0.0f, (float) VH - 10, VW * gp, 10.0f);
            }

            // fondu d'entrée / sortie de scène
            const float fin_ = ease (ramp (t, 0.0, 0.25)) * ease (ramp (sec.dur - t, 0.0, 0.2));
            if (fin_ < 1.0f) { g.setColour (juce::Colours::black.withAlpha (1.0f - fin_)); g.fillAll(); }

            const juce::Image::BitmapData bd (frame, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < VH; ++y) fwrite (bd.getLinePointer (y), 4, (size_t) VW, ff);
        }
        const int rc = pclose (ff);
        if (rc == 0) juce::File (tmp).moveFileTo (juce::File (fin));

        // son de la scène (fondus très courts pour enchaîner sans clic)
        for (int c = 0; c < 2; ++c) { out.applyGainRamp (c, 0, 480, 0.0f, 1.0f); out.applyGainRamp (c, nOut - 480, 480, 1.0f, 0.0f); }
        juce::File wf (juce::String (outDir) + "/scene_" + juce::String ((int) si).paddedLeft ('0', 2) + ".wav");
        wf.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (wf), SR, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (out, 0, nOut);
        if (sec.showAi)
        {
            // effets placés par l'IA, en temps de la scène (pour les surimpressions de la vidéo)
            t2f::dsp::AiFx::Display d;
            proc->getAiDisplay (d);
            const int Lpre = L - (int) std::round (t2f::dsp::AiFx::lookSec * SR);
            juce::String txt;
            for (auto& m : d.marks)
                if (m.type >= 0)
                    txt << m.type << " " << (int) (s0 + m.a - Lpre - sStart) << " " << (int) (s0 + m.b - Lpre - sStart) << "\n";
            juce::File (juce::String (outDir) + "/scene_" + juce::String ((int) si).paddedLeft ('0', 2) + "_marks.txt").replaceWithText (txt);
        }
        std::printf ("scène %2d  %-34s %.1f s  (voix %.3f s)\n", (int) si, sec.title.toRawUTF8(), sec.dur, start);
        std::fflush (stdout);
        videoT += sec.dur;
        ed.reset();
    }
    return 0;
}
