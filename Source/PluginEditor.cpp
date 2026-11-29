#include "PluginEditor.h"

namespace tmdeq
{
namespace
{
    struct KnobSpec { const char* name; const char* id; juce::uint32 colour; bool bipolar; };
    constexpr KnobSpec knobSpecs[] = {
        { "FREQ",      pid::freq,      0xffff5a5f, false },
        { "GAIN",      pid::gain,      0xffffb547, true  },
        { "Q",         pid::q,         0xff6ee7b7, false },
        { "THRESHOLD", pid::threshold, 0xff5fd3bc, false },
        { "RATIO",     pid::ratio,     0xfff59e5b, false },
        { "ATTACK",    pid::attack,    0xffe8cfa0, false },
        { "RELEASE",   pid::release,   0xff7cc4ff, false },
        { "RANGE",     pid::range,     0xff4c8dff, false },
    };

    // bottom panel layout (relative to the panel)
    constexpr int row1Y = 14, rowH = 30, row2Y = 58, knobW = 104, knobH = 98;
    constexpr int knobX[] = { 34, 138, 242, 372, 512, 616, 720, 824 };
    // band row: pills (up to 8 + "+") | power | remove, then TYPE at typeX
    constexpr int typeX = 470, typeW = 280;
    constexpr int dividerX = 358, inMeterX = 478, grMeterX = 490, meterW = 7;
}

MainView::MainView (TMDynamicEQAudioProcessor& p)
    : proc (p), apvts (p.apvts), timeline (p), display (p), pills (p.apvts)
{
    addAndMakeVisible (display);
    display.onBandSelected = [this] (int b) { selectBand (b); };

    addAndMakeVisible (undoButton);
    addAndMakeVisible (redoButton);
    undoButton.setTooltip ("Undo");
    redoButton.setTooltip ("Redo");
    undoButton.onClick = [this] { proc.undoManager.undo(); };
    redoButton.onClick = [this] { proc.undoManager.redo(); };

    addAndMakeVisible (analyzerSeg);
    analyzerSeg.setAccent (theme::teal);
    analyzerSeg.attach (apvts.getParameter (pid::analyzer), &proc.undoManager);

    display.onBandAdded = [this] (int b) { selectBand (b); };
    display.onBandRemoved = [this] (int) { selectFallbackBand(); };

    addAndMakeVisible (pills);
    pills.onSelect = [this] (int b) { selectBand (b); };
    pills.onAdd = [this] { addBandFromUi(); };
    addAndMakeVisible (power);
    power.setTooltip ("Bypass band");
    addAndMakeVisible (removeButton);
    removeButton.setTooltip ("Remove band");
    removeButton.onClick = [this] { removeSelectedBand(); };
    addAndMakeVisible (typeSeg);
    addAndMakeVisible (modeSwitch);

    for (int i = 0; i < numKnobs; ++i)
    {
        const auto& s = knobSpecs[i];
        knobs[(size_t) i] = std::make_unique<Knob> (s.name, juce::Colour (s.colour), s.bipolar);
        addAndMakeVisible (*knobs[(size_t) i]);
    }
    addAndMakeVisible (inMeter);
    addAndMakeVisible (grMeter);

    outFader.setSliderStyle (juce::Slider::LinearVertical);
    outFader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible (outFader);
    outAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, pid::outGain, outFader);
    outFader.setDoubleClickReturnValue (true, 0.0);
    outFader.onValueChange = [this] { repaint (outPanel); };
    addAndMakeVisible (outMeter);

    setSize (designW, designH); // after all children exist (triggers resized())
    selectBand (proc.uiSelectedBand.load());
    if (! proc.isBandUsed (band))
        selectFallbackBand();
}

void MainView::addBandFromUi()
{
    const int nb = proc.addBand (proc.findFreeFrequency(), 0.0f);
    if (nb >= 0)
    {
        pills.refreshUsed();
        layoutBandRow();
        selectBand (nb);
    }
}

void MainView::removeSelectedBand()
{
    proc.removeBand (band);
    selectFallbackBand();
}

void MainView::selectFallbackBand()
{
    pills.refreshUsed();
    layoutBandRow();
    if (proc.isBandUsed (band))
        return;

    // the nearest used band below the removed one, else the first used one
    int next = -1;
    for (int b = band - 1; b >= 0 && next < 0; --b)
        if (proc.isBandUsed (b))
            next = b;
    for (int b = 0; b < numBands && next < 0; ++b)
        if (proc.isBandUsed (b))
            next = b;

    if (next >= 0)
        selectBand (next);
    else
        updateBandControlsEnabled(); // no band left: dim the band controls
}

