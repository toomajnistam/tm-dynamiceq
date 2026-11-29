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
        p.used      = get (pid::used);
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
        wasActive[i] = false;
    }
    outSm.reset (sampleRate, smoothSeconds);
    outSm.setCurrentAndTargetValue (std::pow (10.0, (double) outGainParam->load() / 20.0));
    dynNow.fill (0.0);

    // the feed's sample counter keeps running; the UI resyncs at the next block
    needsResync.store (true);
}

// Publishes one visual snapshot for the samples since the last one (audio thread).
void TMDynamicEQAudioProcessor::emitChunk()
{
    tmdeq::VisualFeed::Snapshot s;
    s.endPos = feedPos;
    s.length = chunkCount;
    s.flags = chunkFlags;
    s.projPos = chunkProj;
    for (int b = 0; b < numBands; ++b)
    {
        const auto i = (size_t) b;
        s.dyn[i] = bandOn[i] ? (float) dynNow[i] : 0.0f;
        s.det[i] = bandOn[i] ? (float) (20.0 * std::log10 (state[i].env + 0.000000001)) : -180.0f;
    }
    s.peak = { chunkPeak[0], chunkPeak[1] };
    visualFeed.pushSnapshot (s);
    visualFeed.publish (feedPos);

    chunkCount = 0;
    chunkPeak[0] = chunkPeak[1] = 0.0f;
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

    // ---- transport (for playback-aligned visuals; never affects the audio) ----
    bool playing = false, hasTransport = false;
    double blockProj = -1.0;
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
        {
            hasTransport = true;
            playing = pos->getIsPlaying() || pos->getIsRecording();
            if (const auto t = pos->getTimeInSamples())
                blockProj = (double) *t;
        }

    const bool jumped = playing && blockProj >= 0.0 && expectedProj >= 0.0
                        && std::abs (blockProj - expectedProj) > 2.0 * n + 2048.0;
    const bool stopped = lastPlaying && ! playing;
    const bool reset = needsResync.exchange (false);
    if (playing != lastPlaying || jumped || reset)
    {
        if (chunkCount > 0)
            emitChunk(); // chunks never straddle a transport change
        // Rendered-ahead audio is thrown away by the host on stop, so the UI restarts from here.
        // (A loop / seek while playing is *not* a resync point: with anticipative processing
        // the audio before it is still going to be heard.)
        if (stopped || reset)
            visualFeed.markDiscontinuity (feedPos, juce::Time::getMillisecondCounterHiRes());
    }
    lastPlaying = playing;
    expectedProj = playing && blockProj >= 0.0 ? blockProj + n : -1.0;
    visualFeed.setBlockSize (n);
    const int feedFlags = (playing ? tmdeq::VisualFeed::flagPlaying : 0)
                        | (hasTransport ? tmdeq::VisualFeed::flagHasTransport : 0);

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
        k.en    = p.used->load() > 0.5f && p.enable->load() > 0.5f;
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

        // a band that (re)starts processing begins from clean filter state at its own
        // settings instead of sweeping from wherever the slot was last left
        if (k.en && ! wasActive[i])
        {
            state[i] = BandState {};
            freqSm[i].setCurrentAndTargetValue (freqSm[i].getTargetValue());
            qSm[i].setCurrentAndTargetValue (qSm[i].getTargetValue());
            gainSm[i].setCurrentAndTargetValue (gainSm[i].getTargetValue());
        }
        wasActive[i] = k.en;
        bandOn[i] = k.en;
    }
    outSm.setTargetValue (std::pow (10.0, (double) outGainParam->load() / 20.0));
    const int anMode = (int) std::lround (analyzerParam->load());

    auto& dyn = dynNow;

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

        // ---- visual feed: analyzer sample + per-chunk meter snapshot ----
        if (chunkCount == 0)
        {
            chunkFlags = feedFlags;
            chunkProj = playing && blockProj >= 0.0 ? blockProj + s : -1.0;
        }
        chunkPeak[0] = juce::jmax (chunkPeak[0], (float) std::abs (oL));
        chunkPeak[1] = juce::jmax (chunkPeak[1], (float) std::abs (oR));
        visualFeed.writeAnalyzer (feedPos++, (float) (anMode == analyzerPre ? det : 0.5 * (oL + oR)));
        if (++chunkCount == visualChunk)
            emitChunk();
    }

    visualFeed.publish (feedPos);

    for (int b = 0; b < numBands; ++b)
    {
        const auto i = (size_t) b;
        dynGainDb[i].store ((float) dyn[i]);
        detLevelDb[i].store (bp[i].en ? (float) (20.0 * std::log10 (state[i].env + 0.000000001)) : -180.0f);
    }
}

static const juce::Identifier uiWidthID { "uiWidth" }, uiHeightID { "uiHeight" };

void TMDynamicEQAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto st = apvts.copyState();
    if (uiWidth.load() > 0 && uiHeight.load() > 0)
    {
        st.setProperty (uiWidthID, uiWidth.load(), nullptr);
        st.setProperty (uiHeightID, uiHeight.load(), nullptr);
    }
    if (auto xml = st.createXml())
        copyXmlToBinary (*xml, destData);
}

void TMDynamicEQAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);

    // editor size (not a parameter). Sessions without it keep the default size. While the editor
    // is open its current size wins (e.g. a host undo restoring an older state).
    if (tree.hasProperty (uiWidthID) && tree.hasProperty (uiHeightID) && getActiveEditor() == nullptr)
    {
        uiWidth.store ((int) tree.getProperty (uiWidthID));
        uiHeight.store ((int) tree.getProperty (uiHeightID));
    }
    tree.removeProperty (uiWidthID, nullptr);
    tree.removeProperty (uiHeightID, nullptr);

    // v0.1.0 sessions have no "bN_used": they always ran 4 bands, so mark bands 1-4 used
    // (slots 5-8 are missing too and fall back to their defaults = unused).
    bool hasUsed = false;
    for (const auto& child : tree)
        hasUsed = hasUsed || child.getProperty ("id").toString().endsWith (juce::String ("_") + pid::used);

    if (! hasUsed)
        for (int b = 0; b < numLegacyBands; ++b)
        {
            juce::ValueTree prm ("PARAM");
            prm.setProperty ("id", bandParamID (b, pid::used), nullptr);
            prm.setProperty ("value", 1.0f, nullptr);
            tree.appendChild (prm, nullptr);
        }

    apvts.replaceState (tree);
}

//============================================================================== bands
bool TMDynamicEQAudioProcessor::isBandUsed (int band) const
{
    return band >= 0 && band < numBands && params[(size_t) band].used->load() > 0.5f;
}

int TMDynamicEQAudioProcessor::getNumUsedBands() const
{
    int n = 0;
    for (int b = 0; b < numBands; ++b)
        n += isBandUsed (b) ? 1 : 0;
    return n;
}

float TMDynamicEQAudioProcessor::findFreeFrequency() const
{
    // widest gap on a log axis between 30 Hz, the used bands and 16 kHz
    std::vector<double> pts { std::log (30.0), std::log (16000.0) };
    for (int b = 0; b < numBands; ++b)
        if (isBandUsed (b))
            pts.push_back (std::log (juce::jlimit (30.0, 16000.0, (double) params[(size_t) b].freq->load())));
    std::sort (pts.begin(), pts.end());

    double best = 0.0, at = std::log (1000.0);
    for (size_t i = 1; i < pts.size(); ++i)
        if (pts[i] - pts[i - 1] > best + 1e-9)
        {
            best = pts[i] - pts[i - 1];
            at = 0.5 * (pts[i] + pts[i - 1]);
        }

    if (pts.size() == 2)
        at = std::log (1000.0); // nothing used: start in the middle

    // round to 2 significant digits so the readout looks tidy (e.g. 140 Hz, 4.5 kHz)
    const double f = std::exp (at);
    const double mag = std::pow (10.0, std::floor (std::log10 (f)) - 1.0);
    return (float) (std::round (f / mag) * mag);
}

void TMDynamicEQAudioProcessor::setParamFromUi (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

int TMDynamicEQAudioProcessor::addBand (float freqHz, float gainDb)
{
    int slot = -1;
    for (int b = 0; b < numBands && slot < 0; ++b)
        if (! isBandUsed (b))
            slot = b;
    if (slot < 0)
        return -1;

    juce::ignoreUnused (apvts.copyState()); // earlier edits stay in their own undo step
    undoManager.beginNewTransaction ("Add band");

    // fresh band: every setting back to its default, then the requested position
    for (const char* name : { pid::type, pid::q, pid::threshold, pid::ratio, pid::attack,
                              pid::release, pid::range, pid::mode })
        if (auto* p = apvts.getParameter (bandParamID (slot, name)))
            setParamFromUi (p->getParameterID(), p->convertFrom0to1 (p->getDefaultValue()));

    setParamFromUi (bandParamID (slot, pid::type), (float) bell);
    setParamFromUi (bandParamID (slot, pid::q), 1.0f);
    setParamFromUi (bandParamID (slot, pid::freq), juce::jlimit (ranges::freqMin, ranges::freqMax, std::round (freqHz)));
    setParamFromUi (bandParamID (slot, pid::gain), juce::jlimit (ranges::gainMin, ranges::gainMax, std::round (gainDb * 10.0f) / 10.0f));
    setParamFromUi (bandParamID (slot, pid::enable), 1.0f);
    setParamFromUi (bandParamID (slot, pid::used), 1.0f);

    // push the values into the state tree now so all of them land in this undo step
    // (APVTS otherwise flushes on its timer, possibly after another transaction began)
    juce::ignoreUnused (apvts.copyState());
    undoManager.beginNewTransaction();
    return slot;
}

void TMDynamicEQAudioProcessor::removeBand (int band)
{
    if (! isBandUsed (band))
        return;

    juce::ignoreUnused (apvts.copyState());
    undoManager.beginNewTransaction ("Remove band");
    setParamFromUi (bandParamID (band, pid::used), 0.0f);
    juce::ignoreUnused (apvts.copyState());
    undoManager.beginNewTransaction();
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
