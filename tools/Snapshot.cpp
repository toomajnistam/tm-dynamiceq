// Offscreen editor snapshot: runs some test audio through the processor so the analyzer
// and dynamic curves have content, then renders the editor to a PNG.
//
//   cmake -B build -DTMDEQ_BUILD_SNAPSHOT=ON && cmake --build build --target TMDEQ_Snapshot
//   ./build/TMDEQ_Snapshot_artefacts/<Config>/TMDEQ_Snapshot screenshot.png [scale | WxH]
//   ./build/TMDEQ_Snapshot_artefacts/<Config>/TMDEQ_Snapshot --selftest
//   ./build/TMDEQ_Snapshot_artefacts/<Config>/TMDEQ_Snapshot out.png 1 full   (all 8 bands)

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
void setParam (TMDynamicEQAudioProcessor& p, const juce::String& id, float value)
{
    if (auto* prm = p.apvts.getParameter (id))
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

void setBand (TMDynamicEQAudioProcessor& p, int b, int type, float freq, float gain, float q,
              float thr, float ratio, float range, int mode)
{
    using namespace tmdeq;
    setParam (p, bandParamID (b, pid::type), (float) type);
    setParam (p, bandParamID (b, pid::freq), freq);
    setParam (p, bandParamID (b, pid::gain), gain);
    setParam (p, bandParamID (b, pid::q), q);
    setParam (p, bandParamID (b, pid::threshold), thr);
    setParam (p, bandParamID (b, pid::ratio), ratio);
    setParam (p, bandParamID (b, pid::range), range);
    setParam (p, bandParamID (b, pid::mode), (float) mode);
}

// Minimal DSP / state checks:  TMDEQ_Snapshot --selftest
int runSelfTest()
{
    constexpr double sr = 48000.0;
    constexpr int block = 256;
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what, double value)
    {
        std::printf ("[%s] %s (%.6f)\n", ok ? "PASS" : "FAIL", what, value);
        if (! ok) ++failures;
    };

    auto runSine = [&] (TMDynamicEQAudioProcessor& p, double freq, double amp, double seconds)
    {
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        double ph = 0.0, peakIn = 0.0, peakOut = 0.0, maxDiff = 0.0;
        const int blocks = (int) (seconds * sr / block);
        for (int b = 0; b < blocks; ++b)
        {
            std::vector<float> in ((size_t) block);
            for (int i = 0; i < block; ++i)
            {
                in[(size_t) i] = (float) (amp * std::sin (ph));
                ph += 2.0 * juce::MathConstants<double>::pi * freq / sr;
                buf.setSample (0, i, in[(size_t) i]);
                buf.setSample (1, i, in[(size_t) i]);
            }
            p.processBlock (buf, midi);
            if (b > blocks / 2)
                for (int i = 0; i < block; ++i)
                {
                    peakIn = juce::jmax (peakIn, (double) std::abs (in[(size_t) i]));
                    peakOut = juce::jmax (peakOut, (double) std::abs (buf.getSample (0, i)));
                    maxDiff = juce::jmax (maxDiff, (double) std::abs (buf.getSample (0, i) - in[(size_t) i]));
                }
        }
        return std::array<double, 3> { peakIn, peakOut, maxDiff };
    };

    using namespace tmdeq;
    auto prepare = [&] (TMDynamicEQAudioProcessor& p)
    {
        p.setPlayConfigDetails (2, 2, sr, block);
        p.prepareToPlay (sr, block);
    };
    auto gainAt = [&] (TMDynamicEQAudioProcessor& p, double freq, double seconds = 1.0)
    {
        const auto r = runSine (p, freq, 0.1, seconds);
        return 20.0 * std::log10 (r[1] / r[0]);
    };
    auto usedMask = [] (TMDynamicEQAudioProcessor& p)
    {
        int m = 0;
        for (int b = 0; b < numBands; ++b)
            m |= p.isBandUsed (b) ? (1 << b) : 0;
        return m;
    };
    // use only band `b` (slot 0..7)
    auto soloBand = [] (TMDynamicEQAudioProcessor& p, int b)
    {
        for (int i = 0; i < numBands; ++i)
            setParam (p, bandParamID (i, pid::used), i == b ? 1.0f : 0.0f);
    };

    {
        TMDynamicEQAudioProcessor p;
        prepare (p);
        check (p.getNumUsedBands() == 1 && p.isBandUsed (0), "default state: only band 1 used", p.getNumUsedBands());
        const auto r = runSine (p, 1000.0, 0.1, 1.0);
        check (r[2] < 1e-5, "defaults are transparent at -20 dBFS (max |out-in|)", r[2]);
        const auto r2 = runSine (p, 120.0, 0.5, 1.0);
        check (r2[2] < 1e-5, "defaults are transparent at -6 dBFS, 120 Hz", r2[2]);
        check (p.getLatencySamples() == 0, "reports 0 latency", p.getLatencySamples());
    }
    {
        TMDynamicEQAudioProcessor p;
        soloBand (p, 1);
        setBand (p, 1, bell, 1000.0f, 6.0f, 1.0f, 0.0f, 2.0f, 6.0f, modeCut);
        prepare (p);
        const double db = gainAt (p, 1000.0);
        check (std::abs (db - 6.0) < 0.1, "static bell +6 dB at centre", db);
    }
    {
        TMDynamicEQAudioProcessor p;
        soloBand (p, 1);
        // dynamic cut: threshold -40, ratio 20, range 9 -> sine at -20 dBFS in band should hit the range limit
        setBand (p, 1, bell, 1000.0f, 0.0f, 1.0f, -40.0f, 20.0f, 9.0f, modeCut);
        prepare (p);
        const double db = gainAt (p, 1000.0, 1.5);
        check (std::abs (db + 9.0) < 0.5, "dynamic cut limited by range (-9 dB)", db);
        check (std::abs (p.dynGainDb[1].load() + 9.0f) < 0.01f, "exposed dyn gain = -9 dB", p.dynGainDb[1].load());
        VisualFeed::Snapshot s;
        auto& feed = p.getVisualFeed();
        const bool ok = feed.readSnapshot (feed.getSnapshotsWritten() - 1, s);
        check (ok && std::abs (s.dyn[1] + 9.0f) < 0.01f && s.det[1] > -40.0f, "visual feed snapshot carries dyn gain -9 dB", s.dyn[1]);
        check (feed.getProduced() == (juce::int64) ((int) (1.5 * sr / block) * block), "feed sample counter = samples processed", (double) feed.getProduced());
    }
    {
        // unused band with gain set must not be processed
        TMDynamicEQAudioProcessor p;
        setBand (p, 5, bell, 1000.0f, 12.0f, 1.0f, 0.0f, 2.0f, 6.0f, modeCut);
        prepare (p);
        const auto r = runSine (p, 1000.0, 0.1, 1.0);
        check (r[2] < 1e-5, "unused band (+12 dB set) is not processed", r[2]);
    }
    {
        // add / undo / redo / remove
        TMDynamicEQAudioProcessor p;
        prepare (p);
        const int nb = p.addBand (2000.0f, 6.0f);
        check (nb == 1 && p.getNumUsedBands() == 2, "addBand activates next free slot (band 2)", nb);
        const float f = p.apvts.getRawParameterValue (bandParamID (1, pid::freq))->load();
        check (std::abs (f - 2000.0f) < 0.5f, "added band sits at requested freq", f);
        const double db = gainAt (p, 2000.0);
        check (std::abs (db - 6.0) < 0.1, "added band +6 dB at 2 kHz", db);

        p.undoManager.undo();
        check (usedMask (p) == 1, "undo removes the added band", usedMask (p));
        const auto r = runSine (p, 2000.0, 0.1, 1.0);
        check (r[2] < 1e-5, "after undo the plugin is transparent again", r[2]);
        p.undoManager.redo();
        check (usedMask (p) == 3, "redo brings it back", usedMask (p));

        const float ff = p.findFreeFrequency();
        check (ff > 20.0f && std::abs (std::log (ff / 1000.0f)) > 0.3f && std::abs (std::log (ff / 2000.0f)) > 0.3f,
               "findFreeFrequency avoids used bands", ff);

        p.removeBand (0);
        check (usedMask (p) == 2, "removeBand(1) leaves only band 2", usedMask (p));
        p.undoManager.undo();
        check (usedMask (p) == 3, "undo of remove", usedMask (p));

        int added = 0;
        while (p.addBand (p.findFreeFrequency()) >= 0 && added < 20) ++added;
        check (p.getNumUsedBands() == numBands && added == numBands - 2, "fills up to 8 bands, then refuses", p.getNumUsedBands());

        // a re-added slot starts from defaults (previous settings don't leak)
        setParam (p, bandParamID (4, pid::threshold), -50.0f);
        p.removeBand (4);
        const int again = p.addBand (500.0f);
        const float thr = p.apvts.getRawParameterValue (bandParamID (4, pid::threshold))->load();
        check (again == 4 && std::abs (thr - ranges::thrDef) < 0.01f, "re-added band starts from defaults", thr);
    }
    {
        // new-format state round trip
        TMDynamicEQAudioProcessor a, b;
        a.addBand (3456.0f, -3.0f);
        setParam (a, pid::outGain, -4.5f);
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        const float f = b.apvts.getRawParameterValue (bandParamID (1, pid::freq))->load();
        const float o = b.apvts.getRawParameterValue (pid::outGain)->load();
        check (std::abs (f - 3456.0f) < 0.5f && std::abs (o + 4.5f) < 0.01f && usedMask (b) == 3,
               "state save/restore round trip (incl. used bands)", f);
    }
    {
        // v0.1.0 session: no bN_used and no b5..b8 params -> bands 1-4 used, 5-8 unused
        TMDynamicEQAudioProcessor a;
        setBand (a, 0, lowShelf, 100.0f, 0.0f, 0.71f, 0.0f, 2.0f, 6.0f, modeCut);
        setBand (a, 1, bell, 400.0f, 0.0f, 1.0f, 0.0f, 2.0f, 6.0f, modeCut);
        setBand (a, 2, bell, 2000.0f, 6.0f, 1.0f, 0.0f, 2.0f, 6.0f, modeCut);
        setBand (a, 3, highShelf, 8000.0f, 0.0f, 0.71f, 0.0f, 2.0f, 6.0f, modeCut);
        auto st = a.apvts.copyState();
        for (int i = st.getNumChildren(); --i >= 0;)
        {
            const auto id = st.getChild (i).getProperty ("id").toString();
            if (id.endsWith ("_used") || id.startsWith ("b5_") || id.startsWith ("b6_") || id.startsWith ("b7_") || id.startsWith ("b8_"))
                st.removeChild (i, nullptr);
        }
        juce::MemoryBlock mb;
        a.copyXmlToBinary (*st.createXml(), mb);

        TMDynamicEQAudioProcessor b;
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        check (usedMask (b) == 0x0f, "v0.1.0 state loads with bands 1-4 used, 5-8 unused", usedMask (b));
        const int t0 = (int) b.apvts.getRawParameterValue (bandParamID (0, pid::type))->load();
        check (t0 == lowShelf, "v0.1.0 band settings preserved", t0);
        prepare (b);
        const double db = gainAt (b, 2000.0);
        check (std::abs (db - 6.0) < 0.15, "v0.1.0 state sounds the same (+6 dB bell at 2 kHz)", db);
    }
    //============================================================================== visual sync
    {
        // snapshot ring: ordering across wrap-around, overwritten slots refused, binary search
        auto feed = std::make_unique<VisualFeed>();
        const int total = VisualFeed::snapshotCapacity * 3 + 17;
        for (int i = 0; i < total; ++i)
        {
            VisualFeed::Snapshot s;
            s.endPos = (juce::int64) (i + 1) * 256;
            s.length = 256;
            s.dyn[0] = (float) i;
            feed->pushSnapshot (s);
        }
        bool ordered = true;
        juce::int64 prev = -1, count = 0;
        for (auto idx = feed->getOldestReadableSnapshot(); idx < feed->getSnapshotsWritten(); ++idx)
        {
            VisualFeed::Snapshot s;
            if (! feed->readSnapshot (idx, s)) { ordered = false; break; }
            ordered = ordered && s.endPos > prev && s.endPos == (idx + 1) * 256 && (int) s.dyn[0] == (int) idx;
            prev = s.endPos;
            ++count;
        }
        check (ordered && count == VisualFeed::snapshotCapacity - VisualFeed::snapshotSafety,
               "snapshot FIFO: in order, tagged, across wrap-around", (double) count);
        VisualFeed::Snapshot s;
        check (! feed->readSnapshot (5, s) && ! feed->readSnapshot (total, s), "snapshot FIFO: overwritten / unwritten slots are refused", 0.0);
        const auto at = feed->findSnapshotAtOrBefore ((juce::int64) (total - 100) * 256 + 255, s);
        check (at == total - 101 && s.endPos == (juce::int64) (total - 100) * 256, "snapshot lookup by sample position", (double) at);
    }
    {
        // analyzer ring: absolute-position reads, overwritten windows refused
        auto feed = std::make_unique<VisualFeed>();
        const juce::int64 n = VisualFeed::analyzerCapacity + 123457;
        for (juce::int64 i = 0; i < n; ++i)
            feed->writeAnalyzer (i, (float) (i % 100000));
        feed->publish (n);
        std::vector<float> w (2048);
        const bool ok = feed->readAnalyzer (n - 5000, w.data(), 2048);
        bool exact = ok;
        for (int i = 0; i < 2048; ++i)
            exact = exact && juce::exactlyEqual (w[(size_t) i], (float) ((n - 5000 - 2048 + i) % 100000));
        check (exact, "analyzer ring: window ending at a given sample position", (double) ok);
        check (! feed->readAnalyzer (n - VisualFeed::analyzerCapacity + 100, w.data(), 2048), "analyzer ring: overwritten window refused", 0.0);
    }
    {
        // transport tagging: project position per chunk, stop = discontinuity, loop != discontinuity,
        // and mapping the host timeline back onto the rendered stream (REAPER mode)
        struct FakePlayHead : juce::AudioPlayHead
        {
            bool playing = false;
            juce::int64 time = 0;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo pi;
                pi.setIsPlaying (playing);
                pi.setTimeInSamples (time);
                return pi;
            }
        } ph;

        TMDynamicEQAudioProcessor p;
        p.setPlayHead (&ph);
        prepare (p);
        auto& feed = p.getVisualFeed();
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        auto run = [&] (int blocks, bool playing)
        {
            for (int i = 0; i < blocks; ++i)
            {
                buf.clear();
                ph.playing = playing;
                p.processBlock (buf, midi);
                if (playing)
                    ph.time += block;
            }
        };
        run (10, false);
        const auto d0 = feed.getDiscontinuityCount();
        ph.time = 48000 * 10; // play from 10 s
        run (100, true);
        check (feed.getDiscontinuityCount() == d0, "play start / playing is not a resync point", (double) feed.getDiscontinuityCount());

        double mapped = 0.0;
        const juce::int64 playStartPos = 10 * block;
        const bool found = mapTimelineToFeed (feed, 48000.0 * 10 + 1000.0, (double) feed.getProduced(), 0, mapped);
        check (found && std::abs (mapped - (double) (playStartPos + 1000)) < 0.5, "host timeline position maps to the rendered sample", mapped);

        ph.time = 48000 * 10; // loop back
        run (20, true);
        check (feed.getDiscontinuityCount() == d0, "loop / seek while playing keeps the stream (no resync)", (double) feed.getDiscontinuityCount());
        // after the loop the same timeline position exists twice: the hint picks the right one
        const auto loopStart = playStartPos + 100 * block;
        mapTimelineToFeed (feed, 48000.0 * 10 + 1000.0, (double) loopStart + 900.0, 0, mapped);
        check (std::abs (mapped - (double) (loopStart + 1000)) < 0.5, "timeline mapping picks the loop pass nearest the estimate", mapped);

        const auto stopPos = feed.getProduced();
        run (5, false);
        check (feed.getDiscontinuityCount() == d0 + 1 && feed.getDiscontinuityPos() == stopPos, "transport stop marks a discontinuity at the stop sample",
               (double) feed.getDiscontinuityPos());
        p.setPlayHead (nullptr);
    }

    // Simulated host + UI: REAPER-style anticipative rendering (200 ms ahead, in bursts of 4 blocks),
    // live (stopped transport) before and after, a UI stall. "audible" = sample heard at time t.
    auto simulate = [&] (double aheadSec, bool stallUi, const char* label)
    {
        PlaybackPacer pacer;
        VisualFeed::Snapshot dummy; juce::ignoreUnused (dummy);
        const double T = block / sr * 1000.0; // block period, ms
        const double t0 = 2000.0, t1 = 8000.0, tEnd = 11000.0;
        juce::int64 produced = 0, playStartPos = 0, stopPos = 0;
        juce::uint32 disc = 1; // prepareToPlay
        juce::int64 discPos = 0; double discMs = 0.0;
        double nextLiveMs = T, nextUi = 0.0;
        double maxErrPlay = 0.0, maxErrLive = 0.0, maxAheadOfAudible = -1e9, sumNaive = 0.0;
        int nPlay = 0;
        const auto ahead = (juce::int64) (aheadSec * sr);

        for (double t = 0.0; t < tEnd; t += 0.25)
        {
            const bool playing = t >= t0 && t < t1;
            double audible;
            if (t < t0)       audible = t * 0.001 * sr - block;
            else if (playing) audible = (double) playStartPos + (t - t0) * 0.001 * sr - block;
            else              audible = (double) stopPos + (t - t1) * 0.001 * sr - block;

            // ---- host / audio thread ----
            if (playing)
            {
                if (playStartPos == 0) { playStartPos = produced; audible = (double) playStartPos - block; }
                while ((double) produced - audible < (double) (ahead - 4 * block))
                    produced += 4 * block; // burst of 4 blocks, rendered (almost) instantly
            }
            else if (t >= t1 && stopPos == 0)
            {
                stopPos = produced; // ahead-rendered audio is discarded by the host
                ++disc; discPos = produced; discMs = t;
                nextLiveMs = t + T;
                audible = (double) stopPos - block;
            }
            else if (t >= nextLiveMs)
            {
                produced += block; // live: one block per block period
                nextLiveMs += T;
            }

            // ---- UI at 60 Hz ----
            if (t >= nextUi)
            {
                nextUi += 1000.0 / 60.0;
                if (stallUi && t > 5000.0 && t < 5400.0)
                    continue;
                PlaybackPacer::Input in;
                in.nowMs = t; in.produced = produced; in.sampleRate = sr;
                in.discCount = disc; in.discPos = discPos; in.discMs = discMs;
                in.transport = playing ? 1 : 0; in.blockSize = block;
                in.maxBacklog = (juce::int64) (1.5 * sr);
                const double d = pacer.update (in);
                const double err = d - audible;
                if (t > 300.0 && (t < t0 || t > t1 + 60.0))
                    maxErrLive = juce::jmax (maxErrLive, std::abs (err));
                if (playing && t > t0 + 60.0)
                {
                    maxErrPlay = juce::jmax (maxErrPlay, std::abs (err));
                    maxAheadOfAudible = juce::jmax (maxAheadOfAudible, err);
                    sumNaive += (double) produced - audible;
                    ++nPlay;
                }
            }
        }
        const double ms = 1000.0 / sr;
        std::printf ("       %s: max |display-audible| playing %.1f ms (ahead max %.1f ms), live %.1f ms; v0.2.0 would show %.0f ms early\n",
                     label, maxErrPlay * ms, maxAheadOfAudible * ms, maxErrLive * ms, sumNaive / juce::jmax (1, nPlay) * ms);
        return std::array<double, 3> { maxErrPlay * ms, maxAheadOfAudible * ms, maxErrLive * ms };
    };
    {
        const auto r = simulate (0.2, false, "200 ms render-ahead");
        check (r[0] < 25.0 && r[1] < 11.0, "pacer: anticipative bursts (200 ms) shown in real time, never more than 1 block ahead", r[0]);
        check (r[2] < 25.0, "pacer: live / after stop follows within ~1 block + 1 frame", r[2]);
        const auto r2 = simulate (0.5, true, "500 ms render-ahead + 400 ms UI stall");
        check (r2[0] < 25.0 && r2[1] < 11.0, "pacer: 500 ms render-ahead and a UI stall stay aligned", r2[0]);
    }
    {
        // lagging estimate (e.g. a burst of audio that was never going to be played) is caught up
        PlaybackPacer pacer;
        PlaybackPacer::Input in;
        in.sampleRate = sr; in.transport = 0; in.blockSize = block; in.maxBacklog = (juce::int64) (1.5 * sr);
        in.produced = 0; in.nowMs = 0.0;
        pacer.update (in);
        in.produced = (juce::int64) (0.9 * sr); // 0.9 s rendered at once while stopped
        double lag = 0.0;
        for (double t = 16.0; t <= 5000.0; t += 1000.0 / 60.0)
        {
            in.nowMs = t;
            in.produced = (juce::int64) (0.9 * sr) + (juce::int64) (t * 0.001 * sr);
            lag = (double) in.produced - pacer.update (in);
        }
        check (lag / sr * 1000.0 < 30.0, "pacer: excess backlog with stopped transport is caught up (ms left)", lag / sr * 1000.0);
    }
    //============================================================================== editor sizing
    {
        using Ed = TMDynamicEQAudioProcessorEditor;
        auto makeEditor = [] (TMDynamicEQAudioProcessor& p)
        {
            return std::unique_ptr<Ed> (dynamic_cast<Ed*> (p.createEditorIfNeeded()));
        };
        // every child of the view (recursively), mapped into editor coordinates, must lie inside
        // the editor; the view must be scaled uniformly by min(w/1100, h/620)
        auto checkLayout = [&] (Ed& ed, int w, int h)
        {
            ed.setSize (w, h);
            auto& view = ed.getView();
            const auto edBounds = ed.getLocalBounds().toFloat().expanded (0.51f);
            bool inside = true;
            int n = 0;
            std::function<void (juce::Component&)> visit = [&] (juce::Component& c)
            {
                for (auto* ch : c.getChildren())
                {
                    if (! ch->isVisible() || ch->getWidth() <= 0)
                        continue;
                    const auto inView = view.getLocalArea (ch->getParentComponent(), ch->getBounds().toFloat());
                    // view-local -> editor-local goes through the view's transform
                    const auto inEd = ed.getLocalArea (&view, inView);
                    inside = inside && edBounds.contains (inEd) && view.getLocalBounds().toFloat().expanded (0.51f).contains (inView);
                    ++n;
                    visit (*ch);
                }
            };
            visit (view);
            const auto viewInEd = ed.getLocalArea (&view, view.getLocalBounds().toFloat());
            const float expS = juce::jmin ((float) w / 1100.0f, (float) h / 620.0f);
            const auto& t = view.getTransform();
            const bool uniform = std::abs (t.mat00 - expS) < 1e-4f && std::abs (t.mat11 - expS) < 1e-4f
                              && std::abs (t.mat01) < 1e-6f && std::abs (t.mat10) < 1e-6f;
            // the view fills the editor along the constrained axis and (up to 2x stretch) the other one too
            // the view fills the editor (to the floor of one design pixel), centred
            const float tol = 1.0f + expS;
            const bool fills = std::abs (viewInEd.getWidth() - (float) w) <= tol && std::abs (viewInEd.getHeight() - (float) h) <= tol
                            && std::abs (viewInEd.getCentreX() - w * 0.5f) < 1.0f && std::abs (viewInEd.getCentreY() - h * 0.5f) < 1.0f;
            const bool graphOk = view.getDisplay().getWidth() >= 966 && view.getDisplay().getHeight() >= 372;
            char label[160];
            std::snprintf (label, sizeof (label), "editor %dx%d: %d children inside, uniform scale %.3f, fills window, graph absorbs extra (view %dx%d)",
                           w, h, n, (double) expS, view.getWidth(), view.getHeight());
            check (inside && uniform && fills && graphOk && n > 20 && edBounds.contains (viewInEd), label, (double) t.mat00);
        };

        TMDynamicEQAudioProcessor p;
        auto ed = makeEditor (p);
        check (ed != nullptr && ed->getWidth() == 770 && ed->getHeight() == 434, "new instance opens at 70 % (770x434)", ed->getWidth());
        check (ed->isResizable() && ed->getConstrainer() != nullptr && ed->getConstrainer()->getMinimumWidth() == 550
               && ed->getConstrainer()->getMaximumWidth() == 2200,
               "resizable by host, limits 550x310 .. 2200x1240", ed->getConstrainer()->getMinimumWidth());

        for (auto sz : { juce::Point<int> (770, 434), { 1100, 620 }, { 900, 300 }, { 600, 900 }, { 1700, 700 },
                         { 550, 310 }, { 2200, 1240 }, { 300, 200 }, { 2600, 400 }, { 1155, 651 }, { 963, 543 } })
            checkLayout (*ed, sz.x, sz.y);

        // host-style negotiation (what JUCE's VST3 checkSizeConstraint does with getConstrainer()):
        // limits only, the proposed aspect ratio is kept
        {
            auto* c = ed->getConstrainer();
            juce::Rectangle<int> r (0, 0, 1700, 700), r2 (0, 0, 300, 2000);
            c->checkBounds (r, ed->getBounds(), juce::Desktop::getInstance().getDisplays().getTotalBounds (true), false, false, true, true);
            c->checkBounds (r2, ed->getBounds(), juce::Desktop::getInstance().getDisplays().getTotalBounds (true), false, false, true, true);
            check (r.getWidth() == 1700 && r.getHeight() == 700 && r2.getWidth() == 550 && r2.getHeight() == 1240,
                   "host-proposed sizes: clamped to limits, any aspect accepted", r2.getWidth());
        }

        // size is remembered in the state (not as a parameter) and restored by a new instance
        ed->setSize (1000, 564);
        check (p.uiWidth.load() == 1000 && p.uiHeight.load() == 564, "editor size tracked by the processor", p.uiWidth.load());
        const int numParams = p.getParameters().size();
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        p.editorBeingDeleted (ed.get());
        ed.reset();

        TMDynamicEQAudioProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        auto ed2 = makeEditor (q);
        check (ed2->getWidth() == 1000 && ed2->getHeight() == 564 && q.getParameters().size() == numParams
               && ! q.apvts.state.hasProperty ("uiWidth"),
               "UI size state round trip (1000x564), parameters unchanged", ed2->getWidth());
        q.editorBeingDeleted (ed2.get());
        ed2.reset();

        // an old session (no uiWidth/uiHeight) opens at the default size
        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        xml->removeAttribute ("uiWidth");
        xml->removeAttribute ("uiHeight");
        juce::MemoryBlock old;
        juce::AudioProcessor::copyXmlToBinary (*xml, old);
        TMDynamicEQAudioProcessor r;
        r.setStateInformation (old.getData(), (int) old.getSize());
        auto ed3 = makeEditor (r);
        check (ed3->getWidth() == 770 && ed3->getHeight() == 434, "session without UI size opens at 770x434", ed3->getWidth());
        r.editorBeingDeleted (ed3.get());
        ed3.reset();
    }
    std::printf ("%s\n", failures == 0 ? "ALL PASSED" : "FAILURES");
    return failures == 0 ? 0 : 1;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    if (argc > 1 && juce::String (argv[1]) == "--selftest")
        return runSelfTest();

    const juce::File outFile (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1])
                                       : juce::File::getCurrentWorkingDirectory().getChildFile ("screenshot.png"));
    // second argument: a scale ("0.7") or an editor size ("1700x700")
    const juce::String sizeArg (argc > 2 ? argv[2] : "1");
    const float scale = sizeArg.containsChar ('x') ? 1.0f : (float) sizeArg.getDoubleValue();
    const int edW = sizeArg.containsChar ('x') ? sizeArg.upToFirstOccurrenceOf ("x", false, false).getIntValue() : juce::roundToInt (1100 * scale);
    const int edH = sizeArg.containsChar ('x') ? sizeArg.fromFirstOccurrenceOf ("x", false, false).getIntValue() : juce::roundToInt (620 * scale);

    constexpr double sr = 48000.0;
    constexpr int block = 512;

    auto proc = std::make_unique<TMDynamicEQAudioProcessor>();
    proc->setPlayConfigDetails (2, 2, sr, block);
    proc->prepareToPlay (sr, block);

    // demo: two bands (band 2 added like the "+" button would), band 2 being dragged
    setBand (*proc, 0, tmdeq::bell, 300.0f, 0.0f, 1.2f, -42.0f, 4.0f, 12.0f, tmdeq::modeCut);
    const int added = proc->addBand (3150.0f, 4.5f);
    setBand (*proc, added, tmdeq::bell, 3150.0f, 4.5f, 0.9f, -70.0f, 3.0f, 3.0f, tmdeq::modeBoost);

    // layout check with all 8 bands:  TMDEQ_Snapshot out.png 1 full
    if (argc > 3 && juce::String (argv[3]) == "full")
        for (float g : { 3.0f, -4.0f, 2.0f, -2.5f, 5.0f, -6.0f })
            proc->addBand (proc->findFreeFrequency(), g);

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditorIfNeeded());
    auto* editor = dynamic_cast<TMDynamicEQAudioProcessorEditor*> (ed.get());
    if (editor == nullptr)
        return 1;

    editor->setSize (edW, edH);
    editor->getView().selectBand (added);
    editor->getView().getTimeline().setOfflineMode (3.0 * block / sr); // ticked every 3 blocks below
    editor->getView().getDisplay().previewNodeReadout (added, true); // drag readout + guide

    // pink-ish noise + a low tone + a 300 Hz tone
    juce::Random rng (1234);
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, phase1 = 0, phase2 = 0;
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;

    const int totalBlocks = (int) (2.5 * sr / block);
    for (int blk = 0; blk < totalBlocks; ++blk)
    {
        for (int i = 0; i < block; ++i)
        {
            const double white = rng.nextDouble() * 2.0 - 1.0;
            b0 = 0.99886 * b0 + white * 0.0555179; b1 = 0.99332 * b1 + white * 0.0750759;
            b2 = 0.96900 * b2 + white * 0.1538520; b3 = 0.86650 * b3 + white * 0.3104856;
            b4 = 0.55000 * b4 + white * 0.5329522; b5 = -0.7616 * b5 - white * 0.0168980;
            const double pink = (b0 + b1 + b2 + b3 + b4 + b5 + b6 + white * 0.5362) * 0.11;
            b6 = white * 0.115926;
            phase1 += 2.0 * juce::MathConstants<double>::pi * 95.0 / sr;
            phase2 += 2.0 * juce::MathConstants<double>::pi * 310.0 / sr;
            const double s = 0.35 * pink + 0.25 * std::sin (phase1) + 0.12 * std::sin (phase2);
            buf.setSample (0, i, (float) s);
            buf.setSample (1, i, (float) (s * 0.95));
        }
        proc->processBlock (buf, midi);
        if (blk % 3 == 0)
            editor->tick();
    }
    editor->tick();

    const auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    outFile.deleteFile();
    juce::FileOutputStream os (outFile);
    if (! os.openedOk() || ! juce::PNGImageFormat().writeImageToStream (img, os))
    {
        std::fprintf (stderr, "could not write %s\n", outFile.getFullPathName().toRawUTF8());
        return 1;
    }
    os.flush();
    std::printf ("wrote %s (%dx%d)\n", outFile.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());

    proc->editorBeingDeleted (ed.get());
    ed.reset();
    proc.reset();
    return 0;
}
