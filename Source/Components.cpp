#include "Components.h"

namespace tmdeq
{
//============================================================================== Knob
Knob::Knob (const juce::String& n, juce::Colour colour, bool bipolar) : name (n)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                juce::MathConstants<float>::pi * 2.75f, true);
    slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
    slider.setMouseDragSensitivity (220);
    slider.getProperties().set ("bipolar", bipolar);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
}

void Knob::attach (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramID)
{
    attachment.reset(); // detach from the previous band first
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramID, slider);

    // double-click resets to this parameter's default (and nothing else)
    if (auto* p = apvts.getParameter (paramID))
        slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));

    repaint();
}

void Knob::resized()
{
    const int s = juce::jmin (getWidth(), 68);
    slider.setBounds ((getWidth() - s) / 2, 0, s, s);
}

void Knob::paint (juce::Graphics& g)
{
    const int top = slider.getBottom() + 2;
    g.setColour (theme::text.withAlpha (0.92f));
    g.setFont (fonts::get (11.5f, 2, 0.06f));
    g.drawText (name, 0, top, getWidth(), 15, juce::Justification::centred);

    g.setColour (theme::textDim);
    g.setFont (fonts::get (11.0f, 1));
    g.drawText (slider.getTextFromValue (slider.getValue()), 0, top + 15, getWidth(), 14,
                juce::Justification::centred);
}

//============================================================================== ParamControl
void ParamControl::attach (juce::RangedAudioParameter* p, juce::UndoManager* um)
{
    attachment.reset();
    if (p == nullptr)
        return;

    attachment = std::make_unique<juce::ParameterAttachment> (
        *p, [this] (float v) { index = juce::roundToInt (v); repaint(); }, um);
    attachment->sendInitialUpdate();
}

void ParamControl::setIndexFromUser (int newIndex)
{
    if (attachment != nullptr)
        attachment->setValueAsCompleteGesture ((float) newIndex);
}

//============================================================================== SegmentedControl
SegmentedControl::SegmentedControl (juce::StringArray i) : items (std::move (i)) {}

void SegmentedControl::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float rad = r.getHeight() * 0.5f;
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r, rad);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (r, rad, 1.0f);

    const float w = r.getWidth() / (float) items.size();
    for (int i = 0; i < items.size(); ++i)
    {
        auto seg = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (3.0f);
        const bool on = i == index;
        if (on)
        {
            juce::ColourGradient grad (juce::Colour (0xff3c424d), seg.getX(), seg.getY(),
                                       juce::Colour (0xff2a2e36), seg.getX(), seg.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (seg, seg.getHeight() * 0.5f);
            g.setColour (accent.withAlpha (0.55f));
            g.drawRoundedRectangle (seg.reduced (0.5f), seg.getHeight() * 0.5f, 1.0f);
        }
        g.setColour (on ? theme::text : theme::textDim);
        g.setFont (fonts::get (13.0f, on ? 2 : 1));
        g.drawText (items[i], seg, juce::Justification::centred);
    }
}

void SegmentedControl::mouseDown (const juce::MouseEvent& e)
{
    const int i = juce::jlimit (0, items.size() - 1, (int) ((float) e.x / (float) getWidth() * (float) items.size()));
    if (i != index)
        setIndexFromUser (i);
}

//============================================================================== ToggleSwitch
void ToggleSwitch::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float rad = r.getHeight() * 0.5f;
    const bool on = index != 0;

    g.setColour (on ? accent.withAlpha (0.35f) : juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (r, rad);
    g.setColour (on ? accent.withAlpha (0.7f) : juce::Colours::white.withAlpha (0.1f));
    g.drawRoundedRectangle (r, rad, 1.0f);

    const float d = r.getHeight() - 6.0f;
    const float cx = on ? r.getRight() - 3.0f - d * 0.5f : r.getX() + 3.0f + d * 0.5f;
    const auto knob = juce::Rectangle<float> (d, d).withCentre ({ cx, r.getCentreY() });
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillEllipse (knob.translated (0.0f, 1.5f));
    g.setColour (on ? accent : juce::Colour (0xffb8bec9));
    g.fillEllipse (knob);
}

