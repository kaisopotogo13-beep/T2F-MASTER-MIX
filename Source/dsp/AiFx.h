#pragma once
#include "Common.h"
#include "../Params.h"
#include <cstdio>
#include <cstdlib>

namespace t2f::dsp
{
    //==========================================================================
    // AI FX : backverb, reverse, échos et stutter placés automatiquement.
    //
    // Le module regarde la voix 2 s « en avance » (latence compensée par le
    // logiciel de musique). Il repère les débuts et fins de phrases, le
    // premier et le dernier mot, les silences, puis programme chaque effet
    // exactement au bon endroit : la réverb inversée qui monte JUSTE AVANT
    // la phrase, le stutter « c-c-c-c'est » avant le premier mot, le dernier
    // mot rejoué à l'envers, l'écho au tempo sur la fin de phrase…
    //==========================================================================
    class AiFx
    {
    public:
        struct Settings
        {
            bool on = false;
            float amount = 0.5f;                   // intensité générale 0..1
            int rate = 0;                          // 0 auto, 1 toutes, 2 une sur 2, 3 une sur 4
            bool bvOn = true; int bvMode = 0, bvLen = 5; float bvDecay = 0.55f, bvTone = 0.5f, bvLevel = 0.6f;
            bool rvOn = false; int rvMode = 0, rvLen = 0, rvPos = 0; float rvVerb = 0.35f, rvLevel = 0.55f;
            bool ecOn = true; int ecMode = 0, ecStyle = 0; bool ecSync = true; int ecDiv = 7;
            float ecMs = 375.0f, ecFb = 0.4f, ecLevel = 0.5f; bool ecPing = true; float ecLow = 300.0f, ecHigh = 6500.0f; bool ecDuck = true;
            bool stOn = false; int stTarget = 0, stDiv = 4, stRepeats = 4, stFx = 0; float stFb = 0.75f, stLevel = 0.7f;
            // v2.0 : tape stop (zones posées à la main) et auto-pan rythmique (fins de phrases + zones)
            int tsLen = 1; float tsCurve = 0.5f;
            bool panOn = false; int panDiv = 1; float panDepth = 0.7f;
            int stGrid = 2, stPattern = 255;   // grille du stutter peint
            float tsMix = 1.0f, tsDepth = 1.0f;   // profondeur : 100 % = arrêt complet, 30 % = léger ralenti
            // v2.0c : AD-LIB (copie retardée au tempo, filtre téléphone, réverb courte, gauche / droite alterné)
            bool adOn = false; int adDiv = 0; float adLevel = 0.7f, adVerb = 0.35f, adWidth = 0.65f;
        };

        static constexpr double lookSec = 2.0;     // regard en avance
        static constexpr double preMax = 1.5;      // effet le plus long posé AVANT une phrase

        void prepare (double sampleRate, int maxBlock)
        {
            sr = sampleRate;
            L = (int) std::round (lookSec * sr);
            int size = 1; while (size < (int) (sr * 6.0)) size <<= 1;
            mask = size - 1;
            for (auto& r : inR) r.assign ((size_t) size, 0.0f);
            for (auto& r : wet) r.assign ((size_t) size, 0.0f);
            dryG.assign ((size_t) size, 1.0f);
            panG.assign ((size_t) size, 0.0f);
            for (auto& r : outR) r.assign ((size_t) std::max (1024, (int) (sr * 4.5)), 0.0f);
            sendG.assign ((size_t) size, 0.0f);
            for (auto& d : ec) d.prepare ((int) (sr * 4.2));
            tmpL.assign ((size_t) (sr * 3.0), 0.0f); tmpR = tmpL;
            verb.prepare (sr);
            adVerbFx.prepare (sr);
            adTmpL.assign ((size_t) (sr * 3.0), 0.0f); adTmpR = adTmpL;
            hop = std::max (16, (int) std::round (sr * 0.005));
            ms2.set (sr, 2.0f, 2.0f);
            duck.set (sr, 5.0f, 250.0f);
            ecTime = (float) (sr * 0.375);
            juce::ignoreUnused (maxBlock);
            reset();
        }

        void reset()
        {
            for (auto& r : inR) std::fill (r.begin(), r.end(), 0.0f);
            for (auto& r : wet) std::fill (r.begin(), r.end(), 0.0f);
            std::fill (dryG.begin(), dryG.end(), 1.0f);
            std::fill (sendG.begin(), sendG.end(), 0.0f);
            for (auto& d : ec) d.reset();
            for (auto& f : ecLp) f.reset();
            for (auto& f : ecHp) f.reset();
            for (auto& f : ecBp) f.reset();
            t = 0; hopCount = 0; e2 = 0;
            inPhrase = false; silence = 1000000; activeHops = 0;
            speechRef = -50.0f; floorDb = -80.0f; prevDb.fill (-100.0f);
            armHist.fill (0); ecGate = 0.0f; armPrev = armDone = 0; armStart.fill (0); manualBv = -1;
            std::fill (panG.begin(), panG.end(), 0.0f); for (auto& r : outR) std::fill (r.begin(), r.end(), 0.0f);
            tsActive = false; tsRead = 0.0; tsFadeIn = 0; panAmt = 0.0f;
            phraseIdx = 0; lastFx = -(1LL << 40); stCount = 0; bvJob.active = false; endJob.active = false; startJob.active = false; adJob.active = false;
            { const juce::SpinLock::ScopedLockType sl (logLock); marks.fill ({}); envHist.fill (0.0f); markW = 0; outNow = 0; inNow = 0; }
            duck.env = 0; wow = 0; crushHold[0] = crushHold[1] = 0; crushCount = 0;
        }

        int getLatency() const noexcept { return L; }

        // ---- affichage « détection de phrases » (lu par l'interface)
        struct Marker { long long a = 0, b = 0; int type = -1; };   // 0 backverb, 1 reverse, 2 écho, 3 stutter
        static constexpr int envBins = 2048, envStep = 512;
        struct Display { long long now = 0, ahead = 0; double sr = 48000.0; std::array<float, envBins> env {}; std::array<Marker, 24> marks {}; };
        void getDisplay (Display& d) const
        {
            const juce::SpinLock::ScopedLockType sl (logLock);
            d.now = outNow; d.ahead = inNow; d.sr = sr; d.env = envHist; d.marks = marks;
        }
        void setTempo (double bpm) { if (bpm > 30.0 && bpm < 300.0) tempo = bpm; }
        // déclencheurs manuels (automation) : bit 0 backverb, 1 reverse, 2 écho, 3 stutter — à l'heure de l'ENTRÉE
        void setTriggers (int bits) noexcept { armNow = bits & (15 | 32 | 64 | 512); }   // 512 : AD-LIB
        void setSettings (const Settings& s)
        {
            st = s;
            float lo = juce::jlimit (20.0f, 2000.0f, s.ecLow), hi = juce::jlimit (1000.0f, (float) (sr * 0.45), s.ecHigh);
            if (s.ecStyle == 1) hi = std::min (hi, 5000.0f);
            if (s.ecStyle == 3) hi = std::min (hi, 3800.0f);
            for (auto& f : ecHp) f.highpass (sr, lo, 0.7071);
            for (auto& f : ecLp) f.lowpass (sr, hi, 0.7071);
            for (auto& f : ecBp) f.bandpass (sr, 1400.0, 0.9);
        }

