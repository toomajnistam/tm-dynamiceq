#include "ResponseDisplay.h"

namespace tmdeq
{
namespace
{
    constexpr double fMin = 20.0, fMax = 20000.0;
    constexpr float analyzerFloorDb = 90.0f; // 0 dBFS at top, -90 dBFS at bottom
}

ResponseDisplay::ResponseDisplay (TMDynamicEQAudioProcessor& p) : proc (p)
{
    window.resize ((size_t) fftSize);
    for (int i = 0; i < fftSize; ++i)
        window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / (fftSize - 1)));

    ring.assign ((size_t) fftSize, 0.0f);
    fftData.assign ((size_t) fftSize * 2, 0.0f);
    smooth.assign ((size_t) fftSize / 2 + 1, -120.0f);
    pullTmp.assign (8192, 0.0f);

    selected = juce::jlimit (0, numBands - 1, proc.uiSelectedBand.load());
}

void ResponseDisplay::setSelectedBand (int b)
{
    selected = juce::jlimit (0, numBands - 1, b);
    repaint();
}

void ResponseDisplay::resized()
{
    plot = getLocalBounds().toFloat();
    plot.removeFromLeft (46.0f);
    plot.removeFromRight (16.0f);
    plot.removeFromTop (16.0f);
    plot.removeFromBottom (30.0f);
}

//============================================================================== mapping
float ResponseDisplay::freqToX (double f) const
{
    return plot.getX() + plot.getWidth() * (float) (std::log (f / fMin) / std::log (fMax / fMin));
}

double ResponseDisplay::xToFreq (float x) const
{
    return fMin * std::pow (fMax / fMin, (double) ((x - plot.getX()) / plot.getWidth()));
}

float ResponseDisplay::dbToY (double db) const
{
    return plot.getY() + plot.getHeight() * (float) (0.5 - db / (2.0 * dbRange));
}

double ResponseDisplay::yToDb (float y) const
{
    return dbRange * (1.0 - 2.0 * (double) ((y - plot.getY()) / plot.getHeight()));
}

// Magnitude (dB) of bell / low shelf / high shelf. Matches the SVF filters (JSFX resp_db).
double ResponseDisplay::responseDb (double f, int tv, double fc, double q, double gdb, double sr)
{
    const double pi = juce::MathConstants<double>::pi;
    const double rw = std::tan (pi * juce::jmin (f, sr * 0.499) / sr) / std::tan (pi * juce::jmin (fc, sr * 0.49) / sr);
    const double aa = std::pow (10.0, gdb / 40.0);
    double ww, kk, n0, n1, n2;
    if (tv == bell)          { ww = rw;                 kk = 1.0 / (q * aa); n0 = 1.0;     n1 = kk * aa * aa; n2 = 1.0; }
    else if (tv == lowShelf) { ww = rw * std::sqrt (aa); kk = 1.0 / q;       n0 = aa * aa; n1 = kk * aa;      n2 = 1.0; }
    else                     { ww = rw / std::sqrt (aa); kk = 1.0 / q;       n0 = 1.0;     n1 = kk * aa;      n2 = aa * aa; }
    const double num = juce::square (n0 - n2 * ww * ww) + juce::square (n1 * ww);
    const double den = juce::square (1.0 - ww * ww) + juce::square (kk * ww);
    return 10.0 * std::log10 (num / den);
}

//============================================================================== params
juce::RangedAudioParameter* ResponseDisplay::param (int band, const char* name) const
{
    return proc.apvts.getParameter (bandParamID (band, name));
}

