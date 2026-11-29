#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "LookAndFeel.h"

namespace tmdeq
{
/** Rotary knob with name + value readout underneath. Re-attachable to another parameter. */
class Knob : public juce::Component
{
public:
    Knob (const juce::String& name, juce::Colour colour, bool bipolar = false);
    void attach (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramID);
    void resized() override;
    void paint (juce::Graphics&) override;

    juce::Slider slider;

private:
    juce::String name;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/** Base for small custom controls bound to one (choice/bool) parameter. */
class ParamControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    void attach (juce::RangedAudioParameter* p, juce::UndoManager* um);
    int getIndex() const { return index; }
    void setAccent (juce::Colour c) { accent = c; repaint(); }

protected:
    void setIndexFromUser (int newIndex);
    int index = 0;
    juce::Colour accent { theme::teal };

private:
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

/** Segmented control: Bell | Low Shelf | High Shelf  (or Off | Post | Pre) */
class SegmentedControl : public ParamControl
{
public:
    explicit SegmentedControl (juce::StringArray items);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::StringArray items;
};

/** Pill toggle switch (Cut / Boost). */
class ToggleSwitch : public ParamControl
{
public:
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
};

/** Round power button (band enable). */
class PowerButton : public ParamControl
{
public:
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
};

/** Band selector: one numbered pill per used band, then a "+" pill that adds a band.
    Selection is UI state; used / enabled state is read from apvts. */
class BandPills : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit BandPills (juce::AudioProcessorValueTreeState& s);
    void setSelected (int b) { selected = b; repaint(); }
    std::function<void (int)> onSelect;
    std::function<void()> onAdd;

    /** Width needed for the current set of used bands (+ the add pill if a slot is free). */
    int getIdealWidth() const;
    /** Re-reads which bands are used; returns true when that changed. */
    bool refreshUsed();

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static constexpr int pillW = 26, pad = 3;

private:
    juce::AudioProcessorValueTreeState& apvts;
    int selected = 0;
    int hover = -2; // band index, -1 = add pill, -2 = none
    juce::Array<int> used;
    bool canAdd() const { return used.size() < numBands; }
    juce::Rectangle<float> pill (int slot) const; // slot = position in the row
};

/** Small round "x" button (remove the selected band). */
class RemoveButton : public juce::Button
{
public:
    RemoveButton() : juce::Button ("Remove band") {}
    void setAccent (juce::Colour c) { accent = c; repaint(); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::Colour accent { theme::teal };
};

/** Slim vertical bar meter: value 0..1 with optional marker line (0..1, <0 = none). */
class SlimMeter : public juce::Component
{
public:
    explicit SlimMeter (juce::Colour c) : colour (c) {}
    void setValue (float v, float markerPos = -1.0f);
    void setColour (juce::Colour c) { colour = c; }
    void paint (juce::Graphics&) override;

private:
    juce::Colour colour;
    float value = 0.0f, marker = -1.0f;
};

/** Undo / redo icon button. */
class IconButton : public juce::Button
{
public:
    explicit IconButton (bool isRedo) : juce::Button (isRedo ? "Redo" : "Undo"), redo (isRedo) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool redo;
};

/** Stereo peak meter (-60..+6 dB) for the output section. */
class StereoMeter : public juce::Component
{
public:
    /** Peak levels (linear) since the last call, dtSec = time since the last call. */
    void setLevels (float linL, float linR, double dtSec);
    void paint (juce::Graphics&) override;
    static float dbToPos (float db);

    static constexpr float fallDbPerSec = 48.0f, holdSeconds = 1.5f, holdFallDbPerSec = 30.0f;

private:
    float levelDb[2] { -100.0f, -100.0f };
    float holdDb[2] { -100.0f, -100.0f };
    float holdLeft[2] { 0.0f, 0.0f };
};

} // namespace tmdeq
