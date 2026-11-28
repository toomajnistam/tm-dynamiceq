#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace tmdeq;

TMDynamicEQAudioProcessor::TMDynamicEQAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "TMDynamicEQ", createParameterLayout())
{
    for (int b = 0; b < numBands; ++b)
    {
        auto get = [this, b] (const char* name) { return apvts.getRawParameterValue (bandParamID (b, name)); };
        auto& p = params[(size_t) b];
        p.enable    = get (pid::enable);
        p.type      = get (pid::type);
        p.freq      = get (pid::freq);
        p.gain      = get (pid::gain);
        p.q         = get (pid::q);
        p.threshold = get (pid::threshold);
        p.ratio     = get (pid::ratio);
        p.attack    = get (pid::attack);
        p.release   = get (pid::release);
        p.range     = get (pid::range);
        p.mode      = get (pid::mode);

        dynGainDb[(size_t) b].store (0.0f);
        detLevelDb[(size_t) b].store (-180.0f);
    }

    outGainParam  = apvts.getRawParameterValue (pid::outGain);
    analyzerParam = apvts.getRawParameterValue (pid::analyzer);

    outPeak[0].store (0.0f);
    outPeak[1].store (0.0f);

    analyzerBuffer.resize ((size_t) analyzerFifoSize, 0.0f);
}

const juce::String TMDynamicEQAudioProcessor::getName() const
{
#ifdef JucePlugin_Name
    return JucePlugin_Name;
#else
    return "TM Dynamic EQ";
#endif
}

bool TMDynamicEQAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void TMDynamicEQAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr > 0.0 ? sr : 44100.0;
    uiSampleRate.store (sampleRate);
    setLatencySamples (0);

    constexpr double smoothSeconds = 0.02;
    for (int b = 0; b < numBands; ++b)
    {
        const auto i = (size_t) b;
        state[i] = BandState {};
        freqSm[i].reset (sampleRate, smoothSeconds);
        qSm[i].reset (sampleRate, smoothSeconds);
        gainSm[i].reset (sampleRate, smoothSeconds);
        freqSm[i].setCurrentAndTargetValue (juce::jmax (1.0, (double) params[i].freq->load()));
        qSm[i].setCurrentAndTargetValue (juce::jmax (0.05, (double) params[i].q->load()));
        gainSm[i].setCurrentAndTargetValue ((double) params[i].gain->load());
        dynGainDb[i].store (0.0f);
    }
    outSm.reset (sampleRate, smoothSeconds);
    outSm.setCurrentAndTargetValue (std::pow (10.0, (double) outGainParam->load() / 20.0));

    analyzerFifo.reset();
}

void TMDynamicEQAudioProcessor::pushAnalyzer (const float* data, int num)
{
    const auto scope = analyzerFifo.write (num); // drops what doesn't fit (UI not reading)
    if (scope.blockSize1 > 0)
        std::copy (data, data + scope.blockSize1, analyzerBuffer.begin() + scope.startIndex1);
    if (scope.blockSize2 > 0)
        std::copy (data + scope.blockSize1, data + scope.blockSize1 + scope.blockSize2,
                   analyzerBuffer.begin() + scope.startIndex2);
}

int TMDynamicEQAudioProcessor::pullAnalyzerSamples (float* dest, int maxNum)
{
    const auto scope = analyzerFifo.read (juce::jmin (maxNum, analyzerFifo.getNumReady()));
    if (scope.blockSize1 > 0)
        std::copy (analyzerBuffer.begin() + scope.startIndex1,
                   analyzerBuffer.begin() + scope.startIndex1 + scope.blockSize1, dest);
    if (scope.blockSize2 > 0)
        std::copy (analyzerBuffer.begin() + scope.startIndex2,
                   analyzerBuffer.begin() + scope.startIndex2 + scope.blockSize2, dest + scope.blockSize1);
    return scope.blockSize1 + scope.blockSize2;
}

void TMDynamicEQAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();

    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, n);

    const int nch = juce::jmin (numOut, buffer.getNumChannels());
    if (nch == 0 || n == 0)
        return;

    float* chL = buffer.getWritePointer (0);
    float* chR = nch > 1 ? buffer.getWritePointer (1) : nullptr;
    const bool stereo = chR != nullptr;
    const double sr = sampleRate;
    const double pi = juce::MathConstants<double>::pi;

    // ---- per-block parameters (JSFX update_params) ----
    struct Blk { bool en; int type; bool boost; double th, ra, ac, rc, rng; };
    std::array<Blk, numBands> bp {};
    for (int b = 0; b < numBands; ++b)
    {
        const auto i = (size_t) b;
        const auto& p = params[i];
        auto& k = bp[i];
        k.en    = p.enable->load() > 0.5f;
        k.type  = juce::jlimit (0, 2, (int) std::lround (p.type->load()));
        k.boost = p.mode->load() > 0.5f;
        k.th    = p.threshold->load();
        k.ra    = juce::jmax (1.0, (double) p.ratio->load());
        k.ac    = std::exp (-1.0 / (juce::jmax (0.01, (double) p.attack->load())  * 0.001 * sr));
        k.rc    = std::exp (-1.0 / (juce::jmax (0.1,  (double) p.release->load()) * 0.001 * sr));
        k.rng   = p.range->load();

        freqSm[i].setTargetValue (juce::jmax (1.0, (double) p.freq->load()));
        qSm[i].setTargetValue (juce::jmax (0.05, (double) p.q->load()));
        gainSm[i].setTargetValue ((double) p.gain->load());
    }
    outSm.setTargetValue (std::pow (10.0, (double) outGainParam->load() / 20.0));
    const int anMode = (int) std::lround (analyzerParam->load());

    std::array<double, numBands> dyn {};
    float peakL = 0.0f, peakR = 0.0f;

    constexpr int anaChunk = 256;
    float anaTmp[anaChunk];
    int anaCount = 0;

    for (int s = 0; s < n; ++s)
    {
        double inL = chL[s];
        double inR = stereo ? (double) chR[s] : inL;
        const double det = 0.5 * (inL + inR); // stereo-linked sidechain

        for (int b = 0; b < numBands; ++b)
        {
            const auto i = (size_t) b;
            const double fSm = freqSm[i].getNextValue();
            const double qSmv = qSm[i].getNextValue();
            const double sg = gainSm[i].getNextValue();
            const auto& k = bp[i];
            auto& st = state[i];

            if (! k.en)
            {
                dyn[i] = 0.0;
                continue;
            }

            const double f0 = juce::jmin (juce::jmax (fSm, 10.0), sr * 0.49);
            if (! juce::exactlyEqual (f0, st.lastFreq))
            {
                st.lastFreq = f0;
                st.g = std::tan (pi * f0 / sr);
            }
            const double gb = st.g;
            const double Q = juce::jmax (qSmv, 0.05);
            const int t = k.type;

            // --- sidechain filter: bandpass for bell, LP for low shelf, HP for high shelf ---
            double kk = t == bell ? 1.0 / Q : 1.4142;
            double g = gb;
            double a1 = 1.0 / (1.0 + g * (g + kk));
            double a2 = g * a1;
            double a3 = g * a2;
            double v3 = det - st.d2;
            double v1 = a1 * st.d1 + a2 * v3;
            double v2 = st.d2 + a2 * st.d1 + a3 * v3;
            st.d1 = 2.0 * v1 - st.d1;
            st.d2 = 2.0 * v2 - st.d2;
            const double x = t == bell     ? std::abs (kk * v1)
                           : t == lowShelf ? std::abs (v2)
                                           : std::abs (det - kk * v1 - v2);

            // --- envelope follower ---
            double e = st.env;
            e = x > e ? k.ac * e + (1.0 - k.ac) * x
                      : k.rc * e + (1.0 - k.rc) * x;
            st.env = e;

            // --- gain computer ---
            const double over = 20.0 * std::log10 (e + 0.000000001) - k.th;
            const double amt = over > 0.0 ? juce::jmin (over * (1.0 - 1.0 / k.ra), k.rng) : 0.0;
            const double dg = k.boost ? amt : -amt;
            dyn[i] = dg;

            // --- EQ filter (TPT SVF, zero latency) ---
            const double A = std::pow (10.0, (sg + dg) / 40.0);
            double m0, m1, m2;
            if (t == bell)
            {
                g = gb; kk = 1.0 / (Q * A);
                m0 = 1.0; m1 = kk * (A * A - 1.0); m2 = 0.0;
            }
            else if (t == lowShelf)
            {
                g = gb / std::sqrt (A); kk = 1.0 / Q;
                m0 = 1.0; m1 = kk * (A - 1.0); m2 = A * A - 1.0;
            }
            else
            {
                g = gb * std::sqrt (A); kk = 1.0 / Q;
                m0 = A * A; m1 = kk * (1.0 - A) * A; m2 = 1.0 - A * A;
            }
            a1 = 1.0 / (1.0 + g * (g + kk));
            a2 = g * a1;
            a3 = g * a2;

            v3 = inL - st.ic2L;
            v1 = a1 * st.ic1L + a2 * v3;
            v2 = st.ic2L + a2 * st.ic1L + a3 * v3;
            st.ic1L = 2.0 * v1 - st.ic1L;
            st.ic2L = 2.0 * v2 - st.ic2L;
            inL = m0 * inL + m1 * v1 + m2 * v2;

            if (stereo)
            {
                v3 = inR - st.ic2R;
                v1 = a1 * st.ic1R + a2 * v3;
                v2 = st.ic2R + a2 * st.ic1R + a3 * v3;
                st.ic1R = 2.0 * v1 - st.ic1R;
                st.ic2R = 2.0 * v2 - st.ic2R;
                inR = m0 * inR + m1 * v1 + m2 * v2;
            }
            else
            {
                inR = inL;
            }
        }

        const double og = outSm.getNextValue();
        const double oL = inL * og;
        const double oR = inR * og;
        chL[s] = (float) oL;
        if (stereo)
            chR[s] = (float) oR;

        peakL = juce::jmax (peakL, (float) std::abs (oL));
        peakR = juce::jmax (peakR, (float) std::abs (oR));

        if (anMode != analyzerOff)
        {
            anaTmp[anaCount++] = (float) (anMode == analyzerPre ? det : 0.5 * (oL + oR));
            if (anaCount == anaChunk)
            {
                pushAnalyzer (anaTmp, anaCount);
                anaCount = 0;
            }
        }
    }

    if (anaCount > 0)
        pushAnalyzer (anaTmp, anaCount);

    for (int b = 0; b < numBands; ++b)
    {
        const auto i = (size_t) b;
        dynGainDb[i].store ((float) dyn[i]);
        detLevelDb[i].store (bp[i].en ? (float) (20.0 * std::log10 (state[i].env + 0.000000001)) : -180.0f);
    }

    outPeak[0].store (juce::jmax (outPeak[0].load(), peakL));
    outPeak[1].store (juce::jmax (outPeak[1].load(), peakR));
}

void TMDynamicEQAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto st = apvts.copyState();
    if (auto xml = st.createXml())
        copyXmlToBinary (*xml, destData);
}

void TMDynamicEQAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* TMDynamicEQAudioProcessor::createEditor()
{
    return new TMDynamicEQAudioProcessorEditor (*this);
}

#ifndef TMDEQ_SNAPSHOT_TOOL
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TMDynamicEQAudioProcessor();
}
#endif
