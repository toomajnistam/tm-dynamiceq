// Offscreen editor snapshot: runs some test audio through the processor so the analyzer
// and dynamic curves have content, then renders the editor to a PNG.
//
//   cmake -B build -DTMDEQ_BUILD_SNAPSHOT=ON && cmake --build build --target TMDEQ_Snapshot
//   ./build/TMDEQ_Snapshot_artefacts/<Config>/TMDEQ_Snapshot screenshot.png [scale]
//   ./build/TMDEQ_Snapshot_artefacts/<Config>/TMDEQ_Snapshot --selftest
//   ./build/TMDEQ_Snapshot_artefacts/<Config>/TMDEQ_Snapshot out.png 1 full   (all 8 bands)

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
void setParam (TMDynamicEQAudioProcessor& p, const juce::String& id, float value)
{
    if (auto* prm = p.apvts.getParameter (id))
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

void setBand (TMDynamicEQAudioProcessor& p, int b, int type, float freq, float gain, float q,
              float thr, float ratio, float range, int mode)
{
    using namespace tmdeq;
    setParam (p, bandParamID (b, pid::type), (float) type);
    setParam (p, bandParamID (b, pid::freq), freq);
    setParam (p, bandParamID (b, pid::gain), gain);
    setParam (p, bandParamID (b, pid::q), q);
    setParam (p, bandParamID (b, pid::threshold), thr);
    setParam (p, bandParamID (b, pid::ratio), ratio);
    setParam (p, bandParamID (b, pid::range), range);
    setParam (p, bandParamID (b, pid::mode), (float) mode);
}

// Minimal DSP / state checks:  TMDEQ_Snapshot --selftest
int runSelfTest()
{
    constexpr double sr = 48000.0;
    constexpr int block = 256;
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what, double value)
    {
        std::printf ("[%s] %s (%.6f)\n", ok ? "PASS" : "FAIL", what, value);
        if (! ok) ++failures;
    };

    auto runSine = [&] (TMDynamicEQAudioProcessor& p, double freq, double amp, double seconds)
    {
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        double ph = 0.0, peakIn = 0.0, peakOut = 0.0, maxDiff = 0.0;
        const int blocks = (int) (seconds * sr / block);
        for (int b = 0; b < blocks; ++b)
        {
            std::vector<float> in ((size_t) block);
            for (int i = 0; i < block; ++i)
            {
                in[(size_t) i] = (float) (amp * std::sin (ph));
                ph += 2.0 * juce::MathConstants<double>::pi * freq / sr;
                buf.setSample (0, i, in[(size_t) i]);
                buf.setSample (1, i, in[(size_t) i]);
            }
            p.processBlock (buf, midi);
            if (b > blocks / 2)
                for (int i = 0; i < block; ++i)
                {
                    peakIn = juce::jmax (peakIn, (double) std::abs (in[(size_t) i]));
                    peakOut = juce::jmax (peakOut, (double) std::abs (buf.getSample (0, i)));
                    maxDiff = juce::jmax (maxDiff, (double) std::abs (buf.getSample (0, i) - in[(size_t) i]));
                }
        }
        return std::array<double, 3> { peakIn, peakOut, maxDiff };
    };

    using namespace tmdeq;
    auto prepare = [&] (TMDynamicEQAudioProcessor& p)
    {
        p.setPlayConfigDetails (2, 2, sr, block);
        p.prepareToPlay (sr, block);
    };
    auto gainAt = [&] (TMDynamicEQAudioProcessor& p, double freq, double seconds = 1.0)
    {
        const auto r = runSine (p, freq, 0.1, seconds);
        return 20.0 * std::log10 (r[1] / r[0]);
    };
    auto usedMask = [] (TMDynamicEQAudioProcessor& p)
    {
        int m = 0;
        for (int b = 0; b < numBands; ++b)
            m |= p.isBandUsed (b) ? (1 << b) : 0;
        return m;
    };
    // use only band `b` (slot 0..7)
    auto soloBand = [] (TMDynamicEQAudioProcessor& p, int b)
    {
        for (int i = 0; i < numBands; ++i)
            setParam (p, bandParamID (i, pid::used), i == b ? 1.0f : 0.0f);
    };

    {
        TMDynamicEQAudioProcessor p;
        prepare (p);
        check (p.getNumUsedBands() == 1 && p.isBandUsed (0), "default state: only band 1 used", p.getNumUsedBands());
        const auto r = runSine (p, 1000.0, 0.1, 1.0);
        check (r[2] < 1e-5, "defaults are transparent at -20 dBFS (max |out-in|)", r[2]);
        const auto r2 = runSine (p, 120.0, 0.5, 1.0);
        check (r2[2] < 1e-5, "defaults are transparent at -6 dBFS, 120 Hz", r2[2]);
        check (p.getLatencySamples() == 0, "reports 0 latency", p.getLatencySamples());
    }
    {
        TMDynamicEQAudioProcessor p;
        soloBand (p, 1);
        setBand (p, 1, bell, 1000.0f, 6.0f, 1.0f, 0.0f, 2.0f, 6.0f, modeCut);
        prepare (p);
        const double db = gainAt (p, 1000.0);
        check (std::abs (db - 6.0) < 0.1, "static bell +6 dB at centre", db);
    }
    {
        TMDynamicEQAudioProcessor p;
        soloBand (p, 1);
        // dynamic cut: threshold -40, ratio 20, range 9 -> sine at -20 dBFS in band should hit the range limit
        setBand (p, 1, bell, 1000.0f, 0.0f, 1.0f, -40.0f, 20.0f, 9.0f, modeCut);
        prepare (p);
        const double db = gainAt (p, 1000.0, 1.5);
        check (std::abs (db + 9.0) < 0.5, "dynamic cut limited by range (-9 dB)", db);
        check (std::abs (p.dynGainDb[1].load() + 9.0f) < 0.01f, "exposed dyn gain = -9 dB", p.dynGainDb[1].load());
    }
    {
        // unused band with gain set must not be processed
        TMDynamicEQAudioProcessor p;
        setBand (p, 5, bell, 1000.0f, 12.0f, 1.0f, 0.0f, 2.0f, 6.0f, modeCut);
        prepare (p);
        const auto r = runSine (p, 1000.0, 0.1, 1.0);
        check (r[2] < 1e-5, "unused band (+12 dB set) is not processed", r[2]);
    }
    {
        // add / undo / redo / remove
        TMDynamicEQAudioProcessor p;
        prepare (p);
        const int nb = p.addBand (2000.0f, 6.0f);
        check (nb == 1 && p.getNumUsedBands() == 2, "addBand activates next free slot (band 2)", nb);
        const float f = p.apvts.getRawParameterValue (bandParamID (1, pid::freq))->load();
        check (std::abs (f - 2000.0f) < 0.5f, "added band sits at requested freq", f);
        const double db = gainAt (p, 2000.0);
        check (std::abs (db - 6.0) < 0.1, "added band +6 dB at 2 kHz", db);

        p.undoManager.undo();
        check (usedMask (p) == 1, "undo removes the added band", usedMask (p));
        const auto r = runSine (p, 2000.0, 0.1, 1.0);
        check (r[2] < 1e-5, "after undo the plugin is transparent again", r[2]);
        p.undoManager.redo();
        check (usedMask (p) == 3, "redo brings it back", usedMask (p));

        const float ff = p.findFreeFrequency();
        check (ff > 20.0f && std::abs (std::log (ff / 1000.0f)) > 0.3f && std::abs (std::log (ff / 2000.0f)) > 0.3f,
               "findFreeFrequency avoids used bands", ff);

        p.removeBand (0);
        check (usedMask (p) == 2, "removeBand(1) leaves only band 2", usedMask (p));
        p.undoManager.undo();
        check (usedMask (p) == 3, "undo of remove", usedMask (p));

        int added = 0;
        while (p.addBand (p.findFreeFrequency()) >= 0 && added < 20) ++added;
        check (p.getNumUsedBands() == numBands && added == numBands - 2, "fills up to 8 bands, then refuses", p.getNumUsedBands());

        // a re-added slot starts from defaults (previous settings don't leak)
        setParam (p, bandParamID (4, pid::threshold), -50.0f);
        p.removeBand (4);
        const int again = p.addBand (500.0f);
        const float thr = p.apvts.getRawParameterValue (bandParamID (4, pid::threshold))->load();
        check (again == 4 && std::abs (thr - ranges::thrDef) < 0.01f, "re-added band starts from defaults", thr);
    }
    {
        // new-format state round trip
        TMDynamicEQAudioProcessor a, b;
        a.addBand (3456.0f, -3.0f);
        setParam (a, pid::outGain, -4.5f);
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        const float f = b.apvts.getRawParameterValue (bandParamID (1, pid::freq))->load();
        const float o = b.apvts.getRawParameterValue (pid::outGain)->load();
        check (std::abs (f - 3456.0f) < 0.5f && std::abs (o + 4.5f) < 0.01f && usedMask (b) == 3,
               "state save/restore round trip (incl. used bands)", f);
    }
    {
        // v0.1.0 session: no bN_used and no b5..b8 params -> bands 1-4 used, 5-8 unused
        TMDynamicEQAudioProcessor a;
        setBand (a, 0, lowShelf, 100.0f, 0.0f, 0.71f, 0.0f, 2.0f, 6.0f, modeCut);
        setBand (a, 1, bell, 400.0f, 0.0f, 1.0f, 0.0f, 2.0f, 6.0f, modeCut);
        setBand (a, 2, bell, 2000.0f, 6.0f, 1.0f, 0.0f, 2.0f, 6.0f, modeCut);
        setBand (a, 3, highShelf, 8000.0f, 0.0f, 0.71f, 0.0f, 2.0f, 6.0f, modeCut);
        auto st = a.apvts.copyState();
        for (int i = st.getNumChildren(); --i >= 0;)
        {
            const auto id = st.getChild (i).getProperty ("id").toString();
            if (id.endsWith ("_used") || id.startsWith ("b5_") || id.startsWith ("b6_") || id.startsWith ("b7_") || id.startsWith ("b8_"))
                st.removeChild (i, nullptr);
        }
        juce::MemoryBlock mb;
        a.copyXmlToBinary (*st.createXml(), mb);

        TMDynamicEQAudioProcessor b;
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        check (usedMask (b) == 0x0f, "v0.1.0 state loads with bands 1-4 used, 5-8 unused", usedMask (b));
        const int t0 = (int) b.apvts.getRawParameterValue (bandParamID (0, pid::type))->load();
        check (t0 == lowShelf, "v0.1.0 band settings preserved", t0);
        prepare (b);
        const double db = gainAt (b, 2000.0);
        check (std::abs (db - 6.0) < 0.15, "v0.1.0 state sounds the same (+6 dB bell at 2 kHz)", db);
    }
    std::printf ("%s\n", failures == 0 ? "ALL PASSED" : "FAILURES");
    return failures == 0 ? 0 : 1;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    if (argc > 1 && juce::String (argv[1]) == "--selftest")
        return runSelfTest();

    const juce::File outFile (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1])
                                       : juce::File::getCurrentWorkingDirectory().getChildFile ("screenshot.png"));
    const float scale = argc > 2 ? (float) std::atof (argv[2]) : 1.0f;

    constexpr double sr = 48000.0;
    constexpr int block = 512;

    auto proc = std::make_unique<TMDynamicEQAudioProcessor>();
    proc->setPlayConfigDetails (2, 2, sr, block);
    proc->prepareToPlay (sr, block);

    // demo: two bands (band 2 added like the "+" button would), band 2 being dragged
    setBand (*proc, 0, tmdeq::bell, 300.0f, 0.0f, 1.2f, -42.0f, 4.0f, 12.0f, tmdeq::modeCut);
    const int added = proc->addBand (3150.0f, 4.5f);
    setBand (*proc, added, tmdeq::bell, 3150.0f, 4.5f, 0.9f, -70.0f, 3.0f, 3.0f, tmdeq::modeBoost);

    // layout check with all 8 bands:  TMDEQ_Snapshot out.png 1 full
    if (argc > 3 && juce::String (argv[3]) == "full")
        for (float g : { 3.0f, -4.0f, 2.0f, -2.5f, 5.0f, -6.0f })
            proc->addBand (proc->findFreeFrequency(), g);

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditorIfNeeded());
    auto* editor = dynamic_cast<TMDynamicEQAudioProcessorEditor*> (ed.get());
    if (editor == nullptr)
        return 1;

    editor->setSize (juce::roundToInt (1100 * scale), juce::roundToInt (620 * scale));
    editor->getView().selectBand (added);
    editor->getView().getDisplay().previewNodeReadout (added, true); // drag readout + guide

    // pink-ish noise + a low tone + a 300 Hz tone
    juce::Random rng (1234);
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, phase1 = 0, phase2 = 0;
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;

    const int totalBlocks = (int) (2.5 * sr / block);
    for (int blk = 0; blk < totalBlocks; ++blk)
    {
        for (int i = 0; i < block; ++i)
        {
            const double white = rng.nextDouble() * 2.0 - 1.0;
            b0 = 0.99886 * b0 + white * 0.0555179; b1 = 0.99332 * b1 + white * 0.0750759;
            b2 = 0.96900 * b2 + white * 0.1538520; b3 = 0.86650 * b3 + white * 0.3104856;
            b4 = 0.55000 * b4 + white * 0.5329522; b5 = -0.7616 * b5 - white * 0.0168980;
            const double pink = (b0 + b1 + b2 + b3 + b4 + b5 + b6 + white * 0.5362) * 0.11;
            b6 = white * 0.115926;
            phase1 += 2.0 * juce::MathConstants<double>::pi * 95.0 / sr;
            phase2 += 2.0 * juce::MathConstants<double>::pi * 310.0 / sr;
            const double s = 0.35 * pink + 0.25 * std::sin (phase1) + 0.12 * std::sin (phase2);
            buf.setSample (0, i, (float) s);
            buf.setSample (1, i, (float) (s * 0.95));
        }
        proc->processBlock (buf, midi);
        if (blk % 3 == 0)
            editor->tick();
    }
    editor->tick();

    const auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    outFile.deleteFile();
    juce::FileOutputStream os (outFile);
    if (! os.openedOk() || ! juce::PNGImageFormat().writeImageToStream (img, os))
    {
        std::fprintf (stderr, "could not write %s\n", outFile.getFullPathName().toRawUTF8());
        return 1;
    }
    os.flush();
    std::printf ("wrote %s (%dx%d)\n", outFile.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());

    ed.reset();
    proc.reset();
    return 0;
}