void ToggleSwitch::mouseDown (const juce::MouseEvent&)
{
    setIndexFromUser (index != 0 ? 0 : 1);
}

//============================================================================== PowerButton
void PowerButton::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.5f);
    const bool on = index != 0;
    const auto c = on ? accent : theme::textFaint;

    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (r);
    g.setColour (c.withAlpha (on ? 0.8f : 0.5f));
    g.drawEllipse (r.reduced (0.5f), 1.0f);

    const auto ctr = r.getCentre();
    const float ir = r.getWidth() * 0.24f;
    juce::Path p;
    p.addCentredArc (ctr.x, ctr.y, ir, ir, 0.0f, 0.65f, juce::MathConstants<float>::twoPi - 0.65f, true);
    p.startNewSubPath (ctr.x, ctr.y - ir - 2.0f);
    p.lineTo (ctr.x, ctr.y - 1.0f);
    if (on)
    {
        g.setColour (c.withAlpha (0.25f));
        g.strokePath (p, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void PowerButton::mouseDown (const juce::MouseEvent&)
{
    setIndexFromUser (index != 0 ? 0 : 1);
}

//============================================================================== BandPills
BandPills::BandPills (juce::AudioProcessorValueTreeState& s) : apvts (s) {}

juce::Rectangle<float> BandPills::pill (int i) const
{
    const auto r = getLocalBounds().toFloat().reduced (3.0f);
    const float w = r.getWidth() / (float) numBands;
    return juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (2.0f, 0.0f);
}

void BandPills::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);

    for (int i = 0; i < numBands; ++i)
    {
        const auto p = pill (i);
        const bool sel = i == selected;
        const bool enabled = apvts.getRawParameterValue (bandParamID (i, pid::enable))->load() > 0.5f;
        const auto c = theme::band (i);

        if (sel)
        {
            g.setColour (c.withAlpha (0.25f));
            g.fillRoundedRectangle (p.expanded (2.0f), p.getHeight() * 0.5f + 2.0f);
            g.setColour (enabled ? c : c.withSaturation (0.25f).darker (0.4f));
            g.fillRoundedRectangle (p, p.getHeight() * 0.5f);
        }
        else
        {
            g.setColour (juce::Colour (0xff2b2f37));
            g.fillRoundedRectangle (p, p.getHeight() * 0.5f);
            g.setColour (c.withAlpha (enabled ? 0.5f : 0.15f));
            g.drawRoundedRectangle (p.reduced (0.5f), p.getHeight() * 0.5f, 1.0f);
        }

        g.setColour (sel ? juce::Colour (0xff15171c) : (enabled ? theme::text : theme::textFaint));
        g.setFont (fonts::get (13.0f, 2));
        g.drawText (juce::String (i + 1), p, juce::Justification::centred);
    }
}

void BandPills::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < numBands; ++i)
        if (pill (i).expanded (2.0f).contains (e.position))
        {
            if (onSelect)
                onSelect (i);
            return;
        }
}

//============================================================================== SlimMeter
void SlimMeter::setValue (float v, float m)
{
    v = juce::jlimit (0.0f, 1.0f, v);
    if (std::abs (v - value) > 0.001f || std::abs (m - marker) > 0.001f)
    {
        value = v;
        marker = m;
        repaint();
    }
}

void SlimMeter::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f);

    if (value > 0.0f)
    {
        auto bar = r.reduced (1.5f);
        bar = bar.removeFromBottom (bar.getHeight() * value);
        juce::ColourGradient grad (colour, bar.getX(), r.getBottom(), colour.brighter (0.3f), bar.getX(), r.getY(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bar, 1.5f);
    }

    if (marker >= 0.0f)
    {
        const float y = r.getBottom() - 1.5f - (r.getHeight() - 3.0f) * juce::jlimit (0.0f, 1.0f, marker);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillRect (r.getX() - 1.0f, y - 0.75f, r.getWidth() + 2.0f, 1.5f);
    }
}

