#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_cryptography/juce_cryptography.h>
#include <atomic>
#include <functional>
#include <thread>
#include <juce_data_structures/juce_data_structures.h>

#ifndef T2F_GUMROAD_PRODUCT_ID
 #define T2F_GUMROAD_PRODUCT_ID ""
#endif
#ifndef T2F_FREE_EDITION
 #define T2F_FREE_EDITION 0
#endif
#ifndef T2F_STORE_URL
 #define T2F_STORE_URL ""
#endif

namespace t2f
{
    //==========================================================================
    // Licence : essai gratuit de 14 jours, puis activation par une clé achetée
    // sur Gumroad (vérifiée en ligne une seule fois, ensuite le plugin marche
    // hors connexion). Vérification discrète tous les 30 jours si internet est
    // disponible (une clé remboursée est désactivée). Une clé = 3 ordinateurs.
    //==========================================================================
    class License
    {
    public:
        enum class State { trial, licensed, expired };

        static constexpr int trialDays = 14;
        static constexpr int maxMachines = 3;

        static License& get() { static License l; return l; }

        static constexpr bool freeEdition = T2F_FREE_EDITION != 0;
        State state() const noexcept { return freeEdition ? State::licensed : st.load(); }
        bool canProcess() const noexcept { return freeEdition || st.load() != State::expired; }
        int daysLeft() const noexcept { return left.load(); }
        juce::String key() const { const juce::ScopedLock sl (lock); return licKey; }
        static juce::String storeUrl() { return T2F_STORE_URL; }
        static bool storeReady() { return juce::String (T2F_GUMROAD_PRODUCT_ID).isNotEmpty(); }

        // résultat : ok + message en français ; appelé sur le fil des messages
        void activate (const juce::String& rawKey, std::function<void (bool, juce::String)> done)
        {
            const auto k = rawKey.trim().toUpperCase();
            if (k.length() < 8) { done (false, juce::String::fromUTF8 ("Clé invalide : vérifie qu'elle est complète.")); return; }
            if (isVip (k))   // accès VIP du créateur : marche hors connexion, sans boutique
            {
                store (k);
                done (true, juce::String::fromUTF8 ("Accès VIP activé. Bienvenue chez toi !"));
                return;
            }
            if (! storeReady()) { done (false, juce::String::fromUTF8 ("La boutique n'est pas encore ouverte : activation impossible pour l'instant.")); return; }

            std::thread ([this, k, done]
            {
                auto r = verify (k, true);
                juce::MessageManager::callAsync ([this, k, r, done]
                {
                    if (r.ok) { store (k); done (true, juce::String::fromUTF8 ("Merci ! T2F MASTER MIX est activé.")); }
                    else done (false, r.message);
                });
            }).detach();
        }

        void deactivateHere()
        {
            const juce::ScopedLock sl (lock);
            auto& f = file();
            f.removeValue ("key"); f.removeValue ("sig"); f.saveIfNeeded();
            licKey = {};
            refresh();
        }

        // rafraîchit l'état (appelé régulièrement par l'interface)
        void refresh()
        {
            if (freeEdition) return;
            const juce::ScopedLock sl (lock);
            auto& f = file();
            const auto k = f.getValue ("key");
            if (k.isNotEmpty() && f.getValue ("sig") == sign (k))
            {
                licKey = k; st = State::licensed; left = 0;
                recheckIfDue();
                return;
            }
            const auto start = trialStart();
            const auto used = (juce::Time::currentTimeMillis() - start) / (1000LL * 3600 * 24);
            const int l = (int) juce::jlimit<juce::int64> (0, trialDays, trialDays - used);
            left = l;
            st = l > 0 ? State::trial : State::expired;
        }

    private:
        License() { refresh(); }

        struct Result { bool ok = false; bool definitive = false; juce::String message; };

        static Result verify (const juce::String& k, bool increment)
        {
            Result r;
            juce::URL url ("https://api.gumroad.com/v2/licenses/verify");
            url = url.withParameter ("product_id", T2F_GUMROAD_PRODUCT_ID)
                     .withParameter ("license_key", k)
                     .withParameter ("increment_uses_count", increment ? "true" : "false");
            int status = 0;
            auto stream = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                                                     .withConnectionTimeoutMs (12000).withStatusCode (&status));
            if (stream == nullptr)
            {
                r.message = juce::String::fromUTF8 ("Pas de connexion internet : connecte-toi pour activer (une seule fois).");
                return r;
            }
            const auto json = juce::JSON::parse (stream->readEntireStreamAsString());
            if (! json.isObject())
            {
                r.message = juce::String::fromUTF8 ("Le serveur de licences ne répond pas, réessaie dans un moment.");
                return r;
            }
            if (! (bool) json.getProperty ("success", false))
            {
                r.definitive = status == 404 || status == 200;
                r.message = juce::String::fromUTF8 ("Clé inconnue : copie-la depuis l'e-mail de ton achat.");
                return r;
            }
            const auto p = json.getProperty ("purchase", {});
            if ((bool) p.getProperty ("refunded", false) || (bool) p.getProperty ("chargebacked", false) || (bool) p.getProperty ("disputed", false))
            {
                r.definitive = true;
                r.message = juce::String::fromUTF8 ("Cette clé a été remboursée et n'est plus valable.");
                return r;
            }
            if (increment && (int) json.getProperty ("uses", 0) > maxMachines)
            {
                r.definitive = true;
                r.message = juce::String::fromUTF8 ("Cette clé est déjà utilisée sur ") + juce::String (maxMachines)
                          + juce::String::fromUTF8 (" ordinateurs. Écris au vendeur pour la réinitialiser.");
                return r;
            }
            r.ok = true;
            return r;
        }

