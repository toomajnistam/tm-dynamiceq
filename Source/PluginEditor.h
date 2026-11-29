#pragma once

#include "PluginProcessor.h"
#include "LookAndFeel.h"
#include "Components.h"
#include "ResponseDisplay.h"

namespace tmdeq
{
/** Everything in the editor, designed at 1100 x 620 and scaled as one by the editor.
    The view can be given a larger size than the design (in design units) when the host window's
    aspect ratio differs: the graph and panels then absorb the extra space, nothing is clipped. */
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
    VisualTimeline& getTimeline() { return timeline; }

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

    VisualTimeline timeline; // playback-aligned view of the audio feed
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
    int contentX = 0; // left edge of the bottom panel's (centred) controls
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
    void tick() { lastTickMs = juce::Time::getMillisecondCounterHiRes(); view.tick(); }
    tmdeq::MainView& getView() { return view; }

    static constexpr int designW = tmdeq::MainView::designW, designH = tmdeq::MainView::designH;
    static constexpr int defaultW = 770, defaultH = 434;  // 70 % of the design size
    static constexpr int minW = 550, minH = 310;          // 50 %
    static constexpr int maxW = 2200, maxH = 1240;        // 200 %

    /** How the 1100 x 620 design is fitted into an editor of w x h (any aspect ratio). */
    struct Layout { float scale = 1.0f; int viewW = designW, viewH = designH; float offsetX = 0, offsetY = 0; };
    static Layout computeLayout (int w, int h);
    static juce::Point<int> getInitialSize (const TMDynamicEQAudioProcessor&);

private:
    // Frames are driven by the display's vblank (smooth, ~60 Hz; throttled on faster screens).
    // The 60 Hz timer only takes over when no vblank arrives (e.g. a hidden / unsupported window).
    void timerCallback() override;
    void onVBlank();

    TMDynamicEQAudioProcessor& proc;
    bool rememberSize = false;  // set once the initial size is applied
    static constexpr int cornerSize = 18;
    juce::ComponentBoundsConstrainer cornerConstrainer;   // corner drag: fixed aspect ratio
    std::unique_ptr<juce::ResizableCornerComponent> corner;
    TMLookAndFeel lnf;          // declared before view: destroyed after it
    tmdeq::MainView view;
    double lastTickMs = 0.0, lastVBlankMs = 0.0;
    juce::VBlankAttachment vblank { this, [this] { onVBlank(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TMDynamicEQAudioProcessorEditor)
};