        void process (float* const* data, const float* side, int numCh, int n) noexcept
        {
            numCh = std::min (numCh, 2);
            const double beat = sr * 60.0 / tempo;
            const float targetEc = st.ecSync ? (float) (beat * ecDivBeats[juce::jlimit (0, 13, st.ecDiv)])
                                             : (float) (sr * st.ecMs * 0.001);
            const float ecTarget = juce::jlimit (8.0f, (float) (sr * 4.0), targetEc);
            const float ecGain = std::min (fxCeil, fxCeil * st.ecLevel * st.amount * 2.0f);   // (sans écho, rien n'est envoyé)
            const float fb = juce::jlimit (0.0f, 0.95f, st.ecFb);
            const float tc = timeCoef (sr, 60.0f);
            gateA = timeCoef (sr, 6.0f);
            lvlA = timeCoef (sr, 20.0f);
            lvlTarget = { fxGain (st.bvLevel), fxGain (st.rvLevel), 0.0f, fxGain (st.stLevel), fxGain (st.adLevel) };
            const int crushN = std::max (1, (int) (sr / 11025.0));

            for (int i = 0; i < n; ++i)
            {
                const float xl = data[0][i], xr = numCh > 1 ? data[1][i] : xl;
                const size_t w = (size_t) (t & mask);
                inR[0][w] = xl; inR[1][w] = xr;

                // ---- analyse de la voix « en avance »
                const float m = side != nullptr ? side[i] : 0.5f * (xl + xr);
                e2 = m * m + ms2.aR * (e2 - m * m);
                if (++hopCount >= hop) { hopCount = 0; analyse(); }

                // ---- sortie retardée de L
                const long long o = t - L;
                const size_t r = (size_t) (o & mask);
                float dl = 0, dr = 0, sl = 0, sR = 0;
                if (o >= 0)
                {
                    const float g = dryG[r];
                    dl = inR[0][r] * g; dr = inR[1][r] * g;
                    // écho : zones posées à la main (tout ce qui est chanté dedans part dans l'écho), + l'IA
                    const float want = (armAt (o) & 4) != 0 || (st.ecMode == 2 && ! manual()) ? 1.0f : 0.0f;
                    ecGate = want + gateA * (ecGate - want);
                    const float sg = std::max (sendG[r], ecGate);
                    sl = inR[0][r] * sg; sR = inR[1][r] * sg;
                    for (int k = 0; k < 5; ++k)
                    {
                        lvlSm[(size_t) k] = lvlTarget[(size_t) k] + lvlA * (lvlSm[(size_t) k] - lvlTarget[(size_t) k]);
                        dl += wet[(size_t) (2 * k)][r] * lvlSm[(size_t) k]; dr += wet[(size_t) (2 * k + 1)][r] * lvlSm[(size_t) k];
                    }
                }
                const float panAuto = panG[r];
                for (auto& w8 : wet) w8[r] = 0.0f; dryG[r] = 1.0f; sendG[r] = 0.0f; panG[r] = 0.0f;
                // historique de niveau, à l'heure de l'ENTRÉE : on voit aussi la voix qui arrive
                envPk = std::max (envPk, std::abs (0.5f * (xl + xr)));
                if (++envCnt >= envStep)
                {
                    const juce::SpinLock::ScopedTryLockType tl (logLock);
                    if (tl.isLocked()) { envHist[(size_t) ((t / envStep) % envBins)] = envPk; outNow = o; inNow = t; }
                    envCnt = 0; envPk = 0.0f;
                }

                // ---- écho : ping-pong, filtres et couleur dans la boucle
                float mod = 0.0f;
                if (st.ecStyle == 1) { wow += (float) (0.7 / sr); if (wow > 1.0f) wow -= 1.0f; mod = (float) (sr * 0.0018) * std::sin (2.0f * (float) pi * wow); }
                ecTime = ecTarget + tc * (ecTime - ecTarget);
                const float tlv = ec[0].tapCubic (std::max (4.0f, ecTime + mod));
                const float trv = ec[1].tapCubic (std::max (4.0f, ecTime + mod));
                float fl, fr;
                if (st.ecPing) { fl = 0.5f * (sl + sR) + trv * fb; fr = tlv * fb; }
                else { fl = sl + tlv * fb; fr = sR + trv * fb; }
                fl = ecLp[0].process (ecHp[0].process (fl));
                fr = ecLp[1].process (ecHp[1].process (fr));
                switch (st.ecStyle)
                {
                    case 1: fl = std::tanh (fl * 1.4f) / 1.4f; fr = std::tanh (fr * 1.4f) / 1.4f; break;
                    case 2: fl = ecBp[0].process (fl) * 1.6f; fr = ecBp[1].process (fr) * 1.6f; break;
                    case 3:
                        if (++crushCount >= crushN) { crushCount = 0; crushHold[0] = std::round (fl * 48.0f) / 48.0f; crushHold[1] = std::round (fr * 48.0f) / 48.0f; }
                        fl = crushHold[0]; fr = crushHold[1]; break;
                    default: break;
                }
                ec[0].push (std::isfinite (fl) ? fl : 0.0f);
                ec[1].push (std::isfinite (fr) ? fr : 0.0f);
                float eg = ecGain;
                if (st.ecDuck)
                {
                    const float lv = std::abs (0.5f * (dl + dr));
                    duck.env = lv > duck.env ? lv + duck.aA * (duck.env - lv) : lv + duck.aR * (duck.env - lv);
                    eg *= 1.0f / (1.0f + 4.0f * duck.env);
                }
                float yl = dl + tlv * eg, yr = dr + trv * eg;
                if (o >= 0) finalFx (o, yl, yr, panAuto, numCh);
                data[0][i] = yl;
                if (numCh > 1) data[1][i] = yr;
                ++t;
            }
            runStartJob();
            runBackverb();
            runAdlib (4096);
        }

    private:
        //------------------------------------------------------------------
        double beatSec() const noexcept { return 60.0 / tempo; }

        // niveau d'un effet par rapport à la voix : au maximum le niveau de la voix
        // (volume 100 % + intensité 50 %), jamais au-dessus ; réglages d'usine ≈ -4 dB sous la voix
        static constexpr float fxCeil = 1.0f;
        float fxGain (float level) const noexcept { return std::min (fxCeil, fxCeil * level * st.amount * 2.0f); }

        bool rateAllows (int idx) const noexcept
        {
            switch (st.rate) { case 2: return idx % 2 == 0; case 3: return idx % 4 == 0; case 4: return false; default: return true; }
        }
        bool manual() const noexcept { return st.rate == 4; }

        //------------------------------------------------------------------
        // Effets posés à la main (DÉCLENCHER ou blocs de la PISTE FX) : l'effet tombe exactement sur la zone
        //   backverb : monte jusqu'au mot qui démarre la zone
        //   reverse  : la zone rejouée à l'envers (après / à la place / avant, selon MODE)
        //   écho     : tout ce qui est chanté dans la zone part dans l'écho
        //   stutter  : la zone est hachée (le début de la zone répété jusqu'à la fin)
        static constexpr double zoneMax = 1.6;

