#pragma once

#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "LookAndFeel.h"

namespace tmdeq
{
/**
    Frequency-response display: log grid 20 Hz - 20 kHz, +-24 dB curve scale,
    spectrum analyzer (FFT 4096, Hann, 0..-90 dBFS), static + live (dynamic) EQ curves
    and draggable band nodes.

    Mouse: drag node = freq/gain, wheel = Q, double-click node = toggle enable, click = select.
*/
class ResponseDisplay : public juce::Component
{
public:
    explicit ResponseDisplay (TMDynamicEQAudioProcessor&);

    /** Call from the editor timer (30 Hz): pulls analyzer data and repaints. */
    void tick();

    void setSelectedBand (int b);
    std::function<void (int)> onBandSelected;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    static constexpr float dbRange = 24.0f; // curve scale +-24 dB

private:
    struct BandView
    {
        bool enabled;
        int type;
        double freq, gain, q, dyn, range;
    };

    TMDynamicEQAudioProcessor& proc;
    juce::Rectangle<float> plot;
    int selected = 0;
    int dragBand = -1;
    juce::Point<float> dragOffset;

    std::array<BandView, numBands> readBands() const;
    juce::RangedAudioParameter* param (int band, const char* name) const;
    void setParam (juce::RangedAudioParameter*, float value);
    int hitTestNode (juce::Point<float> p) const;
    juce::Point<float> nodePos (const BandView&) const;

    float freqToX (double f) const;
    double xToFreq (float x) const;
    float dbToY (double db) const;
    double yToDb (float y) const;

    static double responseDb (double f, int type, double fc, double q, double gainDb, double sr);

    // analyzer
    static constexpr int fftOrder = 12;
    static constexpr int fftSize = 1 << fftOrder; // 4096
    juce::dsp::FFT fft { fftOrder };
    std::vector<float> window, ring, fftData, smooth, pullTmp;
    int ringPos = 0;
    bool analyzerActive = false;
    void updateAnalyzer();

    void drawGrid (juce::Graphics&);
    void drawSpectrum (juce::Graphics&);
    void drawCurves (juce::Graphics&, const std::array<BandView, numBands>&);
    void drawNodes (juce::Graphics&, const std::array<BandView, numBands>&);
};

} // namespace tmdeq
