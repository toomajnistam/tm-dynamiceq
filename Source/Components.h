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
class ParamControl : public juce::Component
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

/** Band selector pills 1..4. Selection is UI state, enabled state is read from apvts. */
class BandPills : public juce::Component
{
public:
    explicit BandPills (juce::AudioProcessorValueTreeState& s);
    void setSelected (int b) { selected = b; repaint(); }
    std::function<void (int)> onSelect;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::AudioProcessorValueTreeState& apvts;
    int selected = 0;
    juce::Rectangle<float> pill (int i) const;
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
    void setLevels (float linL, float linR);
    void paint (juce::Graphics&) override;
    static float dbToPos (float db);

private:
    float levelDb[2] { -100.0f, -100.0f };
    float holdDb[2] { -100.0f, -100.0f };
    int holdFrames[2] { 0, 0 };
};

} // namespace tmdeq