        //------------------------------------------------------------------
        // Sortie finale : TAPE STOP (bit 5) et AUTO-PAN rythmique (bit 6), en temps réel sur la sortie
        static constexpr float tsBeats[5] { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };   // 1/4 temps, 1/2 temps, 1 temps, 2 temps, 1 mesure
        void finalFx (long long o, float& yl, float& yr, float panAuto, int numCh) noexcept
        {
            const auto osz = (long long) outR[0].size();
            const size_t w = (size_t) (o % osz);
            outR[0][w] = yl; outR[1][w] = yr;
            const int a = armAt (o);

            // ---- TAPE STOP : la lecture ralentit jusqu'à l'arrêt, puis silence jusqu'à la fin de la zone
            if ((a & 32) && ! tsActive)
            {
                tsActive = true; tsStart = o; tsRead = 0.0; tsFadeIn = 0;
                // « tout le bloc » : la fin du bloc est déjà connue (l'IA lit 2 s à l'avance)
                long long k = 0;
                while (o + k < t && (armAt (o + k) & 32)) k += hop;
                tsZone = (double) std::max<long long> (hop, k);
            }
            if (! (a & 32) && tsActive) { tsActive = false; tsFadeIn = std::max (16, (int) (sr * 0.008)); }
            if (tsActive)
            {
                const double len = st.tsLen >= 5 ? std::max (64.0, tsZone) : std::max (64.0, beatSec() * tsBeats[juce::jlimit (0, 4, st.tsLen)] * sr);
                const double prog = std::min (1.0, (double) (o - tsStart) / len);
                // courbe : 0 = linéaire, 1 = freine d'un coup à la fin
                const double speed = 1.0 - (double) juce::jlimit (0.0f, 1.0f, st.tsDepth) * (1.0 - std::pow (1.0 - prog, 0.6 + 1.6 * st.tsCurve));
                tsRead += speed;
                const double pos = (double) tsStart + tsRead;
                const long long ip = (long long) std::floor (pos);
                const float fr = (float) (pos - (double) ip);
                auto rd = [&] (int c, long long k) { return outR[(size_t) c][(size_t) (((k % osz) + osz) % osz)]; };
                const float amp = speed > 0.04 ? 1.0f : (float) (speed / 0.04);
                // cubique (Catmull-Rom) : aigus propres pendant le ralenti ; linéaire tout près de l'écriture
                float sl, sr2;
                if (ip + 2 <= o)
                {
                    sl  = catmullRom (rd (0, ip - 1), rd (0, ip), rd (0, ip + 1), rd (0, ip + 2), fr) * amp;
                    sr2 = catmullRom (rd (1, ip - 1), rd (1, ip), rd (1, ip + 1), rd (1, ip + 2), fr) * amp;
                }
                else
                {
                    sl  = (rd (0, ip) + fr * (rd (0, ip + 1) - rd (0, ip))) * amp;
                    sr2 = (rd (1, ip) + fr * (rd (1, ip + 1) - rd (1, ip))) * amp;
                }
                if (ip >= o) { sl = outR[0][w] * amp; sr2 = outR[1][w] * amp; }
                yl += st.tsMix * (sl - yl); yr += st.tsMix * (sr2 - yr);   // MIX : 100 % = arrêt complet
            }
            else if (tsFadeIn > 0)
            {
                const float g = 1.0f - st.tsMix * (float) tsFadeIn / (float) std::max (16, (int) (sr * 0.008));
                yl *= g; yr *= g; --tsFadeIn;
            }

            // ---- AUTO-PAN : panoramique calé sur le tempo (fins de phrases en auto + zones à la main)
            const float want = std::max ((a & 64) ? 1.0f : 0.0f, panAuto);
            panAmt = want + gateA * (panAmt - want);
            if (numCh > 1 && panAmt > 0.001f)
            {
                static constexpr float pDiv[4] { 2.0f, 1.0f, 0.5f, 0.25f };   // période en temps : 1/2, 1/4, 1/8, 1/16
                const double period = beatSec() * pDiv[juce::jlimit (0, 3, st.panDiv)] * 2.0 * sr;
                const double ph = std::fmod ((double) o / period, 1.0);
                const float p = panAmt * st.panDepth * (float) std::sin (2.0 * pi * ph);   // -1 gauche … +1 droite
                const float th = (p + 1.0f) * 0.25f * (float) pi;
                const float m = 0.5f * (yl + yr), s = 0.5f * (yl - yr);
                const float gl = std::cos (th) * 1.41421356f, gr = std::sin (th) * 1.41421356f;
                const float mixP = panAmt;
                yl = (1.0f - mixP) * yl + mixP * (m * gl + s);
                yr = (1.0f - mixP) * yr + mixP * (m * gr - s);
            }
        }
        void manualEdges() noexcept
        {
            const int cur = st.on ? armNow : 0;
            const int rise = cur & ~armPrev, fall = armPrev & ~cur;
            for (int k = 0; k < 4; ++k) if (rise & (1 << k)) { armStart[(size_t) k] = t; armDone &= ~(1 << k); }
            if (rise & 512) { armStart[9] = t; armDone &= ~512; adSide ^= 1; }   // chaque nouvelle zone AD-LIB change de côté
            {
                // AD-LIB : à la fin de la zone (ou par morceaux si elle est longue), la zone repart en copie retardée
                const bool tooLong = (cur & 512) && ! (armDone & 512) && (double) (t - armStart[9]) >= zoneMax * sr;
                if (((fall & 512) && ! (armDone & 512)) || tooLong)
                {
                    const long long a = armStart[9], b = t;
                    if (b - a > (long long) (0.03 * sr) && a > t - L + 64) renderAdlib (a, b, adSide == 0 ? -1.0f : 1.0f);
                    if (fall & 512) armDone |= 512; else armStart[9] = b;
                }
            }
            if (rise & 8) { stZone0 = t; stStep0 = 0; }
            if ((rise & 1) && ! bvJob.active)
            {
                long long s0 = t;
                if (inPhrase && t - lastOnset < (long long) (0.15 * sr)) s0 = lastOnset;   // calé sur l'attaque du mot
                manualBv = s0; manualBvAt = s0 + (long long) (0.16 * sr) + 64;
            }
            for (int k : { 1, 3 })
            {
                const int bit = 1 << k;
                const bool tooLong = (cur & bit) && ! (armDone & bit) && (double) (t - armStart[(size_t) k]) >= zoneMax * sr;
                if (((fall & bit) && ! (armDone & bit)) || tooLong)
                {
                    const long long a = armStart[(size_t) k];
                    if (k == 3)
                    {
                        // stutter : traité par morceaux calés sur la grille, la zone peut être aussi longue qu'on veut
                        const int len = stGridLen();
                        const long long b = (fall & bit) ? t : a + std::max (1LL, (t - a) / len) * len;
                        if (b - a > (long long) (0.03 * sr) && a > t - L + 64) manualStutter (a, b);
                        if (fall & bit) armDone |= bit;
                        else armStart[(size_t) k] = b;   // la suite de la zone continuera le motif
                    }
                    else
                    {
                        armDone |= bit;
                        const long long b = t;
                        if (b - a > (long long) (0.03 * sr) && a > t - L + 64) manualReverse (a, b);
                    }
                }
            }
            if (manualBv >= 0 && t >= manualBvAt && ! bvJob.active)
            {
                const double bvLen = std::min (preMax, beatSec() * ecDivBeats[juce::jlimit (0, 13, st.bvLen)]);
                bvJob = {};
                bvJob.active = true; bvJob.start = manualBv; bvJob.len = (int) (bvLen * sr);
                bvJob.grab = (int) (0.16 * sr); bvJob.done = 0;
                manualBv = -1;
            }
            armPrev = cur;
        }

        void muteDry (long long a, long long b) noexcept
        {
            const int fade = (int) (sr * 0.006);
            for (long long p = a - fade; p < b + fade; ++p)
            {
                const double d = std::min ({ 1.0, (double) (a - p) / fade, (double) (p - b) / fade });
                auto& g = dryG[(size_t) (p & mask)];
                g = std::min (g, (float) std::max (0.0, d));
            }
        }

        void manualReverse (long long a, long long b) noexcept
        {
            const int len = (int) (b - a);
            const float pk = peakOf (a, len);
            const int total = renderReversed (a, len, st.rvVerb);
            const float gain = pk / tmpPeak (total);  wetType = 1;
            long long dest;
            float comp = 1.0f;
            if (st.rvMode == 1) { dest = a; muteDry (a, b); comp = 1.0f / std::max (0.3f, lvlTarget[1]); }   // à la place de la zone
            else if (st.rvMode == 2) dest = std::max (t - L + 64, a - (long long) total);      // monte avant la zone
            else dest = b + (long long) (rvPosBeats[juce::jlimit (0, 3, st.rvPos)] * beatSec() * sr);   // après la zone
            const int fo = (int) (sr * 0.008);
            for (int i = 0; i < total; ++i)
            {
                float g = gain * comp;
                if (i < fo) g *= (float) i / (float) fo;
                if (i > total - fo) g *= (float) (total - i) / (float) fo;
                addWet (dest + i, tmpL[(size_t) i] * g, tmpR[(size_t) i] * g);
            }
            addMark (1, dest, dest + total);
        }