void ResponseDisplay::setParam (juce::RangedAudioParameter* p, float value)
{
    if (p != nullptr)
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

std::array<ResponseDisplay::BandView, numBands> ResponseDisplay::readBands() const
{
    std::array<BandView, numBands> out {};
    auto raw = [this] (int b, const char* n) { return (double) proc.apvts.getRawParameterValue (bandParamID (b, n))->load(); };
    for (int b = 0; b < numBands; ++b)
    {
        auto& v = out[(size_t) b];
        v.enabled = raw (b, pid::enable) > 0.5;
        v.type    = juce::jlimit (0, 2, (int) std::lround (raw (b, pid::type)));
        v.freq    = raw (b, pid::freq);
        v.gain    = raw (b, pid::gain);
        v.q       = juce::jmax (0.05, raw (b, pid::q));
        v.range   = raw (b, pid::range);
        v.dyn     = v.enabled ? (double) proc.dynGainDb[(size_t) b].load() : 0.0;
    }
    return out;
}

juce::Point<float> ResponseDisplay::nodePos (const BandView& v) const
{
    return { freqToX (juce::jlimit (fMin, fMax, v.freq)), dbToY (juce::jlimit (-(double) dbRange, (double) dbRange, v.gain)) };
}

int ResponseDisplay::hitTestNode (juce::Point<float> p) const
{
    const auto bands = readBands();
    int best = -1;
    float bestD = 16.0f * 16.0f;
    // selected band wins ties so overlapping nodes stay reachable
    for (int k = 0; k < numBands; ++k)
    {
        const int b = (selected + k) % numBands;
        const float d = nodePos (bands[(size_t) b]).getDistanceSquaredFrom (p);
        if (d < bestD)
        {
            bestD = d;
            best = b;
        }
    }
    return best;
}

//============================================================================== mouse
void ResponseDisplay::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (hitTestNode (e.position) >= 0 ? juce::MouseCursor::PointingHandCursor
                                                  : juce::MouseCursor::NormalCursor);
}

void ResponseDisplay::mouseDown (const juce::MouseEvent& e)
{
    const int b = hitTestNode (e.position);
    if (b < 0)
        return;

    if (b != selected)
    {
        selected = b;
        if (onBandSelected)
            onBandSelected (b);
    }

    const auto bands = readBands();
    dragOffset = nodePos (bands[(size_t) b]) - e.position;
    dragBand = b;

    proc.undoManager.beginNewTransaction();
    if (auto* p = param (b, pid::freq)) p->beginChangeGesture();
    if (auto* p = param (b, pid::gain)) p->beginChangeGesture();
    repaint();
}

void ResponseDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragBand < 0)
        return;

    const auto pos = e.position + dragOffset;
    const double f = std::floor (juce::jlimit (fMin, fMax, xToFreq (pos.x)) + 0.5);
    const double gdb = std::floor (juce::jlimit ((double) ranges::gainMin, (double) ranges::gainMax, yToDb (pos.y)) * 10.0 + 0.5) / 10.0;

    setParam (param (dragBand, pid::freq), (float) f);
    setParam (param (dragBand, pid::gain), (float) gdb);
}

void ResponseDisplay::mouseUp (const juce::MouseEvent&)
{
    if (dragBand < 0)
        return;

    if (auto* p = param (dragBand, pid::freq)) p->endChangeGesture();
    if (auto* p = param (dragBand, pid::gain)) p->endChangeGesture();
    dragBand = -1;
}

void ResponseDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int b = hitTestNode (e.position);
    if (b < 0)
        return;

    if (auto* p = param (b, pid::enable))
    {
        proc.undoManager.beginNewTransaction();
        const bool on = p->getValue() > 0.5f;
        p->beginChangeGesture();
        p->setValueNotifyingHost (on ? 0.0f : 1.0f);
        p->endChangeGesture();
    }
}

void ResponseDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    int b = hitTestNode (e.position);
    if (b < 0)
        b = selected;

    auto* p = param (b, pid::q);
    if (p == nullptr || juce::exactlyEqual (w.deltaY, 0.0f))
        return;

    // ~one wheel notch = x1.15 (as in the JSFX)
    const double steps = juce::jlimit (-3.0, 3.0, (double) w.deltaY / 0.12);
    const double q = (double) proc.apvts.getRawParameterValue (bandParamID (b, pid::q))->load();
    const double nq = std::floor (juce::jlimit ((double) ranges::qMin, (double) ranges::qMax, q * std::pow (1.15, steps)) * 100.0 + 0.5) / 100.0;

    proc.undoManager.beginNewTransaction();
    p->beginChangeGesture();
    setParam (p, (float) nq);
    p->endChangeGesture();
}

