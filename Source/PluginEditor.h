#pragma once

#include "PluginProcessor.h"
#include "LookAndFeel.h"
#include "Components.h"
#include "ResponseDisplay.h"

namespace tmdeq
{
/** Everything in the editor, laid out at the design size (1100 x 620) and scaled as one. */
class MainView : public juce::Component
{
public:
    static constexpr int designW = 1100, designH = 620;

    explicit MainView (TMDynamicEQAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();
    void selectBand (int b);
    ResponseDisplay& getDisplay() { return display; }

private:
    void addBandFromUi();
    void removeSelectedBand();
    void selectFallbackBand();
    void layoutBandRow();
    void updateBandControlsEnabled();

    TMDynamicEQAudioProcessor& proc;
    juce::AudioProcessorValueTreeState& apvts;
    int band = 0;
    int lastMode = -1;

    ResponseDisplay display;
    IconButton undoButton { false }, redoButton { true };
    SegmentedControl analyzerSeg { { "Off", "Post", "Pre" } };

    BandPills pills;
    PowerButton power;
    RemoveButton removeButton;
    SegmentedControl typeSeg { { "Bell", "Low Shelf", "High Shelf" } };
    ToggleSwitch modeSwitch;

    enum KnobIndex { kFreq, kGain, kQ, kThr, kRatio, kAtt, kRel, kRange, numKnobs };
    std::array<std::unique_ptr<Knob>, numKnobs> knobs;
    SlimMeter inMeter { theme::teal }, grMeter { theme::amber };

    juce::Slider outFader;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outAttachment;
    StereoMeter outMeter;

    juce::Rectangle<int> bottomPanel, outPanel;
    bool controlsEnabled = true;
    juce::TooltipWindow tooltipWindow { this, 700 };
};
} // namespace tmdeq

class TMDynamicEQAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TMDynamicEQAudioProcessorEditor (TMDynamicEQAudioProcessor&);
    ~TMDynamicEQAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** One UI frame (meters, analyzer, repaint). Public so the snapshot tool can drive it. */
    void tick() { view.tick(); }
    tmdeq::MainView& getView() { return view; }

private:
    void timerCallback() override { tick(); }

    TMLookAndFeel lnf;          // declared before view: destroyed after it
    tmdeq::MainView view;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TMDynamicEQAudioProcessorEditor)
};