        int stGridLen() const noexcept
        {
            static constexpr double gridBeats[5] { 1.0, 0.5, 0.25, 0.125, 1.0 / 3.0 };
            return std::max (16, (int) (beatSec() * gridBeats[juce::jlimit (0, 4, st.stGrid)] * sr));
        }
        long long stZone0 = 0; int stStep0 = 0;
        void manualStutter (long long a, long long b) noexcept
        {
            // grille du stutter : division (1/4 … 1/32) et motif de 8 pas (pas éteint = silence)
            // Cible « Premier mot » : la zone peinte se place AVANT le mot ; on y répète le début du mot
            // qui arrive juste après, sur la grille (« tout, tout, tout-niqué ») ; le mot lui-même reste intact
            if (st.stTarget != 0) { muteDry (a, b); preSt = { true, a, b, std::max (16, stGridLen()) }; return; }
            if (st.stFx == 7) { manualRoll (a, b); return; }
            if (st.stFx == 8) { manualGlitch (a, b); return; }
            const int len = std::max (16, std::min ((int) (b - a), stGridLen()));
            const int reps = std::max (1, (int) ((b - a) / len));
            muteDry (a, b);
            // le motif continue d'un morceau à l'autre ; la tranche répétée reste le début de la zone
            const int rot = stStep0 % 8;
            const int pat = st.stPattern & 255;
            const int rotated = ((pat >> rot) | (pat << (8 - rot))) & 255;
            renderStutter (stZone0 > 0 ? stZone0 : a, len, a, false, reps, true, rotated);
            stStep0 += reps;
        }

        // Roll progressif G/D : la tranche se répète à la grille choisie puis 2 fois plus vite (au plus 1/16),
        // en alternant gauche / droite de plus en plus large, le filtre s'ouvre ; calé sur le tempo
        void manualRoll (long long a, long long b) noexcept
        {
            muteDry (a, b);
            const long long src = stZone0 > 0 ? stZone0 : a;
            const long long zone = b - a;
            const int minLen = std::max (16, (int) (beatSec() * 0.25 * sr));   // jamais plus rapide que la double croche
            int len = std::max (minLen, std::min ((int) zone, stGridLen()));
            const float base = 1.0f / std::max (0.3f, lvlTarget[3]);  wetType = 3;
            const int fade = std::max (8, (int) (sr * 0.005));
            long long pos = a; int k = 0;
            float lp[2] { 0, 0 };
            while (pos < b)
            {
                const float prog = (float) (pos - a) / (float) std::max (1LL, zone) + 0.01f;   // (arrondis : une tranche pile à mi-parcours compte comme « après »)
                // la tranche garde la grille choisie, puis passe 2 fois plus vite pour la deuxième moitié
                const int want = prog < 0.5f ? len : len / 2;
                const int l = std::max (minLen, want);
                const int n = (int) std::min ((long long) l, b - pos);
                const float side = (k % 2 == 0 ? -1.0f : 1.0f) * (0.25f + 0.75f * prog);
                const float ang = (side + 1.0f) * 0.25f * (float) pi;
                const float gl = std::cos (ang) * 1.41421356f, gr = std::sin (ang) * 1.41421356f;
                const float cut = 0.35f + 0.65f * prog;
                const float coef = std::exp (-2.0f * (float) pi * (600.0f + 15000.0f * cut * cut) / (float) sr);
                const float g = base * (0.85f + 0.15f * prog);
                for (int i = 0; i < n; ++i)
                {
                    const size_t q = (size_t) ((src + i) & mask);
                    float ml = inR[0][q], mr = inR[1][q];
                    lp[0] = ml + coef * (lp[0] - ml); lp[1] = mr + coef * (lp[1] - mr);
                    const float m = 0.5f * (lp[0] + lp[1]);
                    const float env = std::min (1.0f, std::min ((float) i, (float) (n - 1 - i)) / (float) fade);
                    addWet (pos + i, m * gl * g * env, m * gr * g * env);
                }
                pos += n; ++k;
            }
            addMark (3, a, b);
        }

        // AD-LIB : [a, b) repart 1/8 ou 1/4 plus tard, filtré téléphone (350 Hz – 3,5 kHz), avec une réverb courte,
        // placé à gauche ou à droite (largeur réglable, 65 % par défaut) ; même niveau de crête que la voix x MIX.
        // Le rendu est réparti sur plusieurs blocs audio (pas de pic de calcul) : il a ~0,4 s minimum avant d'être joué.
        struct AdJob { bool active = false; long long a = 0, dest = 0; int len = 0, total = 0, done = 0; float gl = 1, gr = 1, verbAmt = 0.35f; };
        AdJob adJob;
        void renderAdlib (long long a, long long b, float side) noexcept
        {
            while (adJob.active) runAdlib (1 << 30);   // un rendu en cours : on le termine d'abord (rare)
            const int len = (int) (b - a);
            adJob = {};
            adJob.active = true; adJob.a = a; adJob.len = len;
            adJob.verbAmt = st.adVerb;
            adJob.total = std::min ((int) adTmpL.size(), len + (int) ((0.15 + 0.6 * st.adVerb) * sr));
            adJob.dest = a + (long long) ((st.adDiv == 1 ? 1.0 : 0.5) * beatSec() * sr);
            const float p = juce::jlimit (-1.0f, 1.0f, side * st.adWidth);
            const float ang = (p + 1.0f) * 0.25f * (float) pi;
            adJob.gl = std::cos (ang) * 1.41421356f; adJob.gr = std::sin (ang) * 1.41421356f;
            for (auto& f : adHp) { f.highpass (sr, 350.0, 0.7071); f.reset(); }
            for (auto& f : adLp) { f.lowpass (sr, 3500.0, 0.7071); f.reset(); }
            adVerbFx.setup (0.35f + 0.9f * st.adVerb, 0.35f); adVerbFx.clear();
            runAdlib (4096);
        }
        void runAdlib (int maxChunk) noexcept
        {
            if (! adJob.active) return;
            const float fadeN = (float) (sr * 0.006);
            const int end = std::min (adJob.total, adJob.done + maxChunk);
            for (int i = adJob.done; i < end; ++i)
            {
                float x = 0.0f;
                if (i < adJob.len)
                {
                    const size_t q = (size_t) ((adJob.a + i) & mask);
                    const float fi = std::min (1.0f, std::min ((float) i, (float) (adJob.len - i)) / fadeN);
                    x = 0.5f * (inR[0][q] + inR[1][q]) * fi;
                }
                const float y = adLp[1].process (adLp[0].process (adHp[1].process (adHp[0].process (x))));
                float vl, vr; adVerbFx.process (y, vl, vr);
                adTmpL[(size_t) i] = y * adJob.gl + vl * adJob.verbAmt * 1.4f;
                adTmpR[(size_t) i] = y * adJob.gr + vr * adJob.verbAmt * 1.4f;
            }
            adJob.done = end;
            if (adJob.done < adJob.total) return;
            adJob.active = false;
            const int total = adJob.total;
            float pkOut = 1.0e-6f;
            for (int i = 0; i < total; ++i) pkOut = std::max ({ pkOut, std::abs (adTmpL[(size_t) i]), std::abs (adTmpR[(size_t) i]) });
            const float gain = peakOf (adJob.a, adJob.len) / pkOut * 0.9f;
            const int wt = wetType; wetType = 4;
            const int fo = (int) (sr * 0.01);
            for (int i = 0; i < total; ++i)
            {
                float g = gain;
                if (i > total - fo) g *= (float) (total - i) / (float) fo;
                addWet (adJob.dest + i, adTmpL[(size_t) i] * g, adTmpR[(size_t) i] * g);
            }
            wetType = wt;
            addMark (9, adJob.dest, adJob.dest + total);
        }

