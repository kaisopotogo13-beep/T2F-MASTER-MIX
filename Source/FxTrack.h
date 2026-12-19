#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <vector>

namespace t2f
{
    // =========================================================================
    // PISTE FX : les effets posés à la main dans le plugin, calés sur les mesures du morceau.
    // Le logiciel (FL Studio, Ableton…) donne la position de lecture à chaque bloc audio ;
    // le plugin déclenche les effets dont un bloc couvre cette position. Sauvegardé dans le projet.
    // =========================================================================
    struct FxBlock
    {
        int type = 0;           // 0 backverb, 1 reverse, 2 écho, 3 stutter, 4 radio, 5 tape stop, 6 auto-pan, 7 refrain, 8 demon
        double a = 0.0, b = 0.0; // début / fin en noires (ppq)
    };

    class FxTrack
    {
    public:
        static constexpr int numTypes = 10, maxBlocks = 512;   // + 5 tape stop, 6 auto-pan, 7 refrain, 8 demon, 9 ad-lib
        static constexpr int envPerQn = 32, envSize = envPerQn * 4 * 1500;   // 32 points par temps (haute définition), 1500 mesures

        // ---- interface (fil de l'interface)
        std::vector<FxBlock> blocks() const
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            return std::vector<FxBlock> (arr.begin(), arr.begin() + count);
        }
        void setBlocks (std::vector<FxBlock> v)
        {
            for (auto& x : v) { if (x.b < x.a) std::swap (x.a, x.b); x.a = std::max (0.0, x.a); x.type = juce::jlimit (0, numTypes - 1, x.type); }
            v.erase (std::remove_if (v.begin(), v.end(), [] (const FxBlock& x) { return x.b - x.a < 1.0e-3; }), v.end());
            if ((int) v.size() > maxBlocks) v.resize ((size_t) maxBlocks);
            std::sort (v.begin(), v.end(), [] (const FxBlock& p, const FxBlock& q) { return p.a < q.a; });
            const juce::SpinLock::ScopedLockType sl (lock);
            count = (int) v.size();
            std::copy (v.begin(), v.end(), arr.begin());
            ++version;
        }
        int getVersion() const { return version.load(); }

        juce::ValueTree toTree() const
        {
            juce::ValueTree t ("FxTrack");
            for (auto& x : blocks())
            {
                juce::ValueTree c ("Block");
                c.setProperty ("type", x.type, nullptr); c.setProperty ("a", x.a, nullptr); c.setProperty ("b", x.b, nullptr);
                t.appendChild (c, nullptr);
            }
            // forme d'onde enregistrée (pour la retrouver à la réouverture du projet)
            int last = -1;
            for (int i = envSize - 1; i >= 0; --i) if (env[(size_t) i].load (std::memory_order_relaxed) != 0) { last = i; break; }
            if (last >= 0)
            {
                juce::MemoryBlock mb ((size_t) last + 1);
                auto* d = static_cast<uint8_t*> (mb.getData());
                for (int i = 0; i <= last; ++i) d[i] = env[(size_t) i].load (std::memory_order_relaxed);
                t.setProperty ("wave", mb.toBase64Encoding(), nullptr);
            }
            return t;
        }
        void fromTree (const juce::ValueTree& t)
        {
            std::vector<FxBlock> v;
            if (t.isValid())
                for (int i = 0; i < t.getNumChildren(); ++i)
                {
                    auto c = t.getChild (i);
                    v.push_back ({ (int) c.getProperty ("type", 0), (double) c.getProperty ("a", 0.0), (double) c.getProperty ("b", 0.0) });
                }
            setBlocks (std::move (v));
            for (auto& e : env) e.store (0, std::memory_order_relaxed);
            if (t.isValid() && t.hasProperty ("wave"))
            {
                juce::MemoryBlock mb;
                if (mb.fromBase64Encoding (t.getProperty ("wave").toString()))
                {
                    auto* d = static_cast<const uint8_t*> (mb.getData());
                    for (int i = 0; i < (int) std::min ((size_t) envSize, mb.getSize()); ++i) env[(size_t) i].store (d[i], std::memory_order_relaxed);
                }
            }
        }
        void clearWave() { for (auto& e : env) e.store (0, std::memory_order_relaxed); }
        // dernière position enregistrée (en noires)
        double waveEndQn() const
        {
            for (int i = envSize - 1; i >= 0; --i) if (env[(size_t) i].load (std::memory_order_relaxed) != 0) return (double) (i + 1) / envPerQn;
            return 0.0;
        }

        // ---- audio (temps réel, jamais bloquant)
        // bits des effets actifs à la position ppq : bit 0 backverb … bit 4 radio
        int bitsAt (double ppq) noexcept
        {
            const juce::SpinLock::ScopedTryLockType tl (lock);
            if (! tl.isLocked()) return lastBits;
            int bits = 0;
            for (int i = 0; i < count; ++i)
            {
                const auto& x = arr[(size_t) i];
                if (x.a > ppq) break;
                if (ppq < x.b) bits |= 1 << x.type;
            }
            lastBits = bits;
            return bits;
        }
        bool hasAiBlocks() noexcept
        {
            const juce::SpinLock::ScopedTryLockType tl (lock);
            if (! tl.isLocked()) return lastHasAi;
            bool h = false;
            for (int i = 0; i < count && ! h; ++i) { const int ty = arr[(size_t) i].type; h = ty != 4 && ty != 7 && ty != 8; }   // radio, refrain, demon : sans AI FX   // tout sauf la radio passe par l'AI FX
            lastHasAi = h;
            return h;
        }
        // forme d'onde enregistrée pendant la lecture (affichage)
        void recordLevel (double ppq, float peak) noexcept
        {
            const int i = (int) std::floor (ppq * envPerQn);
            if (i < 0 || i >= envSize) return;
            const auto v = (uint8_t) juce::jlimit (0, 255, (int) std::round (std::sqrt (std::min (1.0f, peak)) * 255.0f));
            if (v > env[(size_t) i].load (std::memory_order_relaxed)) env[(size_t) i].store (v, std::memory_order_relaxed);
        }
        // tout un bloc audio : une valeur de crête par case (32 par temps)
        void recordBlock (double ppqStart, double qnPerSample, const float* l, const float* r, int n) noexcept
        {
            if (qnPerSample <= 0.0) return;
            int bin = (int) std::floor (ppqStart * envPerQn);
            float pk = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const int b = (int) std::floor ((ppqStart + i * qnPerSample) * envPerQn);
                if (b != bin) { recordLevel ((bin + 0.5) / envPerQn, pk); bin = b; pk = 0.0f; }
                pk = std::max (pk, std::max (std::abs (l[i]), r != nullptr ? std::abs (r[i]) : 0.0f));
            }
            recordLevel ((bin + 0.5) / envPerQn, pk);
        }
        float levelAt (int i) const noexcept { return i >= 0 && i < envSize ? env[(size_t) i].load (std::memory_order_relaxed) / 255.0f : 0.0f; }

        // position de lecture (écrite par l'audio, lue par l'interface)
        std::atomic<double> playPpq { 0.0 }, bpm { 120.0 };
        std::atomic<bool> playing { false };
        std::atomic<int> sigNum { 4 }, sigDen { 4 };
        double qnPerBar() const { return 4.0 * sigNum.load() / std::max (1, sigDen.load()); }

    private:
        mutable juce::SpinLock lock;
        std::array<FxBlock, maxBlocks> arr {};
        int count = 0, lastBits = 0;
        bool lastHasAi = false;
        std::atomic<int> version { 0 };
        std::array<std::atomic<uint8_t>, envSize> env {};
    };
}
