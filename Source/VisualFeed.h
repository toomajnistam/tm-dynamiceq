#pragma once

#include <juce_core/juce_core.h>
#include "Parameters.h"

#include <array>
#include <atomic>
#include <memory>

namespace tmdeq
{
/**
    Audio -> UI data, tagged with a running sample position, so the UI can show what is
    being *heard* rather than what was just rendered (REAPER's anticipative FX renders
    audio up to a few hundred ms ahead of playback, in bursts).

    - Analyzer ring: one mono sample per processed sample, indexed by absolute sample position.
      The audio thread always overwrites (never blocks / never drops); the UI reads any window
      that is still inside the ring.
    - Snapshot ring: per chunk of ~256 samples, the dynamic gain / detector level of every band
      and the output peak of that chunk, plus the host project position of the chunk.
      Each slot is a tiny seqlock so a torn read is detected.

    Single producer (audio thread), single consumer (message thread), lock-free and wait-free.
    The sample position counter never resets (prepareToPlay marks a discontinuity instead).
*/
class VisualFeed
{
public:
    static constexpr int analyzerCapacity = 1 << 18;   // 5.4 s @ 48 kHz, 2.7 s @ 96 kHz
    static constexpr int snapshotCapacity = 1 << 12;   // 4096 chunks (>= 1M samples at 256/chunk)
    static constexpr int analyzerSafety   = 1 << 15;   // never read this close to the write head's wrap
    static constexpr int snapshotSafety   = 64;

    enum Flags { flagPlaying = 1, flagHasTransport = 2 };

    struct Snapshot
    {
        juce::int64 endPos = 0;     // absolute sample position just after the chunk
        int length = 0;             // samples in the chunk
        int flags = 0;
        double projPos = -1.0;      // host timeline position (samples) of the chunk's first sample, <0 = unknown
        std::array<float, numBands> dyn {}, det {};
        std::array<float, 2> peak {};
    };

    VisualFeed()
        : analyzer (new std::atomic<float>[(size_t) analyzerCapacity]),
          slots (new Slot[(size_t) snapshotCapacity])
    {
        for (int i = 0; i < analyzerCapacity; ++i)
            analyzer[(size_t) i].store (0.0f, std::memory_order_relaxed);
    }

    //============================================================================== audio thread
    void writeAnalyzer (juce::int64 pos, float v) noexcept
    {
        analyzer[(size_t) (pos & (analyzerCapacity - 1))].store (v, std::memory_order_relaxed);
    }

    /** Everything up to (not including) pos has been written. */
    void publish (juce::int64 pos) noexcept { produced.store (pos, std::memory_order_release); }

    void pushSnapshot (const Snapshot& s) noexcept
    {
        const auto idx = snapWritten.load (std::memory_order_relaxed);
        auto& sl = slots[(size_t) (idx & (snapshotCapacity - 1))];
        sl.seq.store (-1, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);
        sl.endPos.store (s.endPos, std::memory_order_relaxed);
        sl.length.store (s.length, std::memory_order_relaxed);
        sl.flags.store (s.flags, std::memory_order_relaxed);
        sl.projPos.store (s.projPos, std::memory_order_relaxed);
        for (size_t b = 0; b < (size_t) numBands; ++b)
        {
            sl.dyn[b].store (s.dyn[b], std::memory_order_relaxed);
            sl.det[b].store (s.det[b], std::memory_order_relaxed);
        }
        sl.peak[0].store (s.peak[0], std::memory_order_relaxed);
        sl.peak[1].store (s.peak[1], std::memory_order_relaxed);
        sl.seq.store (idx, std::memory_order_release);
        snapWritten.store (idx + 1, std::memory_order_release);
    }

    /** Audio becomes discontinuous at pos (stop, reset): what was rendered before it
        (e.g. ahead-rendered audio the host throws away) will never be heard. */
    void markDiscontinuity (juce::int64 pos, double wallMs) noexcept
    {
        discPos.store (pos, std::memory_order_relaxed);
        discMs.store (wallMs, std::memory_order_relaxed);
        discCount.fetch_add (1, std::memory_order_release);
    }

    void setBlockSize (int n) noexcept { lastBlockSize.store (n, std::memory_order_relaxed); }