        struct PreStutter { bool active = false; long long a = 0, b = 0; int len = 0; } preSt;
        void renderPreStutter() noexcept
        {
            const long long a = preSt.a, b = preSt.b; const int len = preSt.len;
            const int reps = std::max (1, (int) ((b - a + len / 4) / len));
            if (b - (long long) reps * len < t - L + 64) return;            // trop tard : déjà joué
            const float base = 1.0f / std::max (0.3f, lvlTarget[3]);  wetType = 3;
            const int fade = std::max (8, (int) (sr * 0.004));
            for (int k = 0; k < reps; ++k)
            {
                const long long dest = b - (long long) (reps - k) * len;
                const float g = base * (0.8f + 0.2f * (float) (k + 1) / (float) reps);   // ça monte jusqu'au mot
                // on ne garde que la première syllabe (« tout ») : la tranche est coupée à ~55 %, en rythme
                const int play = std::max (std::min (len, (int) (0.09 * sr)), (int) (len * 0.55f));
                const int fo = std::max (fade, (int) (sr * 0.015));
                for (int i = 0; i < play; ++i)
                {
                    const size_t q = (size_t) ((b + i) & mask);
                    const float env = std::min (1.0f, std::min ((float) i / (float) fade, (float) (play - 1 - i) / (float) fo));
                    addWet (dest + i, inR[0][q] * g * env, inR[1][q] * g * env);
                }
            }
            addMark (3, b - (long long) reps * len, b);
        }

        // Glitch (CD rayé) : la voix « saute » comme un disque rayé, calée sur la grille :
        // tranche répétée, petit retour en arrière, morceau coupé net, son un peu abîmé (lo-fi)
        void manualGlitch (long long a, long long b) noexcept
        {
            muteDry (a, b);
            const long long zone = b - a;
            const int step = std::max (16, std::min ((int) zone, stGridLen()));
            const float base = 1.0f / std::max (0.3f, lvlTarget[3]);  wetType = 3;
            const int fade = std::max (4, (int) (sr * 0.0012));       // coupures franches (sans clic)
            const int hold = std::max (1, (int) (sr / 12000.0));       // échantillonnage réduit
            juce::uint32 rnd = (juce::uint32) (a * 2654435761u) | 1u;
            auto next = [&rnd] { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return (float) (rnd & 0xffff) / 65535.0f; };
            long long pos = a, srcOff = 0, lastOff = 0; int k = 0;
            float hl = 0, hr = 0;
            while (pos < b)
            {
                int n = step;
                const float r = next();
                if (k == 0) srcOff = 0;                                  // ça démarre sur le mot
                else if (r < 0.45f) srcOff = lastOff;                     // le disque saute : même morceau
                else if (r < 0.70f) srcOff = lastOff + step;              // il avance un peu
                else if (r < 0.85f) srcOff = 0;                           // retour au début du mot
                else { srcOff = lastOff; n = std::max (16, step / 2); }  // micro-saut deux fois plus court
                srcOff = std::min (srcOff, std::max (0LL, zone - n));
                n = (int) std::min ((long long) n, b - pos);
                const float g = base * (0.9f + 0.1f * next());
                for (int i = 0; i < n; ++i)
                {
                    const size_t q = (size_t) ((a + srcOff + i) & mask);
                    if (i % hold == 0) { hl = inR[0][q]; hr = inR[1][q]; }
                    // lo-fi léger : un peu de crénelage et de grain, la voix reste lisible
                    const float l = 0.55f * inR[0][q] + 0.45f * std::round (hl * 40.0f) / 40.0f;
                    const float rr = 0.55f * inR[1][q] + 0.45f * std::round (hr * 40.0f) / 40.0f;
                    const float env = std::min (1.0f, std::min ((float) i, (float) (n - 1 - i)) / (float) fade);
                    addWet (pos + i, l * g * env, rr * g * env);
                }
                lastOff = srcOff; pos += n; ++k;
            }
            addMark (3, a, b);
        }

        // historique des déclencheurs (un pas toutes les 5 ms, ~5 s)
        static constexpr int armSize = 1024;
        int armAt (long long time) const noexcept
        {
            const long long b = time / hop, nowB = t / hop;
            if (b > nowB || nowB - b >= armSize - 1 || b < 0) return 0;
            return armHist[(size_t) (b & (armSize - 1))];
        }
        int armRange (long long a, long long b) const noexcept
        {
            int bits = 0;
            for (long long x = std::max (0LL, a); x <= b; x += hop) bits |= armAt (x);
            return bits | armAt (b);
        }

        // Détection des phrases (toutes les 5 ms)
        void analyse() noexcept
        {
            armHist[(size_t) ((t / hop) & (armSize - 1))] = armNow;
            manualEdges();
            if (preSt.active && t >= preSt.b + preSt.len + 64) { preSt.active = false; renderPreStutter(); }
            const float db = powToDb (e2, -100.0f);
            speechRef = db > speechRef ? db : speechRef - 0.004f;
            speechRef = std::max (speechRef, -60.0f);
            floorDb = db < floorDb ? db : floorDb + 0.002f;
            const float thr = std::max ({ speechRef - 20.0f, floorDb + 10.0f, -62.0f });
            const bool active = inPhrase ? db > thr - 2.0f : db > thr;
            const float past = prevDb[(size_t) histPos];
            prevDb[(size_t) histPos] = db; histPos = (histPos + 1) % (int) prevDb.size();
            const long long now = t, hl = hop;

            if (active)
            {
                if (! inPhrase && activeHops == 0) silenceBefore = silence;
                if (! inPhrase && ++activeHops >= 2)
                {
                    inPhrase = true;
                    const long long start = now - 3 * hl;
                    const double gapBefore = (double) silenceBefore * (double) hl / sr;
                    phraseStart = start; lastOnset = start;
                    onPhraseStart (start, gapBefore);
                }
                if (inPhrase)
                {
                    if (db - past > 9.0f && now - lastOnset > (long long) (sr * 0.09)) lastOnset = now - 6 * hl;
                    lastActive = now;
                }
                silence = 0;
            }
            else
            {
                activeHops = 0;
                ++silence;
                if (inPhrase && (double) (now - lastActive) > sr * 0.11)
                {
                    inPhrase = false;
                    onPhraseEnd (phraseStart, lastOnset, lastActive + (long long) (sr * 0.03));
                }
            }
            if (endJob.active && ! inPhrase && (double) (now - endJob.end) / sr >= 0.5) decideEnd (0.5);
        }

        void onPhraseStart (long long start, double gapBefore) noexcept
        {
            ++phraseIdx;
            if (endJob.active) decideEnd ((double) (start - endJob.end) / sr);
            if (! st.on || ! rateAllows (phraseIdx)) return;
            startJob = {};
            startJob.start = start; startJob.gap = gapBefore;
            const double b = beatSec();
            // backverb
            const double bvLen = std::min (preMax, b * ecDivBeats[juce::jlimit (0, 13, st.bvLen)]);
            startJob.bv = st.bvOn && gapBefore >= 0.12 && ! (st.rate == 0 && gapBefore < std::min (0.45, bvLen * 0.5));
            startJob.bvLen = (int) (bvLen * sr);
            // reverse « montée avant la phrase »
            const double rvLen = std::min (0.6, rvBeats[juce::jlimit (0, 4, st.rvLen)] > 0 ? b * rvBeats[st.rvLen] : 0.35);
            startJob.rv = st.rvOn && st.rvMode == 2 && gapBefore >= 0.15 && ! (st.rate == 0 && gapBefore < rvLen * 0.7);
            startJob.rvLen = (int) (rvLen * sr);
            // stutter du premier mot (posé dans le silence avant la phrase)
            const double sl = std::min (0.3, b * stDivBeats[juce::jlimit (0, 7, st.stDiv)]);
            int reps = st.stRepeats;
            while (reps > 1 && sl * reps > preMax) --reps;
            startJob.stLen = (int) (sl * sr); startJob.stReps = reps;
            startJob.st = st.stOn && st.stTarget != 0 && reps >= 1 && gapBefore >= 0.12
                          && ! (st.rate == 0 && gapBefore < sl * reps * 0.6);
            // pas d'effets collés les uns aux autres : l'IA laisse respirer (2 mesures en Auto)
            if (! spaced (start)) startJob.bv = startJob.rv = startJob.st = false;
            if (st.rate == 0 && startJob.bv && startJob.st) startJob.st = false;
            startJob.active = startJob.bv || startJob.rv || startJob.st;
            if (startJob.active) lastFx = start;
            startJob.readyAt = start + std::max ({ (long long) (0.16 * sr), (long long) startJob.rvLen, (long long) startJob.stLen }) + 64;
        }

