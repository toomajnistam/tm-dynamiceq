#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs, ranges and defaults. Mirrors the sliders of TM_DynamicEQ.jsfx v0.3.1.
// IDs are part of the saved state and host automation: never rename them.
namespace tmdeq
{
constexpr int numBands = 4;

enum FilterType { bell = 0, lowShelf = 1, highShelf = 2 };
enum DynMode    { modeCut = 0, modeBoost = 1 };
enum AnalyzerMode { analyzerOff = 0, analyzerPost = 1, analyzerPre = 2 };

namespace pid
{
    inline constexpr const char* enable    = "enable";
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

struct BandDefaults
{
    int type;
    float freq;
    float q;
};

// Per-band defaults from the JSFX (other per-band defaults are shared).
inline constexpr BandDefaults bandDefaults[numBands] = {
    { lowShelf,   100.0f, 0.71f },
    { bell,       400.0f, 1.0f  },
    { bell,      2000.0f, 1.0f  },
    { highShelf, 8000.0f, 0.71f },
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
