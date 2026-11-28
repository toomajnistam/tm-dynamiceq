#include "LookAndFeel.h"
#include "BinaryData.h"

namespace tmdeq::theme
{
void drawGlassPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius)
{
    // soft drop shadow
    for (int i = 3; i > 0; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.10f));
        g.fillRoundedRectangle (r.translated (0.0f, (float) i).expanded ((float) i * 0.5f), radius + (float) i);
    }

    juce::ColourGradient fill (juce::Colour (0xff1c2028), r.getX(), r.getY(),
                               juce::Colour (0xff14161b), r.getX(), r.getBottom(), false);
    g.setGradientFill (fill);
    g.fillRoundedRectangle (r, radius);

    // glassy top sheen
    juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.045f), r.getX(), r.getY(),
                                juce::Colours::white.withAlpha (0.0f), r.getX(), r.getY() + juce::jmin (80.0f, r.getHeight() * 0.5f), false);
    g.setGradientFill (sheen);
    g.fillRoundedRectangle (r, radius);

    g.setColour (juce::Colours::white.withAlpha (0.075f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}
} // namespace tmdeq::theme

namespace tmdeq::fonts
{
namespace
{
    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }

    juce::Typeface::Ptr typeface (int weight)
    {
        static juce::Typeface::Ptr light   = load (BinaryData::InterLight_otf,   BinaryData::InterLight_otfSize);
        static juce::Typeface::Ptr regular = load (BinaryData::InterRegular_otf, BinaryData::InterRegular_otfSize);
        static juce::Typeface::Ptr medium  = load (BinaryData::InterMedium_otf,  BinaryData::InterMedium_otfSize);
        return weight <= 0 ? light : (weight == 1 ? regular : medium);
    }
}

juce::Font get (float height, int weight, float kerning)
{
    return juce::Font (juce::FontOptions (typeface (weight)).withHeight (height).withKerningFactor (kerning));
}
} // namespace tmdeq::fonts

using namespace tmdeq;

TMLookAndFeel::TMLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, theme::background);
    setColour (juce::Slider::rotarySliderFillColourId, theme::teal);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextButton::buttonColourId, juce::Colour (0xff23262e));
    setColour (juce::TextButton::textColourOffId, theme::text);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1a1d23));
}

juce::Typeface::Ptr TMLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return fonts::get (f.getHeight(), f.isBold() ? 2 : 1).getTypefacePtr();
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void TMLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                      float pos, float startAngle, float endAngle, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float outerR = size * 0.5f - 3.0f;
    const float arcR = outerR - 1.5f;
    const float bodyR = outerR - 8.5f;
    const auto colour = s.findColour (juce::Slider::rotarySliderFillColourId);
    const bool enabled = s.isEnabled();

    // track
    {
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // value arc (bipolar knobs start at 12 o'clock)
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
    if (std::abs (angle - from) > 0.001f)
    {
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        const auto c = enabled ? colour : colour.withSaturation (0.0f).withAlpha (0.4f);
        g.setColour (c.withAlpha (0.18f));
        g.strokePath (arc, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c);
        g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // body shadow
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f + 4.0f, bodyR * 2.0f + 4.0f).withCentre (centre.translated (0.0f, 2.5f)));

    // body
    const auto body = juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre);
    juce::ColourGradient grad (juce::Colour (0xff3a3f49), centre.x, body.getY(),
                               juce::Colour (0xff1b1e24), centre.x, body.getBottom(), false);
    g.setGradientFill (grad);
    g.fillEllipse (body);

    juce::ColourGradient rim (juce::Colours::white.withAlpha (0.16f), centre.x, body.getY(),
                              juce::Colours::white.withAlpha (0.02f), centre.x, body.getBottom(), false);
    g.setGradientFill (rim);
    g.drawEllipse (body.reduced (0.5f), 1.0f);

    // pointer
    const auto p1 = centre.getPointOnCircumference (bodyR * 0.35f, angle);
    const auto p2 = centre.getPointOnCircumference (bodyR * 0.82f, angle);
    g.setColour (juce::Colours::white.withAlpha (enabled ? 0.92f : 0.4f));
    g.drawLine ({ p1, p2 }, 2.2f);
}

void TMLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                      float sliderPos, float minSliderPos, float maxSliderPos,
                                      juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style != juce::Slider::LinearVertical)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, s);
        return;
    }

    const auto r = juce::Rectangle<int> (x, y, width, height).toFloat();
    const float cx = r.getCentreX();

    // groove
    const auto groove = juce::Rectangle<float> (cx - 2.0f, r.getY(), 4.0f, r.getHeight());
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (groove, 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (groove.expanded (0.5f), 2.5f, 1.0f);

    // thumb
    const float tw = juce::jmin (r.getWidth() - 2.0f, 34.0f), th = 24.0f;
    const auto thumb = juce::Rectangle<float> (tw, th).withCentre ({ cx, sliderPos });
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (thumb.translated (0.0f, 2.5f), 5.0f);
    juce::ColourGradient grad (juce::Colour (0xff4a505b), cx, thumb.getY(),
                               juce::Colour (0xff23262d), cx, thumb.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (thumb, 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.drawRoundedRectangle (thumb.reduced (0.5f), 5.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.9f));
    g.fillRect (juce::Rectangle<float> (tw - 12.0f, 1.6f).withCentre (thumb.getCentre()));
}