        void onPhraseEnd (long long start, long long onset, long long end) noexcept
        {
            if (endJob.active) decideEnd ((double) (start - endJob.end) / sr);
            endJob = {};
            if (! st.on) return;
            const long long minW = (long long) (sr * 0.12), maxW = (long long) (sr * 0.7);
            long long ws = std::max (onset, end - maxW);
            if (end - ws < minW) ws = std::max (start, end - minW);
            endJob.active = true; endJob.ws = ws; endJob.end = end; endJob.pStart = start; endJob.idx = phraseIdx;
        }

        void decideEnd (double gapAfter) noexcept
        {
            endJob.active = false;
            if (! st.on) return;
            const long long outPos = t - L;
            if (endJob.ws <= outPos + 64) return;   // trop tard pour cette phrase
            if (! rateAllows (endJob.idx)) return;
            bool doRev = st.rvOn && st.rvMode != 2, doEcho = st.ecOn && st.ecMode != 2, doSt = st.stOn && st.stTarget != 1;
            if (st.rate == 0)
            {
                // l'IA dose : rien si la phrase suivante arrive tout de suite, et on varie les effets
                if (gapAfter < 0.22) { doEcho = false; doSt = false; if (st.rvMode == 0) doRev = false; }
                const int n = (doRev && st.rvMode == 0 ? 1 : 0) + (doEcho ? 1 : 0) + (doSt ? 1 : 0);
                if (n > 1)
                {
                    const int pick = autoAlt++ % 3;
                    const bool canRev = doRev && st.rvMode == 0;
                    doEcho = doEcho && (pick == 0 || (! canRev && ! doSt) || (pick == 1 && ! canRev) || (pick == 2 && ! doSt));
                    if (canRev) doRev = ! doEcho && (pick == 1 || ! doSt);
                    doSt = doSt && ! doEcho && ! (canRev && doRev);
                }
            }
            if (st.panOn && endJob.ws > outPos + 64)
            {
                // auto-pan sur la fin de phrase et sa queue (2 temps)
                const long long a = endJob.ws, b = endJob.end + (long long) (2.0 * beatSec() * sr);
                const int ramp = (int) (sr * 0.05);
                for (long long p = a; p < b && p < t + (long long) mask / 2; ++p)
                {
                    const float g = std::min ({ 1.0f, (float) (p - a) / ramp, (float) (b - p) / ramp });
                    auto& d = panG[(size_t) (p & mask)];
                    d = std::max (d, g);
                }
                addMark (6, a, b);
            }
            if (! spaced (endJob.end)) doRev = doEcho = doSt = false;
            if (st.rate == 0 && doSt && (doEcho || (doRev && st.rvMode == 0)) && (++stCount % 3) != 0) doSt = false;   // le stutter reste rare

            if (doEcho || doRev || doSt) lastFx = endJob.end;
            if (doEcho) addMark (2, endJob.ws, endJob.end + (long long) (2.0 * ecTime));
            if (doEcho) scheduleSend (st.ecMode == 1 ? std::max (endJob.pStart, endJob.end - (long long) (sr * 1.2)) : endJob.ws, endJob.end);
            if (doRev) renderReverseEnd();
            if (doSt) renderStutter (endJob.end - stSlice(), stSlice(), endJob.end, false);
            // AD-LIB automatique : la fin de phrase repart en écho « téléphone », côté alterné (une phrase sur deux en mode auto)
            if (st.adOn && spaced (endJob.end) && (st.rate != 0 || (++adCount % 2) == 0))
            {
                const long long a = std::max (endJob.ws, endJob.end - (long long) (0.9 * sr));
                if (a > outPos + 64 && endJob.end - a > (long long) (0.08 * sr)) { adSide ^= 1; renderAdlib (a, endJob.end, adSide == 0 ? -1.0f : 1.0f); }
            }
        }

        bool spaced (long long at) const noexcept
        {
            const double beats = st.rate == 0 ? 4.0 : 2.0;
            return (double) (at - lastFx) >= beats * beatSec() * sr;
        }

        int stSlice() const noexcept { return (int) (std::min (0.3, beatSec() * stDivBeats[juce::jlimit (0, 7, st.stDiv)]) * sr); }

        void addMark (int type, long long a, long long b) noexcept
        {
            const juce::SpinLock::ScopedTryLockType tl (logLock);
            if (! tl.isLocked()) return;
            marks[(size_t) markW] = { a, b, type };
            markW = (markW + 1) % (int) marks.size();
        }

        void scheduleSend (long long a, long long b) noexcept
        {
            const long long outPos = t - L;
            const int fade = (int) (sr * 0.004);
            for (long long p = std::max (a, outPos + 1); p < b; ++p)
            {
                const float g = (float) std::min ({ 1.0, (double) (p - a) / fade, (double) (b - p) / fade });
                auto& s = sendG[(size_t) (p & mask)];
                s = std::max (s, g);
            }
        }

        void addWet (long long p, float l, float r) noexcept
        {
            if (p <= t - L) return;
            wet[(size_t) (2 * wetType)][(size_t) (p & mask)] += l; wet[(size_t) (2 * wetType + 1)][(size_t) (p & mask)] += r;
        }

        float peakOf (long long a, int len) const noexcept
        {
            float pk = 1.0e-6f;
            for (int i = 0; i < len; ++i) { const size_t q = (size_t) ((a + i) & mask); pk = std::max ({ pk, std::abs (inR[0][q]), std::abs (inR[1][q]) }); }
            return pk;
        }

        // segment [a, a+len) inversé (avec ou sans réverb) dans tmp, retourne la longueur
        int renderReversed (long long a, int len, float verbAmt) noexcept
        {
            const int tail = (int) (verbAmt * 0.8 * sr);
            const int total = std::min ((int) tmpL.size(), len + tail);
            verb.setup (0.4f + 1.6f * verbAmt, 0.6f); verb.clear();
            for (int i = 0; i < total; ++i)
            {
                float x0 = 0, x1 = 0;
                if (i < len)
                {
                    const size_t q = (size_t) ((a + i) & mask);
                    const float fi = std::min (1.0f, std::min ((float) i, (float) (len - i)) / (float) (sr * 0.006));
                    x0 = inR[0][q] * fi; x1 = inR[1][q] * fi;
                }
                float vl, vr; verb.process (0.5f * (x0 + x1), vl, vr);
                tmpL[(size_t) i] = x0 * (1.0f - 0.5f * verbAmt) + vl * verbAmt * 1.6f;
                tmpR[(size_t) i] = x1 * (1.0f - 0.5f * verbAmt) + vr * verbAmt * 1.6f;
            }
            for (int i = 0; i < total / 2; ++i) { std::swap (tmpL[(size_t) i], tmpL[(size_t) (total - 1 - i)]); std::swap (tmpR[(size_t) i], tmpR[(size_t) (total - 1 - i)]); }
            return total;
        }

        float tmpPeak (int total) const noexcept
        {
            float pk = 1.0e-6f;
            for (int i = 0; i < total; ++i) pk = std::max ({ pk, std::abs (tmpL[(size_t) i]), std::abs (tmpR[(size_t) i]) });
            return pk;
        }

