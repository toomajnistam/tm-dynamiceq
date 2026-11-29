#include "Parameters.h"

namespace tmdeq
{
namespace
{
    // Logarithmic mapping (the JSFX GUI uses log mapping for freq, Q, ratio, attack, release).
    juce::NormalisableRange<float> logRange (float lo, float hi, float interval)
    {
        return juce::NormalisableRange<float> (
            lo, hi,
            [] (float s, float e, float n) { return s * std::pow (e / s, n); },
            [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); },
            [interval] (float s, float e, float v)
            {
                return juce::jlimit (s, e, std::round (v / interval) * interval);
            });
    }

    juce::NormalisableRange<float> linRange (float lo, float hi, float interval)
    {
        return juce::NormalisableRange<float> (lo, hi, interval);
    }

    juce::String freqToText (float v, int)
    {
        return formatFreq ((double) v);
    }

    float textToFreq (const juce::String& t)
    {
        auto v = t.retainCharacters ("0123456789.-").getFloatValue();
        if (t.containsIgnoreCase ("k"))
            v *= 1000.0f;
        return v;
    }

    juce::String signedDb (float v, int)
    {
        return formatDb ((double) v);
    }

    float parseNumber (const juce::String& t)
    {
        return t.retainCharacters ("0123456789.-").getFloatValue();
    }

    using Attr = juce::AudioParameterFloatAttributes;

    std::unique_ptr<juce::AudioParameterFloat> floatParam (const juce::String& id, const juce::String& name,
                                                           juce::NormalisableRange<float> range, float def,
                                                           std::function<juce::String (float, int)> toText,
                                                           std::function<float (const juce::String&)> fromText,
                                                           const juce::String& label, int versionHint = 1)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, versionHint }, name, range, def,
            Attr().withLabel (label)
                  .withStringFromValueFunction (std::move (toText))
                  .withValueFromStringFunction (std::move (fromText)));
    }
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace ranges;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (int b = 0; b < numBands; ++b)
    {
        const auto pre = "B" + juce::String (b + 1) + " ";
        const auto& d = bandDefaults[b];
        // AU version hints: params that did not exist in v0.1.0 get hint 2
        const int ver = b < numLegacyBands ? 1 : 2;

        auto group = std::make_unique<juce::AudioProcessorParameterGroup> (
            "band" + juce::String (b + 1), "Band " + juce::String (b + 1), "|");

        group->addChild (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { bandParamID (b, pid::used), 2 }, pre + "Used", b == 0));

        group->addChild (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { bandParamID (b, pid::enable), ver }, pre + "Enable", true));

        group->addChild (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { bandParamID (b, pid::type), ver }, pre + "Type",
            juce::StringArray { "Bell", "Low Shelf", "High Shelf" }, d.type));

        group->addChild (floatParam (bandParamID (b, pid::freq), pre + "Freq",
                                     logRange (freqMin, freqMax, 1.0f), d.freq, freqToText, textToFreq, "Hz", ver));

        group->addChild (floatParam (bandParamID (b, pid::gain), pre + "Gain",
                                     linRange (gainMin, gainMax, 0.1f), 0.0f, signedDb, parseNumber, "dB", ver));

        group->addChild (floatParam (bandParamID (b, pid::q), pre + "Q",
                                     logRange (qMin, qMax, 0.01f), d.q,
                                     [] (float v, int) { return juce::String (v, 2); }, parseNumber, "", ver));

        group->addChild (floatParam (bandParamID (b, pid::threshold), pre + "Threshold",
                                     linRange (thrMin, thrMax, 0.1f), thrDef,
                                     [] (float v, int) { return juce::String (v, 1) + " dB"; }, parseNumber, "dB", ver));

        group->addChild (floatParam (bandParamID (b, pid::ratio), pre + "Ratio",
                                     logRange (ratioMin, ratioMax, 0.1f), ratioDef,
                                     [] (float v, int) { return juce::String (v, 1) + ":1"; }, parseNumber, "", ver));

        group->addChild (floatParam (bandParamID (b, pid::attack), pre + "Attack",
                                     logRange (attMin, attMax, 0.1f), attDef,
                                     [] (float v, int) { return juce::String (v, 1) + " ms"; }, parseNumber, "ms", ver));

        group->addChild (floatParam (bandParamID (b, pid::release), pre + "Release",
                                     logRange (relMin, relMax, 1.0f), relDef,
                                     [] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; }, parseNumber, "ms", ver));

        group->addChild (floatParam (bandParamID (b, pid::range), pre + "Range",
                                     linRange (rangeMin, rangeMax, 0.1f), rangeDef,
                                     [] (float v, int) { return juce::String (v, 1) + " dB"; }, parseNumber, "dB", ver));

        group->addChild (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { bandParamID (b, pid::mode), ver }, pre + "Mode",
            juce::StringArray { "Cut", "Boost" }, modeCut));

        layout.add (std::move (group));
    }

    layout.add (floatParam (pid::outGain, "Output Gain", linRange (outMin, outMax, 0.1f), 0.0f,
                            signedDb, parseNumber, "dB"));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { pid::analyzer, 1 }, "Analyzer",
        juce::StringArray { "Off", "Post", "Pre" }, analyzerPost));

    return layout;
}

} // namespace tmdeq