//============================================================================== analyzer
void ResponseDisplay::updateAnalyzer()
{
    const int mode = (int) std::lround (proc.apvts.getRawParameterValue (pid::analyzer)->load());
    if (mode == analyzerOff)
    {
        if (analyzerActive)
        {
            std::fill (smooth.begin(), smooth.end(), -120.0f);
            std::fill (ring.begin(), ring.end(), 0.0f);
        }
        analyzerActive = false;
        // drain the FIFO so stale data doesn't show when switched back on
        while (proc.pullAnalyzerSamples (pullTmp.data(), (int) pullTmp.size()) > 0) {}
        return;
    }
    analyzerActive = true;

    for (;;)
    {
        const int n = proc.pullAnalyzerSamples (pullTmp.data(), (int) pullTmp.size());
        if (n <= 0)
            break;
        for (int i = 0; i < n; ++i)
        {
            ring[(size_t) ringPos] = pullTmp[(size_t) i];
            ringPos = (ringPos + 1) & (fftSize - 1);
        }
    }

    for (int i = 0; i < fftSize; ++i)
        fftData[(size_t) i] = ring[(size_t) ((ringPos + i) & (fftSize - 1))] * window[(size_t) i];
    std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);

    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);

    for (int i = 0; i <= fftSize / 2; ++i)
    {
        const float adb = 20.0f * std::log10 (fftData[(size_t) i] * 4.0f / (float) fftSize + 0.0000001f);
        smooth[(size_t) i] = juce::jmax (adb, smooth[(size_t) i] - 1.2f); // fast rise, smooth fall
    }
}

void ResponseDisplay::tick()
{
    updateAnalyzer();
    repaint();
}

//============================================================================== painting
void ResponseDisplay::paint (juce::Graphics& g)
{
    theme::drawGlassPanel (g, getLocalBounds().toFloat().reduced (1.0f));

    // plot background with a soft teal haze
    g.setColour (theme::plotFill.withAlpha (0.75f));
    g.fillRoundedRectangle (plot, 6.0f);
    juce::ColourGradient haze (theme::teal.withAlpha (0.09f), plot.getX() + plot.getWidth() * 0.3f, plot.getY() + plot.getHeight() * 0.45f,
                               theme::teal.withAlpha (0.0f), plot.getX() + plot.getWidth() * 0.3f + plot.getWidth() * 0.55f, plot.getY(), true);
    g.setGradientFill (haze);
    g.fillRoundedRectangle (plot, 6.0f);

    drawGrid (g);

    const auto bands = readBands();
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (plot.toNearestInt());
        if (analyzerActive)
            drawSpectrum (g);
        drawCurves (g, bands);
    }
    drawNodes (g, bands);
}

void ResponseDisplay::drawGrid (juce::Graphics& g)
{
    static const double labelled[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };

    for (double dec = 10.0; dec <= 10000.0; dec *= 10.0)
        for (int j = 1; j <= 9; ++j)
        {
            const double f = dec * j;
            if (f < fMin || f > fMax)
                continue;
            bool strong = false;
            for (auto l : labelled)
                strong = strong || std::abs (l - f) < 0.5;
            g.setColour (strong ? theme::gridStrong : theme::grid);
            g.drawVerticalLine (juce::roundToInt (freqToX (f)), plot.getY(), plot.getBottom());
        }

    for (int db = -24; db <= 24; db += 6)
    {
        g.setColour (db == 0 ? juce::Colours::white.withAlpha (0.22f) : theme::grid);
        g.drawHorizontalLine (juce::roundToInt (dbToY (db)), plot.getX(), plot.getRight());
    }

    // labels
    g.setFont (fonts::get (11.5f, 1));
    g.setColour (theme::textDim);
    for (int db = -18; db <= 18; db += 6)
    {
        const auto txt = db > 0 ? "+" + juce::String (db) : juce::String (db);
        g.drawText (txt, juce::Rectangle<float> (4.0f, dbToY (db) - 7.0f, plot.getX() - 12.0f, 14.0f),
                    juce::Justification::centredRight);
    }
    g.setColour (theme::textFaint);
    g.drawText ("dB", juce::Rectangle<float> (4.0f, plot.getY() - 4.0f, plot.getX() - 12.0f, 14.0f),
                juce::Justification::centredRight);

    g.setColour (theme::textDim);
    g.setFont (fonts::get (12.0f, 1));
    for (auto f : labelled)
    {
        const auto txt = f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f);
        const float x = freqToX (f);
        auto r = juce::Rectangle<float> (60.0f, 16.0f).withCentre ({ x, plot.getBottom() + 14.0f });
        auto just = juce::Justification::centred;
        if (f <= fMin)      { r.setX (x); just = juce::Justification::centredLeft; }
        else if (f >= fMax) { r.setRight (x); just = juce::Justification::centredRight; }
        g.drawText (txt, r, just);
    }

    // analyzer scale (right side)
    if (analyzerActive)
    {
        g.setFont (fonts::get (10.5f, 1));
        g.setColour (theme::teal.withAlpha (0.55f));
        for (int adb : { -30, -60 })
        {
            const float y = plot.getY() + plot.getHeight() * (float) -adb / analyzerFloorDb;
            g.drawText (juce::String (adb), juce::Rectangle<float> (plot.getRight() - 34.0f, y - 14.0f, 30.0f, 12.0f),
                        juce::Justification::centredRight);
        }
    }
}