        void renderReverseEnd() noexcept
        {
            const long long outPos = t - L;
            long long a = endJob.ws; const long long b = endJob.end;
            const double segBeats = rvBeats[juce::jlimit (0, 4, st.rvLen)];
            if (segBeats > 0.0) a = std::max (a, b - (long long) (segBeats * beatSec() * sr));
            const int len = (int) std::max<long long> (16, b - a);
            const float pk = peakOf (a, len);
            const int total = renderReversed (a, len, st.rvVerb);
            const float gain = pk / tmpPeak (total);  wetType = 1;
            long long dest;
            if (st.rvMode == 1)
            {
                dest = a;
                const int fade = (int) (sr * 0.008);
                for (long long p = std::max (a - fade, outPos + 1); p < b + fade; ++p)
                {
                    const double d = p < a ? (double) (a - p) / fade : p >= b ? (double) (p - b) / fade : 0.0;
                    auto& g = dryG[(size_t) (p & mask)];
                    g = std::min (g, (float) std::min (1.0, d));
                }
                // en mode remplacer, le mot inversé ne doit pas dépasser sur la phrase suivante
            }
            else dest = b + (long long) (rvPosBeats[juce::jlimit (0, 3, st.rvPos)] * beatSec() * sr);
            const int fo = (int) (sr * 0.012);
            for (int i = 0; i < total; ++i)
            {
                float g = gain;
                if (i > total - fo) g *= (float) (total - i) / (float) fo;
                addWet (dest + i, tmpL[(size_t) i] * g, tmpR[(size_t) i] * g);
            }
            addMark (1, dest, dest + total);
        }

        // Stutter : la tranche [a, a+len) répétée ; avant (premier mot, finit à « anchor »)
        // ou après (dernier mot, commence à « anchor »)
        void renderStutter (long long a, int len, long long anchor, bool before, int repsOverride = -1, bool flat = false, int pattern = -1) noexcept
        {
            int reps = repsOverride > 0 ? repsOverride : st.stRepeats;
            if (before) while (reps > 1 && (double) len * reps > preMax * sr) --reps;
            addMark (3, before ? anchor - (long long) reps * len : anchor, before ? anchor : anchor + (long long) reps * len);
            const float pk = peakOf (a, len);
            const float base = flat ? 1.0f / std::max (0.3f, lvlTarget[3]) : 1.0f;  wetType = 3;   // haché « à la place » : même volume que la voix
            const int fade = std::max (8, (int) (sr * 0.006));   // tranches fondues : haché mais musical
            float lp[2] { 0, 0 };
            for (int k = 0; k < reps; ++k)
            {
                // k = 0 : répétition la plus proche du mot d'origine
                if (pattern >= 0 && ! ((pattern >> (k % 8)) & 1)) continue;   // pas éteint de la grille
                const float g = pattern >= 0 ? base * (k == 0 ? 1.0f : std::max (0.5f, std::pow (st.stFb, (float) (k % 8) * 0.25f)))
                              : flat ? base * (k == 0 ? 1.0f : std::max (0.35f, std::pow (st.stFb, (float) k * 0.5f))) : base * std::pow (st.stFb, (float) k);
                if (g < 0.003f) break;
                const float prog = reps > 1 ? (float) k / (float) (reps - 1) : 0.0f;
                float speed = 1.0f; bool rev = false; float cut = 1.0f;
                switch (st.stFx)
                {
                    case 1: speed = std::pow (2.0f, (before ? -(float) k : (float) k) / 12.0f); break;
                    case 2: speed = std::pow (2.0f, (before ? (float) k : -(float) k) / 12.0f); break;
                    case 3: cut = before ? 1.0f - 0.85f * prog : 0.15f + 0.85f * prog; break;
                    case 4: cut = before ? 0.15f + 0.85f * prog : 1.0f - 0.85f * prog; break;
                    case 5: speed = before ? 1.0f : std::max (0.25f, 1.0f - 0.7f * prog); break;
                    case 6: rev = (k % 2) == 1; break;
                    default: break;
                }
                const float coef = std::exp (-2.0f * (float) pi * (300.0f + 16000.0f * cut * cut) / (float) sr);
                const long long dest = before ? anchor - (long long) (k + 1) * len : anchor + (long long) k * len;
                lp[0] = lp[1] = 0.0f;
                for (int i = 0; i < len; ++i)
                {
                    float pos = (float) i * speed;
                    if (pos >= (float) len - 1.0f) break;
                    if (rev) pos = (float) (len - 1) - pos;
                    const int ip = (int) pos; const float fr = pos - (float) ip;
                    const size_t q0 = (size_t) ((a + ip) & mask), q1 = (size_t) ((a + ip + 1) & mask);
                    float l = inR[0][q0] + fr * (inR[0][q1] - inR[0][q0]);
                    float r = inR[1][q0] + fr * (inR[1][q1] - inR[1][q0]);
                    if (st.stFx == 3 || st.stFx == 4) { lp[0] = l + coef * (lp[0] - l); lp[1] = r + coef * (lp[1] - r); l = lp[0]; r = lp[1]; }
                    const int remain = (int) ((float) (len - 1) / speed) - i;
                    const float env = std::min (1.0f, std::min ((float) i, (float) std::max (0, remain)) / (float) fade);
                    addWet (dest + i, l * g * env, r * g * env);
                }
            }
            juce::ignoreUnused (pk);
        }

        // Effets posés avant la phrase : préparés dès que le début de phrase est capté
        void runStartJob() noexcept
        {
            if (! startJob.active || t < startJob.readyAt) return;
            startJob.active = false;
            const long long s0 = startJob.start;
            if (startJob.rv)
            {
                const int len = startJob.rvLen;
                const float pk = peakOf (s0, len);
                const int total = renderReversed (s0, len, st.rvVerb);
                const float gain = pk / tmpPeak (total);  wetType = 1;
                const int fo = (int) (sr * 0.006);
                for (int i = 0; i < total; ++i)
                {
                    float g = gain;
                    if (i > total - fo) g *= (float) (total - i) / (float) fo;
                    addWet (s0 - total + i, tmpL[(size_t) i] * g, tmpR[(size_t) i] * g);
                }
                addMark (1, s0 - total, s0);
            }
            if (startJob.st) renderStutter (s0, startJob.stLen, s0, true);
            if (startJob.bv && ! bvJob.active)
            {
                bvJob = {};
                bvJob.active = true; bvJob.start = s0; bvJob.len = startJob.bvLen;
                bvJob.grab = (int) (0.16 * sr); bvJob.done = 0;
            }
        }

