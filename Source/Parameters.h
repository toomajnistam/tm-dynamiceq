#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs, ranges and defaults. Band DSP mirrors TM_DynamicEQ.jsfx v0.3.1.
// IDs are part of the saved state and host automation: never rename them.
// Plugins need a fixed parameter set, so there are 8 band slots; "bN_used" says whether a
// slot is active (added in v0.2.0; v0.1.0 had 4 always-present bands).
namespace tmdeq
{
constexpr int numBands = 8;
constexpr int numLegacyBands = 4; // bands that existed in v0.1.0 sessions

enum FilterType { bell = 0, lowShelf = 1, highShelf = 2 };
enum DynMode    { modeCut = 0, modeBoost = 1 };
enum AnalyzerMode { analyzerOff = 0, analyzerPost = 1, analyzerPre = 2 };

namespace pid
{
    inline constexpr const char* used      = "used";   // slot active (added / removed in the UI)
    inline constexpr const char* enable    = "enable"; // bypass switch of a used band
    inline constexpr const char* type      = "type";
    inline constexpr const char* freq      = "freq";
    inline constexpr const char* gain      = "gain";
    inline constexpr const char* q         = "q";
    inline constexpr const char* threshold = "threshold";
    inline constexpr const char* ratio     = "ratio";
    inline constexpr const char* attack    = "attack";
    inline constexpr const char* release   = "release";
    inline constexpr const char* range     = "range";
    inline constexpr const char* mode      = "mode";
    inline constexpr const char* outGain   = "out_gain";
    inline constexpr const char* analyzer  = "analyzer";
}

/** "b1_freq" etc. band is 0-based. */
inline juce::String bandParamID (int band, const char* name)
{
    return "b" + juce::String (band + 1) + "_" + name;
}

/** "315 Hz", "1.25 kHz", "12.5 kHz" */
inline juce::String formatFreq (double f)
{
    if (f < 999.5)
        return juce::String (juce::roundToInt (f)) + " Hz";
    return juce::String (f / 1000.0, f < 9995.0 ? 2 : 1) + " kHz";
}

/** "+3.5 dB", "0.0 dB", "-6.0 dB" */
inline juce::String formatDb (double v)
{
    return (v > 0.04 ? "+" : "") + juce::String (std::abs (v) < 0.05 ? 0.0 : v, 1) + " dB";
}

struct BandDefaults
{
    int type;
    float freq;
    float q;
};

// Per-slot defaults. Only band 1 is used by default (Bell 1 kHz, Q 1, 0 dB = transparent).
// The UI places a newly added band at a free frequency anyway; these spread the slots
// across the spectrum for hosts that switch a slot on via automation.
inline constexpr BandDefaults bandDefaults[numBands] = {
    { bell, 1000.0f, 1.0f },
    { bell,  250.0f, 1.0f },
    { bell, 4000.0f, 1.0f },
    { bell,  100.0f, 1.0f },
    { bell, 8000.0f, 1.0f },
    { bell,  500.0f, 1.0f },
    { bell, 2000.0f, 1.0f },
    { bell,   60.0f, 1.0f },
};

// Shared ranges (JSFX slider definitions)
namespace ranges
{
    inline constexpr float freqMin = 20.0f,    freqMax = 20000.0f;
    inline constexpr float gainMin = -18.0f,   gainMax = 18.0f;
    inline constexpr float qMin = 0.1f,        qMax = 10.0f;
    inline constexpr float thrMin = -60.0f,    thrMax = 0.0f,      thrDef = 0.0f;
    inline constexpr float ratioMin = 1.0f,    ratioMax = 20.0f,   ratioDef = 2.0f;
    inline constexpr float attMin = 0.1f,      attMax = 200.0f,    attDef = 10.0f;
    inline constexpr float relMin = 5.0f,      relMax = 2000.0f,   relDef = 100.0f;
    inline constexpr float rangeMin = 0.0f,    rangeMax = 24.0f,   rangeDef = 6.0f;
    inline constexpr float outMin = -18.0f,    outMax = 18.0f;
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace tmdeq