void MainView::updateBandControlsEnabled()
{
    const bool en = proc.isBandUsed (band);
    if (en == controlsEnabled)
        return;
    controlsEnabled = en;

    juce::Component* comps[] = { &power, &removeButton, &typeSeg, &modeSwitch, &inMeter, &grMeter };
    for (auto* c : comps)
    {
        c->setEnabled (en);
        c->setAlpha (en ? 1.0f : 0.3f);
    }
    for (auto& k : knobs)
    {
        k->setEnabled (en);
        k->setAlpha (en ? 1.0f : 0.3f);
    }
    repaint (bottomPanel);
}

void MainView::layoutBandRow()
{
    const int bx = bottomPanel.getX(), by = bottomPanel.getY();
    const int pw = pills.getIdealWidth();
    pills.setBounds (bx + 78, by + row1Y, pw, rowH);
    power.setBounds (pills.getRight() + 10, by + row1Y + 1, 28, 28);
    removeButton.setBounds (power.getRight() + 6, by + row1Y + 3, 24, 24);
}

void MainView::selectBand (int b)
{
    band = juce::jlimit (0, numBands - 1, b);
    proc.uiSelectedBand.store (band);

    for (int i = 0; i < numKnobs; ++i)
        knobs[(size_t) i]->attach (apvts, bandParamID (band, knobSpecs[i].id));

    const auto c = theme::band (band);
    typeSeg.attach (apvts.getParameter (bandParamID (band, pid::type)), &proc.undoManager);
    modeSwitch.attach (apvts.getParameter (bandParamID (band, pid::mode)), &proc.undoManager);
    power.attach (apvts.getParameter (bandParamID (band, pid::enable)), &proc.undoManager);
    typeSeg.setAccent (c);
    modeSwitch.setAccent (c);
    power.setAccent (c);

    removeButton.setAccent (c);

    pills.setSelected (band);
    display.setSelectedBand (band);
    updateBandControlsEnabled();
    repaint (bottomPanel);
}

void MainView::tick()
{
    // everything below shows the audio that is being heard now (see VisualSync.h)
    const auto& fr = timeline.update();
    display.tick (fr);

    const auto i = (size_t) band;
    const float level = fr.det[i];
    const float thr = apvts.getRawParameterValue (bandParamID (band, pid::threshold))->load();
    inMeter.setValue ((level + 60.0f) / 60.0f, (thr + 60.0f) / 60.0f);
    grMeter.setValue (std::abs (fr.dyn[i]) / 24.0f);
    grMeter.setColour (fr.dyn[i] > 0.0f ? theme::band (band) : theme::amber);

    outMeter.setLevels (fr.peak[0], fr.peak[1], fr.dtSec);

    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());
    pills.repaint();

    // used bands can change behind our back (undo / redo, automation, state load)
    if (pills.refreshUsed())
        layoutBandRow();
    if (! proc.isBandUsed (band) && proc.getNumUsedBands() > 0)
        selectFallbackBand();
    updateBandControlsEnabled();

    if (modeSwitch.getIndex() != lastMode)
    {
        lastMode = modeSwitch.getIndex();
        repaint (bottomPanel.getX() + 760, bottomPanel.getY() + row1Y, 120, rowH);
    }
}

void MainView::resized()
{
    display.setBounds (16, 62, 966, 372);
    bottomPanel = { 16, 444, 966, 160 };
    outPanel = { 994, 62, 90, 542 };

    analyzerSeg.setBounds (560, 17, 180, 30);
    undoButton.setBounds (1004, 15, 34, 34);
    redoButton.setBounds (1046, 15, 34, 34);

    const int bx = bottomPanel.getX(), by = bottomPanel.getY();
    layoutBandRow();
    typeSeg.setBounds (bx + typeX, by + row1Y, typeW, rowH);
    modeSwitch.setBounds (bx + 880, by + row1Y + 2, 50, 26);

    for (int k = 0; k < numKnobs; ++k)
        knobs[(size_t) k]->setBounds (bx + knobX[k], by + row2Y, knobW, knobH);

    inMeter.setBounds (bx + inMeterX, by + row2Y + 4, meterW, 62);
    grMeter.setBounds (bx + grMeterX, by + row2Y + 4, meterW, 62);

    const int ox = outPanel.getX(), oy = outPanel.getY();
    outFader.setBounds (ox + 8, oy + 40, 42, 452);
    outMeter.setBounds (ox + 58, oy + 40 + 12, 20, 452 - 24);
}