        //------------------------------------------------------------------
        // Backverb : réverb du début de phrase, calculée par morceaux, posée à
        // l'envers pour qu'elle « monte » jusqu'au premier mot
        void runBackverb() noexcept
        {
            if (! bvJob.active) return;
            const int mode = st.bvMode;
            if (bvJob.done == 0)
            {
                float t60 = 0.6f + 3.4f * st.bvDecay, tone = st.bvTone;
                if (mode == 3) tone *= 0.25f;
                if (mode == 4) t60 = 8.0f;
                verb.setup (t60, tone); verb.clear();
                bvJob.pk = 1.0e-6f;
            }
            const int total = bvJob.len;
            const int chunk = std::min (total - bvJob.done, 6144);
            for (int i = bvJob.done; i < bvJob.done + chunk; ++i)
            {
                float x = 0.0f;
                if (i < bvJob.grab)
                {
                    const size_t q = (size_t) ((bvJob.start + i) & mask);
                    const float fi = std::min (1.0f, std::min ((float) i, (float) (bvJob.grab - i)) / (float) (sr * 0.004));
                    x = 0.5f * (inR[0][q] + inR[1][q]) * fi;
                    if (mode == 2 && 2 * i < bvJob.grab)   // shimmer : la même attaque une octave plus haut
                    {
                        const size_t q2 = (size_t) ((bvJob.start + 2 * i) & mask);
                        x = 0.5f * x + 0.5f * (inR[0][q2] + inR[1][q2]) * 0.5f * fi;
                    }
                    bvJob.pk = std::max (bvJob.pk, std::abs (x));
                }
                float vl, vr; verb.process (x, vl, vr);
                tmpL[(size_t) i] = vl; tmpR[(size_t) i] = vr;
            }
            bvJob.done += chunk;
            if (bvJob.done < total) return;

            // 1) couleur « souffle » : sans graves boueux, aigus adoucis
            {
                Biquad hpL, hpR, lpL, lpR;
                hpL.highpass (sr, 280.0, 0.7071); hpR = hpL;
                lpL.lowpass (sr, mode == 3 ? 3500.0 : 9500.0, 0.7071); lpR = lpL;
                for (int i = 0; i < total; ++i)
                {
                    tmpL[(size_t) i] = lpL.process (hpL.process (tmpL[(size_t) i]));
                    tmpR[(size_t) i] = lpR.process (hpR.process (tmpR[(size_t) i]));
                }
            }
            // 2) le point le plus fort de la réverb tombe PILE sur le premier mot :
            //    on saute le temps de « mise en route » de la réverb (sinon il y a un creux juste avant le mot)
            int kp = 0; float best = 0.0f, e = 0.0f;
            const float ec = std::exp (-1.0f / (0.004f * (float) sr));
            for (int i = 0; i < std::min (total, (int) (0.25 * sr)); ++i)
            {
                const float v = std::abs (tmpL[(size_t) i]) + std::abs (tmpR[(size_t) i]);
                e = v + ec * (e - v);
                if (e > best) { best = e; kp = i; }
            }
            const int len = total - kp;
            const float opk = std::max (1.0e-6f, best * 0.5f);
            // 3) niveau : la crête de la montée arrive légèrement sous la voix
            float gain = bvJob.pk / opk * 0.8f;  wetType = 0;   // assez présente pour s'entendre sur une prod, sans couvrir la voix
            if (mode == 1) gain *= 0.85f;
            // 4) forme de la montée : silence -> montée qui accélère -> coupure nette sur le mot (effet de surprise)
            const int cut = std::max (8, (int) (sr * (mode == 4 ? 0.0015 : 0.003)));
            for (int j = 0; j < len; ++j)
            {
                const int kk = kp + j;                         // j = distance avant le mot
                const float u = 1.0f - (float) j / (float) len; // 0 au début de la montée, 1 sur le mot
                float g = gain;
                switch (mode)
                {
                    case 1:  g *= u * u * u; break;                       // doux : montée lente
                    case 4:  g *= std::min (1.0f, u * 6.0f); break;        // gaté : plein puis coupé net
                    default: g *= u * u; break;                            // classique / shimmer / sombre
                }
                if (j < cut) g *= (float) j / (float) cut;                 // pas de clic à la coupure
                addWet (bvJob.start - 1 - j, tmpL[(size_t) kk] * g, tmpR[(size_t) kk] * g);
            }
            addMark (0, bvJob.start - len, bvJob.start);
            bvJob.active = false;
        }

        //------------------------------------------------------------------
        // Petite réverb stéréo dédiée (FDN 8 lignes) pour les rendus
        struct RenderVerb
        {
            std::array<DelayLine, 8> d;
            std::array<float, 8> fb {}, lp {};
            std::array<int, 8> len {};
            float damp = 0.5f;
            double sr = 48000.0;
            void prepare (double s) { sr = s; for (auto& x : d) x.prepare ((int) (s * 0.12)); }
            void clear() { for (auto& x : d) x.reset(); lp.fill (0.0f); }
            void setup (float t60, float tone)
            {
                static constexpr float ms[8] = { 31.3f, 37.9f, 43.1f, 47.7f, 53.3f, 61.1f, 67.9f, 73.7f };
                for (int k = 0; k < 8; ++k)
                {
                    len[(size_t) k] = (int) (ms[k] * 0.001f * (float) sr);
                    fb[(size_t) k] = std::pow (10.0f, -3.0f * (float) len[(size_t) k] / (t60 * (float) sr));
                }
                damp = std::exp (-2.0f * (float) pi * (2500.0f + 9000.0f * tone) / (float) sr);
            }
            void process (float x, float& outL, float& outR) noexcept
            {
                float o[8];
                for (int k = 0; k < 8; ++k)
                {
                    const float v = d[(size_t) k].tap (len[(size_t) k]);
                    lp[(size_t) k] = v + damp * (lp[(size_t) k] - v);
                    o[k] = lp[(size_t) k] * fb[(size_t) k];
                }
                for (int h = 1; h < 8; h <<= 1)
                    for (int i = 0; i < 8; i += h << 1)
                        for (int j = i; j < i + h; ++j) { const float a = o[j], b = o[j + h]; o[j] = a + b; o[j + h] = a - b; }
                for (int k = 0; k < 8; ++k) { o[k] *= 0.35355339f; d[(size_t) k].push (o[k] + x * (k & 1 ? 0.4f : -0.4f)); }
                outL = (o[0] + o[2] + o[4] + o[6]) * 0.5f;
                outR = (o[1] + o[3] + o[5] + o[7]) * 0.5f;
            }
        };

        std::array<int, armSize> armHist {};
        int armNow = 0, armPrev = 0, armDone = 0;
        std::array<long long, 10> armStart {};   // index = type de bloc (0..3, 9 AD-LIB)
        long long manualBv = -1, manualBvAt = 0;
        std::vector<float> panG;
        std::array<std::vector<float>, 2> outR;
        bool tsActive = false; long long tsStart = 0; double tsRead = 0.0, tsZone = 1.0; int tsFadeIn = 0; float panAmt = 0.0f;
        float ecGate = 0.0f, gateA = 0.99f, lvlA = 0.99f;
        std::array<float, 5> lvlTarget {};   // 0 backverb, 1 reverse, 2 (écho), 3 stutter, 4 ad-lib
        struct BvJob { bool active = false; long long start = 0; int len = 0, grab = 0, done = 0; float pk = 0; };
        struct StartJob { bool active = false, bv = false, rv = false, st = false; long long start = 0, readyAt = 0; double gap = 0; int bvLen = 0, rvLen = 0, stLen = 0, stReps = 0; };
        struct EndJob { bool active = false; long long ws = 0, end = 0, pStart = 0; int idx = 0; };

        Settings st;
        double sr = 48000.0, tempo = 120.0;
        int L = 0, hop = 240, hopCount = 0, histPos = 0, activeHops = 0, phraseIdx = 0, autoAlt = 0, crushCount = 0;
        long long lastFx = -(1LL << 40); int stCount = 0;
        long long t = 0, mask = 0, phraseStart = 0, lastOnset = 0, lastActive = 0, silence = 1000000, silenceBefore = 0;
        std::array<std::vector<float>, 2> inR;
        std::array<std::vector<float>, 10> wet;   // 5 effets x 2 canaux : le volume s'applique à la lecture (réglage instantané)
        std::array<float, 5> lvlSm {};
        std::array<Biquad, 2> adHp, adLp;   // filtre téléphone de l'ad-lib
        int adSide = 0, adCount = 0;
        std::vector<float> adTmpL, adTmpR;   // tampons propres à l'ad-lib (le backverb garde les siens entre deux blocs)
        int wetType = 0;
        std::vector<float> dryG, sendG, tmpL, tmpR;
        std::array<DelayLine, 2> ec;
        std::array<Biquad, 2> ecLp, ecHp, ecBp;
        std::array<float, 6> prevDb {};
        float e2 = 0, speechRef = -50.0f, floorDb = -80.0f, ecTime = 0, wow = 0, crushHold[2] { 0, 0 };
        bool inPhrase = false;
        Envelope ms2, duck;
        RenderVerb verb, adVerbFx;
        BvJob bvJob;
        StartJob startJob;
        EndJob endJob;
        mutable juce::SpinLock logLock;
        std::array<Marker, 24> marks {};
        std::array<float, envBins> envHist {};
        int markW = 0, envCnt = 0;
        float envPk = 0.0f;
        long long outNow = 0, inNow = 0;
    };
}
