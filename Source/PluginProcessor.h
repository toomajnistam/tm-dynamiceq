#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "VisualFeed.h"
#include "ReaperHost.h"

#include <array>
#include <atomic>
#include <vector>

/**
    TM Dynamic EQ: dynamic EQ with up to 8 bands (added / removed in the UI), zero latency.
    DSP is a 1:1 port of TM_DynamicEQ.jsfx v0.3.1 (@sample section), run in double precision
    like EEL2, with parameter smoothing added for Freq / Gain / Q / Output gain.
*/
class TMDynamicEQAudioProcessor : public juce::AudioProcessor
{
public:
    TMDynamicEQAudioProcessor();
    ~TMDynamicEQAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override;
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //============================================================================== UI feeds
    juce::UndoManager undoManager;            // must be declared before apvts
    juce::AudioProcessorValueTreeState apvts;

    /** Latest dynamic gain per band in dB (negative = cut), as of the last rendered block.
        (The editor uses the time-aligned feed below instead; kept for tests / diagnostics.) */
    std::array<std::atomic<float>, tmdeq::numBands> dynGainDb;
    /** Latest detector (sidechain envelope) level per band in dBFS. */
    std::array<std::atomic<float>, tmdeq::numBands> detLevelDb;

    /** Sample-position tagged analyzer + meter data for playback-aligned visuals. */
    tmdeq::VisualFeed& getVisualFeed() noexcept { return visualFeed; }
    /** REAPER audible-position bridge (VST3 in REAPER only). Message thread. */
    const tmdeq::ReaperHostBridge& getReaperBridge() const noexcept { return reaperBridge; }
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &reaperBridge; }

    double getSampleRateForUi() const { return uiSampleRate.load(); }

    /** Band selected in the editor (kept here so it survives editor close/reopen). */
    std::atomic<int> uiSelectedBand { 0 };
    /** Last editor size (logical pixels), saved with the state as "uiWidth"/"uiHeight"
        (not parameters). 0 = never set: the editor opens at its default (70 %) size. */
    std::atomic<int> uiWidth { 0 }, uiHeight { 0 };

    //============================================================================== bands (message thread)
    bool isBandUsed (int band) const;
    int getNumUsedBands() const;
    /** A frequency (Hz) in the widest free gap between the used bands (log scale). */
    float findFreeFrequency() const;
    /** Activates the first free slot as a fresh band at freq / gain (one undo step).
        Returns the band index, or -1 when all slots are used. */
    int addBand (float freqHz, float gainDb = 0.0f);
    /** Deactivates a band (one undo step). */
    void removeBand (int band);

private:
    struct BandParams
    {
        std::atomic<float>* used = nullptr;
        std::atomic<float>* enable = nullptr;
        std::atomic<float>* type = nullptr;
        std::atomic<float>* freq = nullptr;
        std::atomic<float>* gain = nullptr;
        std::atomic<float>* q = nullptr;
        std::atomic<float>* threshold = nullptr;
        std::atomic<float>* ratio = nullptr;
        std::atomic<float>* attack = nullptr;
        std::atomic<float>* release = nullptr;
        std::atomic<float>* range = nullptr;
        std::atomic<float>* mode = nullptr;
    };

    struct BandState
    {
        double ic1L = 0, ic2L = 0, ic1R = 0, ic2R = 0; // EQ SVF state
        double d1 = 0, d2 = 0;                         // detector SVF state
        double env = 0;                                // envelope follower
        double lastFreq = -1.0, g = 0.0;               // cached tan() prewarp
    };

    std::array<BandParams, tmdeq::numBands> params;
    std::array<BandState, tmdeq::numBands> state;
    std::array<bool, tmdeq::numBands> wasActive {}; // audio thread: band was processed last block
    std::atomic<float>* outGainParam = nullptr;
    std::atomic<float>* analyzerParam = nullptr;

    std::array<juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative>, tmdeq::numBands> freqSm, qSm;
    std::array<juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear>, tmdeq::numBands> gainSm;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> outSm;

    double sampleRate = 44100.0;
    std::atomic<double> uiSampleRate { 44100.0 };

    // audio -> UI visual feed (lock-free), see VisualFeed.h
    static constexpr int visualChunk = 256;
    tmdeq::VisualFeed visualFeed;
    tmdeq::ReaperHostBridge reaperBridge;
    juce::int64 feedPos = 0;                     // audio thread: absolute position of the next sample
    int chunkCount = 0, chunkFlags = 0;
    float chunkPeak[2] {};
    double chunkProj = -1.0;
    std::array<double, tmdeq::numBands> dynNow {}; // current dynamic gain per band (dB)
    std::array<bool, tmdeq::numBands> bandOn {};
    bool lastPlaying = false;
    double expectedProj = -1.0;
    std::atomic<bool> needsResync { true };
    void emitChunk();
    void setParamFromUi (const juce::String& id, float value);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TMDynamicEQAudioProcessor)
};
