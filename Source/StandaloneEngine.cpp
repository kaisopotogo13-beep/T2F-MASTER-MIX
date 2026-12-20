#include "StandaloneEngine.h"
#include "AiMixAnalysis.h"
#include "Params.h"
#include "CDSPResampler.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace t2f
{
    namespace
    {
        void setParam (juce::AudioProcessor& p, const juce::String& id, float v)
        {
            for (auto* prm : p.getParameters())
                if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                    if (r->getParameterID() == id) { r->setValueNotifyingHost (r->convertTo0to1 (v)); return; }
        }
        float getParam (juce::AudioProcessor& p, const juce::String& id)
        {
            for (auto* prm : p.getParameters())
                if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                    if (r->getParameterID() == id) return r->convertFrom0to1 (r->getValue());
            return 0.0f;
        }

        // tête de lecture pour l'export / l'analyse (tempo + position musicale)
        struct OfflineHead : juce::AudioPlayHead
        {
            double bpm = 120.0, ppq = 0.0;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo i; i.setBpm (bpm); i.setIsPlaying (true); i.setPpqPosition (ppq);
                i.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
                return i;
            }
        };

        // copie du plugin, avec la même configuration, pour travailler hors-ligne sans toucher à la lecture
        std::unique_ptr<juce::AudioProcessor> makeClone (const juce::MemoryBlock& state, double rate, int block)
        {
            std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
            auto layout = p->getBusesLayout();
            if (layout.inputBuses.size() > 1) { layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo(); p->setBusesLayout (layout); }
            p->setRateAndBufferSizeDetails (rate, block);
            if (state.getSize() > 0) p->setStateInformation (state.getData(), (int) state.getSize());
            p->setNonRealtime (true);
            return p;
        }
    }

    StandaloneEngine::StandaloneEngine() { formats.registerBasicFormats(); }

    StandaloneEngine::~StandaloneEngine()
    {
        pool.removeAllJobs (true, 20000);
        delete media.exchange (nullptr);
    }

    void StandaloneEngine::prepare (double sampleRate, int maxBlock)
    {
        const bool rateChanged = std::abs (sampleRate - sr) > 0.5;
        sr = sampleRate; maxBlk = std::max (16, maxBlock);
        scBuf.setSize (2, maxBlk, false, true, false);
        prodAligned.setSize (2, maxBlk, false, true, false);
        scPtr[0] = scBuf.getReadPointer (0); scPtr[1] = scBuf.getReadPointer (1);
        mixer.prepare (sr);
        // la carte son a changé de débit : on reconvertit les fichiers en arrière-plan
        if (rateChanged && media.load() != nullptr)
            runJob ([this]
            {
                const juce::ScopedLock sl (mediaLock);
                auto* m = media.load();
                if (m == nullptr) return;
                auto nm = std::make_unique<Media> (*m);
                nm->deviceSr = sr;
                if (nm->voiceSrcSr > 0) nm->voice = resample (nm->voiceSrc, nm->voiceSrcSr, sr);
                if (nm->prodSrcSr > 0)  nm->prod  = resample (nm->prodSrc,  nm->prodSrcSr,  sr);
                nm->updateLength();
                install (std::move (nm));
            });
    }

    //==========================================================================
    bool StandaloneEngine::beginBlock (float* const* io, int nch, int n, double& bpm, double& ppq, bool& isPlaying) noexcept
    {
        cur = enabled ? media.load (std::memory_order_acquire) : nullptr;
        if (cur == nullptr || n > maxBlk) { cur = nullptr; return false; }
        // un média préparé pour un autre débit n'est pas joué (la conversion est en cours)
        if (std::abs (cur->deviceSr - sr) > 0.5) { for (int c = 0; c < nch; ++c) juce::FloatVectorOperations::clear (io[c], n); scBuf.clear(); isPlaying = false; return true; }
        const bool pl = playing.load();
        const juce::int64 p = pos.load();
        const juce::int64 sync = (juce::int64) std::llround (syncMs.load() * 0.001 * sr);
        for (int c = 0; c < nch; ++c)
            for (int i = 0; i < n; ++i) io[c][i] = pl ? sampleAt (cur->voice, c, p + i - sync) : 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            float* s = scBuf.getWritePointer (c);
            for (int i = 0; i < n; ++i) s[i] = pl ? sampleAt (cur->prod, c, p + i) : 0.0f;
        }
        bpm = bpmA.load();
        ppq = ((double) p / sr - beatOffset.load()) * bpm / 60.0;
        isPlaying = pl;
        return true;
    }

    void StandaloneEngine::endBlock (float* const* io, int nch, int n, int procLatency) noexcept
    {
        if (cur == nullptr) return;
        const bool pl = playing.load();
        const juce::int64 p = pos.load();
        for (int c = 0; c < 2; ++c)
        {
            float* d = prodAligned.getWritePointer (c);
            for (int i = 0; i < n; ++i) d[i] = pl ? sampleAt (cur->prod, c, p + i - procLatency) : 0.0f;
        }
        const float* pr[2] { prodAligned.getReadPointer (0), prodAligned.getReadPointer (1) };
        mixer.process (io, nch, pr, n, t2f::dsp::dbToGain (prodGainDb.load()), carve.load(), monitorProd.load());
        if (pl)
        {
            juce::int64 np = p + n;
            // fin : on laisse passer la queue de réverb (latence + 2 s)
            if (np >= cur->length + procLatency + (juce::int64) (2.0 * sr))
            {
                if (loop.load()) np = 0;
                else { np = 0; playing = false; }
            }
            pos = np;
        }
        blockCounter.fetch_add (1);
        cur = nullptr;
    }

    //==========================================================================
    juce::AudioBuffer<float> StandaloneEngine::resample (const juce::AudioBuffer<float>& in, double from, double to)
    {
        if (std::abs (from - to) < 0.5) return in;
        const int outLen = (int) std::llround ((double) in.getNumSamples() * to / from);
        juce::AudioBuffer<float> out (in.getNumChannels(), std::max (1, outLen));
        std::vector<double> ib ((size_t) in.getNumSamples()), ob ((size_t) std::max (1, outLen));
        for (int c = 0; c < in.getNumChannels(); ++c)
        {
            for (int i = 0; i < in.getNumSamples(); ++i) ib[(size_t) i] = in.getSample (c, i);
            r8b::CDSPResampler rs (from, to, 4096, 2.0, 206.91, r8b::fprLinearPhase);
            rs.oneshot (ib.data(), (int) ib.size(), ob.data(), outLen);
            for (int i = 0; i < outLen; ++i) out.setSample (c, i, (float) ob[(size_t) i]);
        }
        return out;
    }

    bool StandaloneEngine::decode (const juce::File& f, juce::AudioBuffer<float>& out, double& rate, juce::String& err)
    {
        std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
        if (r == nullptr) { err = juce::String::fromUTF8 ("Format non reconnu : ") + f.getFileName(); return false; }
        if (r->lengthInSamples <= 0 || r->lengthInSamples > (juce::int64) (r->sampleRate * 60 * 20)) { err = juce::String::fromUTF8 ("Fichier vide ou trop long (20 min max) : ") + f.getFileName(); return false; }
        const int len = (int) r->lengthInSamples;
        out.setSize (2, len);
        r->read (&out, 0, len, 0, true, true);
        if (r->numChannels == 1) out.copyFrom (1, 0, out, 0, 0, len);
        rate = r->sampleRate;
        return true;
    }

    void StandaloneEngine::install (std::unique_ptr<Media> m)
    {
        {
            const juce::SpinLock::ScopedLockType nl (nameLock);
            cVoiceName = m != nullptr ? m->voiceName : juce::String();
            cProdName = m != nullptr ? m->prodName : juce::String();
        }
        cHasVoice = m != nullptr && m->voiceSrcSr > 0;
        cHasProd = m != nullptr && m->prodSrcSr > 0;
        cLength = m != nullptr ? m->length : 0;
        Media* old = media.exchange (m.release(), std::memory_order_acq_rel);
        if (old == nullptr) return;
        // on attend que le fil audio ait fini son bloc avec l'ancien média (ou qu'il ne tourne pas)
        const auto c0 = blockCounter.load();
        const auto t0 = juce::Time::getMillisecondCounter();
        while (blockCounter.load() < c0 + 2 && juce::Time::getMillisecondCounter() - t0 < 400) juce::Thread::sleep (2);
        delete old;
    }

    void StandaloneEngine::runJob (std::function<void()> job)
    {
        pool.addJob ([this, job]
        {
            jobRunning = true;
            job();
            jobRunning = false;
        });
    }

    //==========================================================================
    juce::String StandaloneEngine::loadNow (const juce::StringArray& paths, Slot slot)
    {
        const juce::ScopedLock sl (mediaLock);
        std::vector<std::pair<juce::AudioBuffer<float>, double>> dec;
        juce::StringArray names;
        for (auto& path : paths)
        {
            juce::AudioBuffer<float> b; double rate = 0; juce::String err;
            if (! decode (juce::File (path), b, rate, err)) return err;
            dec.push_back ({ std::move (b), rate });
            names.add (juce::File (path).getFileName());
            if (dec.size() == 2) break;
        }
        if (dec.empty()) return juce::String::fromUTF8 ("Aucun fichier");

        auto* curM = media.load();
        auto nm = curM != nullptr ? std::make_unique<Media> (*curM) : std::make_unique<Media>();
        nm->deviceSr = sr;
        auto put = [&] (bool asProd, size_t k)
        {
            if (asProd) { nm->prodSrc = dec[k].first; nm->prodSrcSr = dec[k].second; nm->prodName = names[(int) k]; nm->prod = resample (nm->prodSrc, nm->prodSrcSr, sr); }
            else        { nm->voiceSrc = dec[k].first; nm->voiceSrcSr = dec[k].second; nm->voiceName = names[(int) k]; nm->voice = resample (nm->voiceSrc, nm->voiceSrcSr, sr); }
        };
        juce::String msg;
        if (dec.size() == 2)
        {
            // IA : le fichier aux graves continus et toujours actif est la prod
            const auto f0 = ai::features (dec[0].first, dec[0].second), f1 = ai::features (dec[1].first, dec[1].second);
            const bool firstIsProd = ai::looksLikeProd (f0, f1);
            put (firstIsProd, 0); put (! firstIsProd, 1);
            msg = juce::String::fromUTF8 ("Voix : ") + nm->voiceName + juce::String::fromUTF8 ("  •  Prod : ") + nm->prodName;
        }
        else
        {
            bool asProd = slot == Slot::prod;
            if (slot == Slot::autoDetect)
            {
                const auto f = ai::features (dec[0].first, dec[0].second);
                asProd = nm->voiceSrcSr > 0 && nm->prodSrcSr <= 0 ? true
                       : nm->prodSrcSr > 0 && nm->voiceSrcSr <= 0 ? false
                       : (f.lowRatio > 0.08f && f.activity > 0.85f);
            }
            put (asProd, 0);
            msg = (asProd ? juce::String::fromUTF8 ("Prod : ") : juce::String::fromUTF8 ("Voix : ")) + names[0];
        }
        nm->updateLength();
        pos = 0;
        install (std::move (nm));
        return msg;
    }

    void StandaloneEngine::loadFiles (const juce::StringArray& paths, Slot slot, std::function<void (juce::String)> done)
    {
        runJob ([this, paths, slot, done]
        {
            const auto msg = loadNow (paths, slot);
            juce::MessageManager::callAsync ([done, msg] { if (done) done (msg); });
        });
    }

    void StandaloneEngine::setMediaForTest (const juce::AudioBuffer<float>& voice, const juce::AudioBuffer<float>& prod, double srcSr)
    {
        auto nm = std::make_unique<Media>();
        nm->deviceSr = sr;
        nm->voiceSrc = voice; nm->prodSrc = prod; nm->voiceSrcSr = srcSr; nm->prodSrcSr = srcSr;
        nm->voice = resample (voice, srcSr, sr); nm->prod = resample (prod, srcSr, sr);
        nm->voiceName = "voix"; nm->prodName = "prod";
        nm->updateLength();
        install (std::move (nm));
    }

    void StandaloneEngine::seek (double frac01)
    {
        pos = (juce::int64) (juce::jlimit (0.0, 1.0, frac01) * (double) cLength.load());
    }

    void StandaloneEngine::swapTracks()
    {
        runJob ([this]
        {
            const juce::ScopedLock sl (mediaLock);
            auto* m = media.load();
            if (m == nullptr) return;
            auto nm = std::make_unique<Media> (*m);
            std::swap (nm->voice, nm->prod); std::swap (nm->voiceSrc, nm->prodSrc);
            std::swap (nm->voiceSrcSr, nm->prodSrcSr); std::swap (nm->voiceName, nm->prodName);
            install (std::move (nm));
        });
    }

    bool StandaloneEngine::hasVoice() const { return cHasVoice.load(); }
    bool StandaloneEngine::hasProd() const  { return cHasProd.load(); }
    juce::String StandaloneEngine::voiceName() const { const juce::SpinLock::ScopedLockType nl (nameLock); return cVoiceName; }
    juce::String StandaloneEngine::prodName() const  { const juce::SpinLock::ScopedLockType nl (nameLock); return cProdName; }
    double StandaloneEngine::lengthSec() const { return (double) cLength.load() / sr; }

    //==========================================================================
    bool StandaloneEngine::exportNow (const juce::File& outFile, bool fullMix, const juce::MemoryBlock& state, juce::String& err)
    {
        const juce::ScopedLock sl (mediaLock);
        auto* m = media.load();
        if (m == nullptr || m->voiceSrcSr <= 0) { err = juce::String::fromUTF8 ("Importe d'abord une voix"); return false; }
        progress = 0.0f;
        const double rate = m->voiceSrcSr;
        const auto voice = m->voiceSrc;
        const auto prod = m->prodSrcSr > 0 ? resample (m->prodSrc, m->prodSrcSr, rate) : juce::AudioBuffer<float> (2, 1);
        const int block = 512;
        auto p = makeClone (state, rate, block);
        OfflineHead head; head.bpm = bpmA.load();
        p->setPlayHead (&head);
        p->prepareToPlay (rate, block);
        ProdMixer mx; mx.prepare (rate);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> io (4, block);
        // un premier bloc de silence : le plugin fixe son mode (et donc sa latence)
        io.clear(); p->processBlock (io, midi);
        const int lat = p->getLatencySamples();
        const int skip = lat + mx.latency();
        const juce::int64 len = std::max (voice.getNumSamples(), prod.getNumSamples());
        const juce::int64 total = len + (juce::int64) (4.0 * rate);   // + 4 s : la queue de réverb n'est pas coupée
        const juce::int64 sync = (juce::int64) std::llround (syncMs.load() * 0.001 * rate);
        const float gain = t2f::dsp::dbToGain (prodGainDb.load()), cv = carve.load();

        outFile.deleteFile();
        std::unique_ptr<juce::FileOutputStream> os (outFile.createOutputStream());
        if (os == nullptr) { err = juce::String::fromUTF8 ("Impossible d'écrire : ") + outFile.getFullPathName(); return false; }
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, 2, 24, {}, 0));
        if (w == nullptr) { err = "WAV 24 bits impossible"; return false; }
        os.release();

        juce::AudioBuffer<float> pr (2, block);
        juce::int64 written = 0;
        for (juce::int64 at = 0; at < total + skip; at += block)
        {
            const int n = (int) std::min ((juce::int64) block, total + skip - at);
            io.setSize (4, n, false, false, true);
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < 2; ++c)
                {
                    io.setSample (c, i, sampleAt (voice, c, at + i - sync));
                    io.setSample (2 + c, i, sampleAt (prod, c, at + i));
                    pr.setSample (c, i, sampleAt (prod, c, at + i - lat));
                }
            }
            head.ppq = ((double) at / rate - beatOffset.load()) * head.bpm / 60.0;
            p->processBlock (io, midi);
            float* o[2] { io.getWritePointer (0), io.getWritePointer (1) };
            const float* q[2] { pr.getReadPointer (0), pr.getReadPointer (1) };
            mx.process (o, 2, q, n, gain, cv, fullMix);
            // on retire la latence du début : le fichier commence pile avec la voix
            const int from = (int) juce::jlimit ((juce::int64) 0, (juce::int64) n, skip - at);
            if (from < n)
            {
                const float* src[2] { io.getReadPointer (0) + from, io.getReadPointer (1) + from };
                w->writeFromFloatArrays (src, 2, n - from);
                written += n - from;
            }
            progress = (float) ((double) at / (double) (total + skip));
        }
        w.reset();
        progress = 1.0f;
        p->setPlayHead (nullptr);
        return written > 0;
    }

    void StandaloneEngine::exportWav (const juce::File& out, bool fullMix, const juce::MemoryBlock& state, std::function<void (bool, juce::String)> done)
    {
        runJob ([this, out, fullMix, state, done]
        {
            juce::String err;
            const bool ok = exportNow (out, fullMix, state, err);
            juce::MessageManager::callAsync ([done, ok, err] { if (done) done (ok, err); });
        });
    }

    //==========================================================================
    AutoMixResult StandaloneEngine::autoMixNow (const juce::MemoryBlock& state)
    {
        AutoMixResult r;
        const juce::ScopedLock sl (mediaLock);
        auto* m = media.load();
        if (m == nullptr || m->voiceSrcSr <= 0 || m->prodSrcSr <= 0) { r.message = juce::String::fromUTF8 ("Importe une voix ET une prod"); return r; }
        progress = 0.05f;
        // 1) qui est qui ?
        auto fv = ai::features (m->voiceSrc, m->voiceSrcSr), fp = ai::features (m->prodSrc, m->prodSrcSr);
        if (ai::looksLikeProd (fv, fp))
        {
            auto nm = std::make_unique<Media> (*m);
            std::swap (nm->voice, nm->prod); std::swap (nm->voiceSrc, nm->prodSrc);
            std::swap (nm->voiceSrcSr, nm->prodSrcSr); std::swap (nm->voiceName, nm->prodName);
            install (std::move (nm));
            m = media.load();
            std::swap (fv, fp);
            r.swapped = true;
        }
        progress = 0.2f;
        // 2) tempo et tonalité de la prod
        ai::estimateTempo (m->prodSrc, m->prodSrcSr, r.bpm, r.beatOffset);
        progress = 0.4f;
        ai::estimateKey (m->prodSrc, m->prodSrcSr, r.keyRoot, r.minor, r.keyConfidence);
        progress = 0.5f;
        // 3) niveaux : prod (intégrée), voix (cible du Vocal Rider = niveau médian des passages chantés + 2 dB)
        r.prodLufs = ai::integratedLufs (m->prodSrc, m->prodSrcSr);
        r.riderTargetDb = juce::jlimit (-30.0f, -12.0f, fv.activeRmsDb + 2.0f);

        // 4) voix traitée par T2F (avec ces réglages) : sa loudness réelle, sur 45 s au plus
        const double rate = m->voiceSrcSr;
        const auto prodR = resample (m->prodSrc, m->prodSrcSr, rate);
        auto p = makeClone (state, rate, 512);
        setParam (*p, pid::rider, 70.0f); setParam (*p, pid::riderTarget, r.riderTargetDb); setParam (*p, pid::unmask, 50.0f);
        if (r.keyConfidence > 0.25f) { setParam (*p, pid::tuneKey, (float) r.keyRoot); setParam (*p, pid::tuneType, r.minor ? 1.0f : 0.0f); }
        OfflineHead head; head.bpm = r.bpm; p->setPlayHead (&head);
        p->prepareToPlay (rate, 512);
        const int len = std::min (m->voiceSrc.getNumSamples(), (int) (rate * 45.0));
        juce::AudioBuffer<float> out (2, len), io (4, 512);
        juce::MidiBuffer midi;
        for (int at = 0; at < len; at += 512)
        {
            const int n = std::min (512, len - at);
            io.setSize (4, n, false, false, true);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i) { io.setSample (c, i, sampleAt (m->voiceSrc, c, at + i)); io.setSample (2 + c, i, sampleAt (prodR, c, at + i)); }
            head.ppq = ((double) at / rate - r.beatOffset) * r.bpm / 60.0;
            p->processBlock (io, midi);
            for (int c = 0; c < 2; ++c) out.copyFrom (c, at, io, c, 0, n);
            progress = 0.5f + 0.45f * (float) at / (float) len;
        }
        p->setPlayHead (nullptr);
        r.voiceOutLufs = ai::integratedLufs (out, rate);
        // la voix 2 LU au-dessus de la prod : devant, sans écraser l'instru ; la prod n'est jamais remontée de plus de 3 dB
        r.prodGainDb = juce::jlimit (-12.0f, 3.0f, r.voiceOutLufs - 2.0f - r.prodLufs);
        r.ok = r.voiceOutLufs > -70.0f && r.prodLufs > -70.0f;
        progress = 1.0f;
        if (! r.ok) r.message = juce::String::fromUTF8 ("Voix ou prod trop faible pour être mesurée");
        return r;
    }

    void StandaloneEngine::autoMix (const juce::MemoryBlock& state, std::function<void (AutoMixResult)> done)
    {
        runJob ([this, state, done]
        {
            auto r = autoMixNow (state);
            juce::MessageManager::callAsync ([done, r] { if (done) done (r); });
        });
    }
}
