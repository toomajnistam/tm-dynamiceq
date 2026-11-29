#pragma once

#include "VisualFeed.h"

#include <deque>

class TMDynamicEQAudioProcessor;

namespace tmdeq
{
/**
    Decides which rendered sample is being heard "now", from wall-clock time alone.

    The display position advances at real-time speed (wall clock x sample rate), so audio that
    the host renders ahead in bursts (REAPER anticipative FX) is shown when it is played,
    not when it was rendered. Corrections:
      - never ahead of what was rendered (display <= produced);
      - resync at a discontinuity the audio thread reports (transport stop, prepareToPlay):
        display = that position + time elapsed since it was rendered;
      - if the backlog (produced - display) stays above what a host plausibly renders ahead
        (0.6 s while playing; ~2 blocks when the transport is stopped, i.e. live input)
        for the whole recent window (1.5 s), slowly catch up (0.5 s time constant);
      - hard resync to the newest audio if the backlog exceeds what the ring can hold.
    Pure logic (no JUCE GUI), so it is unit tested with simulated hosts.
*/
class PlaybackPacer
{
public:
    struct Input
    {
        double nowMs = 0.0;            // wall clock (ms)
        juce::int64 produced = 0;      // samples rendered so far
        double sampleRate = 48000.0;
        juce::uint32 discCount = 0;    // discontinuity counter from the audio thread
        juce::int64 discPos = 0;       // ... its sample position
        double discMs = 0.0;           // ... and wall time
        int transport = -1;            // -1 unknown, 0 stopped, 1 playing
        int blockSize = 512;
        juce::int64 maxBacklog = 1 << 17; // samples the UI may lag before a hard resync
    };

    static constexpr double windowMs = 1500.0;
    static constexpr double playingCapSec = 0.6;
    static constexpr double catchUpTauMs = 500.0;

    /** Advances to in.nowMs; returns the display position (samples, fractional). */
    double update (const Input& in);

    /** Pulls the position toward an externally known audible position (REAPER):
        snaps when far off, otherwise converges over a few frames. */
    void syncTo (double target, juce::int64 produced, double sampleRate);

    double getPosition() const noexcept { return pos; }
    double getLastDeltaSeconds() const noexcept { return lastDt; }
    void reset() noexcept { initialised = false; }

private:
    bool initialised = false;
    double pos = 0.0, lastMs = 0.0, sr = 0.0, lastDt = 0.0;
    juce::uint32 lastDisc = 0;
    std::deque<std::pair<double, double>> window; // (ms, backlog samples)
};

/** Among the snapshots, finds the rendered position whose host timeline position equals
    projSamples (only chunks rendered while playing). If several match (short loops), the one
    closest to hint wins. Returns false if none matches. */
bool mapTimelineToFeed (const VisualFeed&, double projSamples, double hint, juce::int64 minPos, double& outPos);

/**
    Per-UI-frame view of the audio feed at the audible position: analyzer window end, the
    bands' dynamic gain and detector level, and the output peak since the last frame.
    Uses REAPER's audible play position when available (exact), otherwise the PlaybackPacer.
*/
class VisualTimeline
{
public:
    explicit VisualTimeline (TMDynamicEQAudioProcessor&);

    struct Frame
    {
        juce::int64 pos = 0;           // absolute sample position on screen
        double dtSec = 0.0;            // wall time since the previous frame
        std::array<float, numBands> dyn {}, det {};
        float peak[2] {};              // linear output peak of the audio since the previous frame
        bool reaperLocked = false;     // REAPER audible position in use
    };

    const Frame& update();
    const Frame& getFrame() const noexcept { return frame; }

    /** Offscreen snapshot tool: always show the newest rendered audio and treat each
        update() as frameSeconds of time (there is no real-time playback to follow). */
    void setOfflineMode (double frameSeconds) noexcept { followLatest = true; offlineDt = frameSeconds; }

    /** Longest analyzer window the UI reads. */
    static constexpr int maxWindow = 8192;

private:
    TMDynamicEQAudioProcessor& proc;
    PlaybackPacer pacer;
    Frame frame;
    double lastMs = -1.0;
    juce::int64 lastPos = -1;
    bool followLatest = false;
    double offlineDt = 0.0;
};

} // namespace tmdeq