//============================================================================== IconButton
void IconButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    if (highlighted || down)
    {
        g.setColour (juce::Colours::white.withAlpha (down ? 0.10f : 0.06f));
        g.fillRoundedRectangle (r, 7.0f);
    }

    const float alpha = isEnabled() ? (highlighted ? 1.0f : 0.8f) : 0.25f;
    g.setColour (theme::text.withAlpha (alpha));

    // curved arrow (undo: tip on the left, redo: mirrored)
    const auto c = r.getCentre();
    const float s = r.getHeight() * 0.2f;
    const float d = redo ? -1.0f : 1.0f;
    auto pt = [&] (float x, float y) { return juce::Point<float> (c.x + d * x * s, c.y + y * s); };

    juce::Path p;
    p.startNewSubPath (pt (-1.6f, -0.7f));
    p.lineTo (pt (0.3f, -0.7f));
    p.cubicTo (pt (1.63f, -0.7f), pt (1.63f, 1.3f), pt (0.3f, 1.3f));
    p.lineTo (pt (-0.8f, 1.3f));
    g.strokePath (p, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path head;
    head.startNewSubPath (pt (-0.8f, -1.5f));
    head.lineTo (pt (-1.6f, -0.7f));
    head.lineTo (pt (-0.8f, 0.1f));
    g.strokePath (head, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//============================================================================== StereoMeter
float StereoMeter::dbToPos (float db)
{
    return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f); // -60..+6 dB
}

void StereoMeter::setLevels (float linL, float linR)
{
    const float in[2] { linL, linR };
    for (int c = 0; c < 2; ++c)
    {
        const float db = juce::Decibels::gainToDecibels (in[c], -100.0f);
        levelDb[c] = juce::jmax (db, levelDb[c] - 1.6f); // ~48 dB/s fall at 30 fps
        if (db >= holdDb[c]) { holdDb[c] = db; holdFrames[c] = 45; }
        else if (--holdFrames[c] <= 0) holdDb[c] = juce::jmax (levelDb[c], holdDb[c] - 1.0f);
    }
    repaint();
}

void StereoMeter::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float gap = 4.0f;
    const float w = (r.getWidth() - gap) * 0.5f;

    for (int c = 0; c < 2; ++c)
    {
        const auto bar = juce::Rectangle<float> (r.getX() + (float) c * (w + gap), r.getY(), w, r.getHeight());
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (bar.reduced (0.5f), 2.0f, 1.0f);

        const float pos = dbToPos (levelDb[c]);
        if (pos > 0.0f)
        {
            auto fill = bar.reduced (1.5f);
            fill = fill.removeFromBottom (fill.getHeight() * pos);
            juce::ColourGradient grad (theme::teal.withAlpha (0.85f), 0.0f, bar.getBottom(),
                                       theme::teal, 0.0f, bar.getY(), false);
            grad.addColour (dbToPos (-6.0f), theme::teal);
            grad.addColour (dbToPos (0.0f), theme::amber);
            grad.addColour (1.0, juce::Colour (0xffff5a5f));
            g.setGradientFill (grad);
            g.fillRoundedRectangle (fill, 1.5f);
        }

        if (holdDb[c] > -60.0f)
        {
            const float y = bar.getBottom() - 1.5f - (bar.getHeight() - 3.0f) * dbToPos (holdDb[c]);
            g.setColour (holdDb[c] > 0.0f ? juce::Colour (0xffff5a5f) : juce::Colours::white.withAlpha (0.8f));
            g.fillRect (bar.getX() + 1.5f, y - 0.75f, w - 3.0f, 1.5f);
        }
    }

    // 0 dB tick
    const float y0 = r.getBottom() - 1.5f - (r.getHeight() - 3.0f) * dbToPos (0.0f);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.fillRect (r.getX(), y0 - 0.5f, r.getWidth(), 1.0f);
}

} // namespace tmdeq