void ResponseDisplay::drawSpectrum (juce::Graphics& g)
{
    const double sr = proc.getSampleRateForUi();
    const int half = fftSize / 2;
    juce::Path fill, line;
    bool first = true;

    for (float x = plot.getX(); x <= plot.getRight(); x += 1.0f)
    {
        const double b0 = xToFreq (x) * fftSize / sr;
        const double b1 = xToFreq (x + 1.0f) * fftSize / sr;
        float aval;
        if (b1 - b0 < 1.0)
        {
            const int bi = juce::jlimit (0, half, (int) std::floor (b0));
            const float fr = (float) (b0 - std::floor (b0));
            aval = smooth[(size_t) bi] * (1.0f - fr) + smooth[(size_t) juce::jmin (bi + 1, half)] * fr;
        }
        else
        {
            aval = -120.0f;
            for (int bi = (int) std::floor (b0); bi <= (int) std::floor (b1); ++bi)
                aval = juce::jmax (aval, smooth[(size_t) juce::jlimit (0, half, bi)]);
        }

        const float y = plot.getY() + plot.getHeight() * juce::jlimit (0.0f, 1.0f, -aval / analyzerFloorDb);
        if (first)
        {
            fill.startNewSubPath (x, plot.getBottom());
            fill.lineTo (x, y);
            line.startNewSubPath (x, y);
            first = false;
        }
        else
        {
            fill.lineTo (x, y);
            line.lineTo (x, y);
        }
    }
    fill.lineTo (plot.getRight(), plot.getBottom());
    fill.closeSubPath();

    juce::ColourGradient grad (theme::teal.withAlpha (0.50f), 0.0f, plot.getY() + plot.getHeight() * 0.25f,
                               theme::teal.withAlpha (0.05f), 0.0f, plot.getBottom(), false);
    g.setGradientFill (grad);
    g.fillPath (fill);

    g.setColour (theme::teal.withAlpha (0.25f));
    g.strokePath (line, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (theme::teal.withAlpha (0.9f));
    g.strokePath (line, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void ResponseDisplay::drawCurves (juce::Graphics& g, const std::array<BandView, numBands>& bands)
{
    const double sr = proc.getSampleRateForUi();
    juce::Path sPath, lPath, lFill;
    const float y0 = dbToY (0.0);
    bool first = true;

    for (float x = plot.getX(); x <= plot.getRight() + 0.5f; x += 1.5f)
    {
        const double f = xToFreq (x);
        double sv = 0.0, lv = 0.0;
        for (const auto& b : bands)
        {
            if (! b.enabled)
                continue;
            const double fc = juce::jmin (juce::jmax (b.freq, 10.0), sr * 0.49);
            sv += responseDb (f, b.type, fc, b.q, b.gain, sr);
            lv += responseDb (f, b.type, fc, b.q, b.gain + b.dyn, sr);
        }
        const float ys = dbToY (juce::jlimit (-(double) dbRange, (double) dbRange, sv));
        const float yl = dbToY (juce::jlimit (-(double) dbRange, (double) dbRange, lv));
        if (first)
        {
            sPath.startNewSubPath (x, ys);
            lPath.startNewSubPath (x, yl);
            lFill.startNewSubPath (x, y0);
            lFill.lineTo (x, yl);
            first = false;
        }
        else
        {
            sPath.lineTo (x, ys);
            lPath.lineTo (x, yl);
            lFill.lineTo (x, yl);
        }
    }
    lFill.lineTo (plot.getRight() + 1.0f, y0);
    lFill.closeSubPath();

    g.setColour (theme::amber.withAlpha (0.07f));
    g.fillPath (lFill);

    const juce::PathStrokeType::JointStyle js = juce::PathStrokeType::curved;
    const juce::PathStrokeType::EndCapStyle ec = juce::PathStrokeType::rounded;

    // static curve (white)
    g.setColour (theme::staticCurve.withAlpha (0.08f));
    g.strokePath (sPath, juce::PathStrokeType (5.0f, js, ec));
    g.setColour (theme::staticCurve.withAlpha (0.9f));
    g.strokePath (sPath, juce::PathStrokeType (1.6f, js, ec));

    // live dynamic curve (glowing amber)
    g.setColour (theme::amber.withAlpha (0.07f));
    g.strokePath (lPath, juce::PathStrokeType (10.0f, js, ec));
    g.setColour (theme::amber.withAlpha (0.16f));
    g.strokePath (lPath, juce::PathStrokeType (5.0f, js, ec));
    g.setColour (theme::amber);
    g.strokePath (lPath, juce::PathStrokeType (2.0f, js, ec));
}

void ResponseDisplay::drawNodes (juce::Graphics& g, const std::array<BandView, numBands>& bands)
{
    const float r = 13.0f;
    const float pi = juce::MathConstants<float>::pi;

    // draw selected last so it sits on top
    for (int k = 1; k <= numBands; ++k)
    {
        const int b = (selected + k) % numBands;
        const auto& v = bands[(size_t) b];
        const auto c = theme::band (b);
        const auto pos = nodePos (v);
        const bool sel = b == selected;

        if (! v.enabled)
        {
            g.setColour (juce::Colour (0xff15171c).withAlpha (0.85f));
            g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (pos));
            g.setColour (c.withSaturation (0.2f).withAlpha (0.45f));
            g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (pos), 1.5f);
            g.setFont (fonts::get (13.0f, 2));
            g.drawText (juce::String (b + 1), juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (pos), juce::Justification::centred);
            continue;
        }

        // live gain marker (where the band's gain currently sits)
        if (std::abs (v.dyn) > 0.05)
        {
            const float yl = dbToY (juce::jlimit (-(double) dbRange, (double) dbRange, v.gain + v.dyn));
            g.setColour (theme::amber.withAlpha (0.5f));
            g.drawLine (pos.x, pos.y + (yl > pos.y ? r : -r), pos.x, yl, 1.2f);
            g.setColour (theme::amber);
            g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ pos.x, yl }));
        }

        // glow
        const float glowR = r + (sel ? 18.0f : 12.0f);
        juce::ColourGradient glow (c.withAlpha (sel ? 0.45f : 0.28f), pos.x, pos.y,
                                   c.withAlpha (0.0f), pos.x + glowR, pos.y, true);
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (glowR * 2.0f, glowR * 2.0f).withCentre (pos));

        // body
        const auto body = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (pos);
        g.setColour (juce::Colour (0xff1a1d23).withAlpha (0.95f));
        g.fillEllipse (body);
        g.setColour (c);
        g.drawEllipse (body.reduced (1.25f), sel ? 3.0f : 2.2f);

        g.setColour (c.brighter (0.15f));
        g.setFont (fonts::get (14.0f, 2));
        g.drawText (juce::String (b + 1), body, juce::Justification::centred);

        // dynamic gain arc (right side): up = boost, down = cut, full = range reached
        const float arcR = r + 6.0f;
        juce::Path track;
        track.addCentredArc (pos.x, pos.y, arcR, arcR, 0.0f, 0.15f * pi, 0.85f * pi, true);
        g.setColour (c.withAlpha (0.18f));
        g.strokePath (track, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const double rangeDb = juce::jmax (1.0, v.range);
        const float amount = (float) juce::jlimit (0.0, 1.0, std::abs (v.dyn) / rangeDb);
        if (amount > 0.005f)
        {
            const float ext = amount * 0.35f * pi;
            juce::Path arc;
            if (v.dyn > 0.0)
                arc.addCentredArc (pos.x, pos.y, arcR, arcR, 0.0f, 0.5f * pi - ext, 0.5f * pi, true);
            else
                arc.addCentredArc (pos.x, pos.y, arcR, arcR, 0.0f, 0.5f * pi, 0.5f * pi + ext, true);
            g.setColour (c.withAlpha (0.3f));
            g.strokePath (arc, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (c);
            g.strokePath (arc, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
}

} // namespace tmdeq
