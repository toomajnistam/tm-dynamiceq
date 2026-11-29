#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Parameters.h"

namespace tmdeq::theme
{
    inline const juce::Colour background   { 0xff111318 };
    inline const juce::Colour backgroundLo { 0xff0b0c10 };
    inline const juce::Colour panelFill    { 0xff191c23 };
    inline const juce::Colour plotFill     { 0xff0d0f13 };
    inline const juce::Colour text         { 0xffd8dde6 };
    inline const juce::Colour textDim      { 0xff8a919e };
    inline const juce::Colour textFaint    { 0xff5a606b };
    inline const juce::Colour grid         { 0x14ffffff };
    inline const juce::Colour gridStrong   { 0x26ffffff };
    inline const juce::Colour teal         { 0xff5fd3bc };
    inline const juce::Colour amber        { 0xffffb547 };
    inline const juce::Colour staticCurve  { 0xfff4f6fa };

    inline const juce::Colour bandColours[numBands] = {
        juce::Colour (0xffff5a5f), // coral
        juce::Colour (0xffffb547), // amber
        juce::Colour (0xff6ee7b7), // mint
        juce::Colour (0xff4c8dff), // blue
        juce::Colour (0xffa78bfa), // violet
        juce::Colour (0xfff472b6), // pink
        juce::Colour (0xff22d3ee), // cyan
        juce::Colour (0xffa3e635), // lime
    };

    inline juce::Colour band (int b) { return bandColours[juce::jlimit (0, numBands - 1, b)]; }

    /** Rounded "glass" panel used for the main sections. */
    void drawGlassPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius = 14.0f);
}

/** Embedded Inter fonts (OFL). weight: 0 = Light, 1 = Regular, 2 = Medium. */
namespace tmdeq::fonts
{
    juce::Font get (float height, int weight = 1, float kerning = 0.0f);
}

class TMLookAndFeel : public juce::LookAndFeel_V4
{
public:
    TMLookAndFeel();

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider&) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;

    int getSliderThumbRadius (juce::Slider&) override { return 12; }
};
