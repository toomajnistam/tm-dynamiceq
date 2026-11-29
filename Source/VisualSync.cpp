#include "VisualSync.h"
#include "PluginProcessor.h"

namespace tmdeq
{
//============================================================================== PlaybackPacer
double PlaybackPacer::update (const Input& in)
{
    const double rate = in.sampleRate > 0.0 ? in.sampleRate : 44100.0;
    const auto produced = (double) in.produced;

    if (! initialised || ! juce::exactlyEqual (rate, sr))
    {
        initialised = true;
        sr = rate;
        pos = produced;
        lastMs = in.nowMs;
        lastDt = 0.0;
        lastDisc = in.discCount;
        window.clear();
        return pos;
    }

    const double dtMs = juce::jmax (0.0, in.nowMs - lastMs);
    lastMs = in.nowMs;
    lastDt = dtMs * 0.001;

    if (in.discCount != lastDisc)
    {
        // what was rendered before the discontinuity is never heard
        lastDisc = in.discCount;
        pos = (double) in.discPos + juce::jmax (0.0, in.nowMs - in.discMs) * 0.001 * sr;
        window.clear();
    }
    else
    {
        pos += dtMs * 0.001 * sr; // real-time playback
    }

    pos = juce::jmin (pos, produced); // can't hear what isn't rendered yet

    double backlog = produced - pos;
    if (backlog > (double) in.maxBacklog)
    {
        pos = produced; // way behind (offline render, huge stall): jump to the newest audio
        backlog = 0.0;
        window.clear();
    }

    window.emplace_back (in.nowMs, backlog);
    while (! window.empty() && window.front().first < in.nowMs - windowMs)
        window.pop_front();

    double minBacklog = backlog;
    for (const auto& w : window)
        minBacklog = juce::jmin (minBacklog, w.second);

    const double span = window.empty() ? 0.0 : in.nowMs - window.front().first;
    const double cap = in.transport == 0 ? juce::jmax (2.0 * in.blockSize + 0.005 * sr, 0.02 * sr) // live: ~no buffering
                                         : playingCapSec * sr;                                   // render-ahead
    if (span >= windowMs * 0.5 && minBacklog > cap)
    {
        const double shift = (minBacklog - cap) * juce::jmin (1.0, dtMs / catchUpTauMs);
        pos += shift;
        for (auto& w : window)
            w.second -= shift;
    }
    return pos;
}

void PlaybackPacer::syncTo (double target, juce::int64 produced, double sampleRate)
{
    const double err = target - pos;
    if (std::abs (err) > 0.15 * sampleRate)
        pos = target;
    else
        pos += 0.35 * err;
    pos = juce::jmin (pos, (double) produced);
    window.clear(); // the external clock is the reference now
}

//============================================================================== timeline mapping
bool mapTimelineToFeed (const VisualFeed& feed, double projSamples, double hint, juce::int64 minPos, double& outPos)
{
    bool found = false;
    double bestDist = 0.0;
    VisualFeed::Snapshot s;
    for (auto idx = feed.getSnapshotsWritten() - 1; idx >= feed.getOldestReadableSnapshot(); --idx)
    {
        if (! feed.readSnapshot (idx, s))
            continue;
        if (s.endPos <= minPos)
            break;
        if ((s.flags & VisualFeed::flagPlaying) == 0 || s.projPos < 0.0)
            continue;
        const double off = projSamples - s.projPos;
        if (off < 0.0 || off > (double) s.length)
            continue;
        const double cand = (double) (s.endPos - s.length) + off;
        const double dist = std::abs (cand - hint);
        if (! found || dist < bestDist)
        {
            found = true;
            bestDist = dist;
            outPos = cand;
        }
    }
    return found;
}

//============================================================================== VisualTimeline
VisualTimeline::VisualTimeline (TMDynamicEQAudioProcessor& p) : proc (p) {}

const VisualTimeline::Frame& VisualTimeline::update()
{
    auto& feed = proc.getVisualFeed();
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double sr = proc.getSampleRateForUi();
    const auto produced = feed.getProduced();

    frame.dtSec = followLatest ? offlineDt
                               : (lastMs < 0.0 ? 0.0 : juce::jlimit (0.0, 0.25, (now - lastMs) * 0.001));
    lastMs = now;

    juce::int64 pos = produced;
    frame.reaperLocked = false;

    if (! followLatest)
    {
        // transport state of the newest audio
        VisualFeed::Snapshot latest;
        int transport = -1;
        if (feed.readSnapshot (feed.getSnapshotsWritten() - 1, latest) && (latest.flags & VisualFeed::flagHasTransport) != 0)
            transport = (latest.flags & VisualFeed::flagPlaying) != 0 ? 1 : 0;

        PlaybackPacer::Input in;
        in.nowMs = now;
        in.produced = produced;
        in.sampleRate = sr;
        in.discCount = feed.getDiscontinuityCount();
        in.discPos = feed.getDiscontinuityPos();
        in.discMs = feed.getDiscontinuityMs();
        in.transport = transport;
        in.blockSize = feed.getBlockSize();
        in.maxBacklog = juce::jmin ((juce::int64) (1.5 * sr), VisualFeed::maxReadableBacklog (maxWindow));
        double p = pacer.update (in);

        // REAPER: the exact audible position, mapped onto the rendered stream
        double audibleSec = 0.0;
        if (proc.getReaperBridge().getAudiblePlayPosition (audibleSec))
        {
            double mapped = 0.0;
            if (mapTimelineToFeed (feed, audibleSec * sr, p, produced - in.maxBacklog, mapped))
            {
                pacer.syncTo (mapped, produced, sr);
                p = pacer.getPosition();
                frame.reaperLocked = true;
            }
        }
        pos = (juce::int64) std::floor (p);
    }

    // band / meter state at the displayed position
    VisualFeed::Snapshot s;
    if (feed.findSnapshotAtOrBefore (pos, s) >= 0)
    {
        frame.dyn = s.dyn;
        frame.det = s.det;
    }

    // output peak of everything that became audible since the last frame
    frame.peak[0] = frame.peak[1] = 0.0f;
    if (lastPos >= 0 && pos > lastPos)
    {
        const auto oldest = feed.getOldestReadableSnapshot();
        for (auto idx = feed.getSnapshotsWritten() - 1; idx >= oldest; --idx)
        {
            if (! feed.readSnapshot (idx, s))
                continue;
            if (s.endPos <= lastPos)
                break;
            if (s.endPos > pos)
                continue;
            frame.peak[0] = juce::jmax (frame.peak[0], s.peak[0]);
            frame.peak[1] = juce::jmax (frame.peak[1], s.peak[1]);
        }
    }
    lastPos = pos;
    frame.pos = pos;
    return frame;
}

} // namespace tmdeq