    //============================================================================== UI thread
    juce::int64 getProduced() const noexcept           { return produced.load (std::memory_order_acquire); }
    juce::int64 getSnapshotsWritten() const noexcept   { return snapWritten.load (std::memory_order_acquire); }
    juce::uint32 getDiscontinuityCount() const noexcept { return discCount.load (std::memory_order_acquire); }
    juce::int64 getDiscontinuityPos() const noexcept   { return discPos.load (std::memory_order_relaxed); }
    double getDiscontinuityMs() const noexcept         { return discMs.load (std::memory_order_relaxed); }
    int getBlockSize() const noexcept                  { return lastBlockSize.load (std::memory_order_relaxed); }

    /** Oldest snapshot index that is safe to read. */
    juce::int64 getOldestReadableSnapshot() const noexcept
    {
        return juce::jmax ((juce::int64) 0, getSnapshotsWritten() - (snapshotCapacity - snapshotSafety));
    }

    /** Reads snapshot #idx; false if it was not written yet, was overwritten or was being written. */
    bool readSnapshot (juce::int64 idx, Snapshot& out) const noexcept
    {
        if (idx < 0)
            return false;
        const auto& sl = slots[(size_t) (idx & (snapshotCapacity - 1))];
        if (sl.seq.load (std::memory_order_acquire) != idx)
            return false;
        out.endPos  = sl.endPos.load (std::memory_order_relaxed);
        out.length  = sl.length.load (std::memory_order_relaxed);
        out.flags   = sl.flags.load (std::memory_order_relaxed);
        out.projPos = sl.projPos.load (std::memory_order_relaxed);
        for (size_t b = 0; b < (size_t) numBands; ++b)
        {
            out.dyn[b] = sl.dyn[b].load (std::memory_order_relaxed);
            out.det[b] = sl.det[b].load (std::memory_order_relaxed);
        }
        out.peak[0] = sl.peak[0].load (std::memory_order_relaxed);
        out.peak[1] = sl.peak[1].load (std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_acquire);
        return sl.seq.load (std::memory_order_relaxed) == idx;
    }

    /** Index of the newest snapshot with endPos <= pos (binary search), or -1. */
    juce::int64 findSnapshotAtOrBefore (juce::int64 pos, Snapshot& out) const noexcept
    {
        juce::int64 lo = getOldestReadableSnapshot(), hi = getSnapshotsWritten() - 1, best = -1;
        Snapshot s;
        while (lo <= hi)
        {
            const auto mid = lo + (hi - lo) / 2;
            if (! readSnapshot (mid, s))
            {
                lo = mid + 1; // only the oldest slots can be mid-overwrite
                continue;
            }
            if (s.endPos <= pos) { best = mid; out = s; lo = mid + 1; }
            else                 { hi = mid - 1; }
        }
        return best;
    }

    /** Copies the num analyzer samples ending just before endPos. Samples before position 0
        read as silence. False if (part of) that window has already been overwritten. */
    bool readAnalyzer (juce::int64 endPos, float* dest, int num) const noexcept
    {
        const auto head = getProduced();
        endPos = juce::jmin (endPos, head);
        const auto start = endPos - num;
        if (start < head - (analyzerCapacity - analyzerSafety))
            return false;
        for (int i = 0; i < num; ++i)
        {
            const auto p = start + i;
            dest[i] = p < 0 ? 0.0f : analyzer[(size_t) (p & (analyzerCapacity - 1))].load (std::memory_order_relaxed);
        }
        return true;
    }

    /** Largest backlog (samples) the UI may lag behind the write head and still read a
        full analyzer window of maxWindow samples. */
    static constexpr juce::int64 maxReadableBacklog (int maxWindow) noexcept
    {
        return analyzerCapacity - analyzerSafety - maxWindow;
    }

private:
    struct Slot
    {
        std::atomic<juce::int64> seq { -1 };
        std::atomic<juce::int64> endPos { 0 };
        std::atomic<int> length { 0 }, flags { 0 };
        std::atomic<double> projPos { -1.0 };
        std::array<std::atomic<float>, numBands> dyn {}, det {};
        std::array<std::atomic<float>, 2> peak {};
    };

    std::unique_ptr<std::atomic<float>[]> analyzer;
    std::unique_ptr<Slot[]> slots;
    std::atomic<juce::int64> produced { 0 }, snapWritten { 0 };
    std::atomic<juce::uint32> discCount { 0 };
    std::atomic<juce::int64> discPos { 0 };
    std::atomic<double> discMs { 0.0 };
    std::atomic<int> lastBlockSize { 512 };

    JUCE_DECLARE_NON_COPYABLE (VisualFeed)
};

} // namespace tmdeq