        static bool isVip (const juce::String& k)
        {
            return juce::SHA256 ((k + "|t2f-vip-2026").toUTF8()).toHexString() == "7db1bfa998e32a874b9475ab9ee1356d2114c7bca1694c47ef0781080d158cac";
        }

        void recheckIfDue()
        {
            if (isVip (licKey)) return;
            auto& f = file();
            const auto last = f.getValue ("chk").getLargeIntValue();
            const auto now = juce::Time::currentTimeMillis();
            if (! storeReady() || checking.load() || now - last < 30LL * 24 * 3600 * 1000) return;
            checking = true;
            const auto k = licKey;
            std::thread ([this, k]
            {
                auto r = verify (k, false);
                juce::MessageManager::callAsync ([this, k, r]
                {
                    checking = false;
                    const juce::ScopedLock sl (lock);
                    auto& f2 = file();
                    if (r.ok) { f2.setValue ("chk", juce::String (juce::Time::currentTimeMillis())); f2.saveIfNeeded(); }
                    else if (r.definitive) { f2.removeValue ("key"); f2.removeValue ("sig"); f2.saveIfNeeded(); licKey = {}; }
                    // pas de réseau : on garde l'activation et on réessaiera plus tard
                });
            }).detach();
        }

        void store (const juce::String& k)
        {
            const juce::ScopedLock sl (lock);
            auto& f = file();
            f.setValue ("key", k); f.setValue ("sig", sign (k));
            f.setValue ("chk", juce::String (juce::Time::currentTimeMillis()));
            f.saveIfNeeded();
            refresh();
        }

        static juce::String machine()
        {
            auto id = juce::SystemStats::getUniqueDeviceID();
            if (id.isEmpty()) id = juce::SystemStats::getComputerName() + juce::SystemStats::getLogonName();
            return id;
        }

        static juce::String sign (const juce::String& k)
        {
            const auto s = k + "|" + machine() + "|T2F-7c41e9-mastermix-2026";
            return juce::SHA256 (s.toUTF8()).toHexString();
        }

        // début de l'essai, gardé à deux endroits pour qu'il ne se remette pas à zéro facilement
        juce::int64 trialStart()
        {
            auto& f = file();
            auto second = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                              .getChildFile (".t2fa").getChildFile ("cache.dat");
            const auto now = juce::Time::currentTimeMillis();
            juce::int64 a = decode (f.getValue ("t0")), b = decode (second.loadFileAsString());
            juce::int64 start = now;
            if (a > 0) start = std::min (start, a);
            if (b > 0) start = std::min (start, b);
            if (a != start) { f.setValue ("t0", encode (start)); f.saveIfNeeded(); }
            if (b != start) { second.getParentDirectory().createDirectory(); second.replaceWithText (encode (start)); }
            return start;
        }

        static juce::String encode (juce::int64 t)
        {
            const auto s = juce::String (t);
            return s + ":" + juce::SHA256 ((s + "t2f-trial").toUTF8()).toHexString().substring (0, 16);
        }
        static juce::int64 decode (const juce::String& v)
        {
            const auto s = v.upToFirstOccurrenceOf (":", false, false).trim();
            if (s.isEmpty() || encode (s.getLargeIntValue()) != v.trim()) return 0;
            return s.getLargeIntValue();
        }

        juce::PropertiesFile& file()
        {
            if (props == nullptr)
            {
                juce::PropertiesFile::Options o;
                o.applicationName = "T2F Master Mix";
                o.folderName = "T2F Audio";
                o.filenameSuffix = "licence";
                o.osxLibrarySubFolder = "Application Support";
                o.storageFormat = juce::PropertiesFile::storeAsXML;
                props = std::make_unique<juce::PropertiesFile> (o);
            }
            return *props;
        }

        juce::CriticalSection lock;
        std::unique_ptr<juce::PropertiesFile> props;
        juce::String licKey;
        std::atomic<State> st { State::trial };
        std::atomic<int> left { trialDays };
        std::atomic<bool> checking { false };
    };
}
