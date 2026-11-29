#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace tmdeq
{
/**
    Optional REAPER integration (VST3 only). REAPER hands VST3 plug-ins an
    IReaperHostApplication interface; through it we ask for the project's *audible*
    play position (GetPlayPositionEx, latency compensated = what you hear), which lets the
    UI line the visuals up with playback exactly even with anticipative FX processing.

    In any other host / format nothing is found and the UI falls back to wall-clock pacing.
    All query functions are for the message thread only.
*/
class ReaperHostBridge : public juce::VST3ClientExtensions
{
public:
    ReaperHostBridge() = default;
    ~ReaperHostBridge() override;

    void setIHostApplication (Steinberg::FUnknown*) override;

    bool isAvailable() const noexcept { return getPlayPositionEx != nullptr && getPlayStateEx != nullptr; }

    /** Audible play position of this plug-in's project in seconds, if REAPER is playing
        (or recording). False when not in REAPER, stopped or paused. */
    bool getAudiblePlayPosition (double& seconds) const;

private:
    void* hostApp = nullptr; // IReaperHostApplication*, one reference held
    double (*getPlayPositionEx) (void* project) = nullptr;
    int (*getPlayStateEx) (void* project) = nullptr;

    void* getProject() const;

    JUCE_DECLARE_NON_COPYABLE (ReaperHostBridge)
};
} // namespace tmdeq