void MainView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();

    // graphite background with subtle gradient + haze
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff171a20), 0.0f, 0.0f,
                                             theme::backgroundLo, 0.0f, r.getBottom(), false));
    g.fillAll();
    g.setGradientFill (juce::ColourGradient (theme::teal.withAlpha (0.06f), r.getWidth() * 0.25f, r.getHeight() * 0.3f,
                                             theme::teal.withAlpha (0.0f), r.getWidth() * 0.85f, r.getHeight() * 0.3f, true));
    g.fillRect (r);

    // top bar
    g.setColour (theme::text);
    g.setFont (fonts::get (34.0f, 0, 0.02f));
    g.drawText ("TM DYNAMIC EQ", 26, 8, 420, 50, juce::Justification::centredLeft);

    g.setColour (theme::textDim);
    g.setFont (fonts::get (11.5f, 2, 0.08f));
    g.drawText ("ANALYZER", 466, 17, 88, 30, juce::Justification::centredRight);

    // panels
    theme::drawGlassPanel (g, bottomPanel.toFloat());
    theme::drawGlassPanel (g, outPanel.toFloat());

    // bottom panel labels
    const int bx = bottomPanel.getX(), by = bottomPanel.getY();
    g.setColour (theme::textDim);
    g.setFont (fonts::get (12.0f, 2, 0.08f));
    g.drawText ("BAND", bx + 22, by + row1Y, 50, rowH, juce::Justification::centredLeft);
    g.drawText ("TYPE", bx + typeX - 70, by + row1Y, 62, rowH, juce::Justification::centredRight);

    const bool boost = modeSwitch.getIndex() != 0;
    g.setFont (fonts::get (12.5f, 2, 0.06f));
    g.setColour (boost ? theme::textFaint : theme::text);
    g.drawText ("CUT", bx + 772, by + row1Y, 40, rowH, juce::Justification::centredRight);
    g.setColour (theme::textFaint);
    g.drawText ("/", bx + 812, by + row1Y, 12, rowH, juce::Justification::centred);
    g.setColour (boost ? theme::text : theme::textFaint);
    g.drawText ("BOOST", bx + 824, by + row1Y, 50, rowH, juce::Justification::centredLeft);

    // divider between EQ and dynamics sections
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.fillRect ((float) (bx + dividerX), (float) (by + row2Y + 6), 1.0f, 74.0f);

    // meter captions
    g.setColour (theme::textFaint);
    g.setFont (fonts::get (9.5f, 2, 0.05f));
    g.drawText ("IN", bx + inMeterX - 4, by + row2Y + 68, meterW + 8, 12, juce::Justification::centred);
    g.drawText ("GR", bx + grMeterX - 4, by + row2Y + 68, meterW + 8, 12, juce::Justification::centred);

    // output panel
    const int ox = outPanel.getX(), oy = outPanel.getY();
    g.setColour (theme::textDim);
    g.setFont (fonts::get (12.0f, 2, 0.1f));
    g.drawText ("OUTPUT", ox, oy + 12, outPanel.getWidth(), 18, juce::Justification::centred);

    g.setColour (theme::text);
    g.setFont (fonts::get (13.0f, 2));
    g.drawText (outFader.getTextFromValue (outFader.getValue()), ox, oy + 500, outPanel.getWidth(), 18,
                juce::Justification::centred);
    g.setColour (theme::textFaint);
    g.setFont (fonts::get (10.0f, 1, 0.05f));
    g.drawText ("GAIN", ox, oy + 518, outPanel.getWidth(), 14, juce::Justification::centred);
}

} // namespace tmdeq

//==============================================================================
TMDynamicEQAudioProcessorEditor::TMDynamicEQAudioProcessorEditor (TMDynamicEQAudioProcessor& p)
    : AudioProcessorEditor (&p), view (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (view);

    constexpr double aspect = (double) tmdeq::MainView::designW / (double) tmdeq::MainView::designH;
    setResizable (true, true);
    setResizeLimits (770, 434, 2200, 1240);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (aspect);
    setSize (tmdeq::MainView::designW, tmdeq::MainView::designH);

    startTimerHz (60);
}

void TMDynamicEQAudioProcessorEditor::onVBlank()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    lastVBlankMs = now;
    if (now - lastTickMs >= 12.0) // <= ~80 fps on high refresh-rate screens
        tick();
}

void TMDynamicEQAudioProcessorEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (now - lastVBlankMs > 100.0 && now - lastTickMs >= 12.0)
        tick();
}

TMDynamicEQAudioProcessorEditor::~TMDynamicEQAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TMDynamicEQAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (tmdeq::theme::background);
}

void TMDynamicEQAudioProcessorEditor::resized()
{
    const float scale = (float) getWidth() / (float) tmdeq::MainView::designW;
    view.setBounds (0, 0, tmdeq::MainView::designW, tmdeq::MainView::designH);
    view.setTransform (juce::AffineTransform::scale (scale));
}
