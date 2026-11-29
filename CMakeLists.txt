cmake_minimum_required(VERSION 3.22)

# Must be set before project() to take effect.
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

project(TMDynamicEQ VERSION 0.2.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(TMDEQ_BUILD_SNAPSHOT "Build the offscreen editor snapshot tool (tools/Snapshot.cpp)" OFF)

# ---------------------------------------------------------------- JUCE
# Pinned JUCE release. To use a local checkout instead of downloading:
#   cmake -B build -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.9
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------- resources
juce_add_binary_data(TMDEQ_Fonts
    HEADER_NAME BinaryData.h
    NAMESPACE   BinaryData
    SOURCES
        Resources/fonts/InterLight.otf
        Resources/fonts/InterRegular.otf
        Resources/fonts/InterMedium.otf
)
set_target_properties(TMDEQ_Fonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(TMDEQ_SOURCES
    Source/Parameters.cpp
    Source/PluginProcessor.cpp
    Source/LookAndFeel.cpp
    Source/Components.cpp
    Source/ResponseDisplay.cpp
    Source/VisualSync.cpp
    Source/ReaperHost.cpp
    Source/PluginEditor.cpp
)

set(TMDEQ_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_MODAL_LOOPS_PERMITTED=0
)

# ---------------------------------------------------------------- plugin
juce_add_plugin(TMDynamicEQ
    COMPANY_NAME                "TM"
    PLUGIN_MANUFACTURER_CODE    Tmnf
    PLUGIN_CODE                 Tdeq
    FORMATS                     VST3 AU
    PRODUCT_NAME                "TM Dynamic EQ"
    BUNDLE_ID                   com.tm.dynamiceq
    VERSION                     ${PROJECT_VERSION}
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx EQ Dynamics
    AU_MAIN_TYPE                kAudioUnitType_Effect
)

target_sources(TMDynamicEQ PRIVATE ${TMDEQ_SOURCES})
target_include_directories(TMDynamicEQ PRIVATE Source)
target_compile_definitions(TMDynamicEQ PUBLIC ${TMDEQ_DEFINITIONS})

target_link_libraries(TMDynamicEQ
    PRIVATE
        TMDEQ_Fonts
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# ---------------------------------------------------------------- snapshot tool (optional)
# Renders the editor offscreen to a PNG:  TMDEQ_Snapshot out.png
if(TMDEQ_BUILD_SNAPSHOT)
    juce_add_console_app(TMDEQ_Snapshot PRODUCT_NAME "TMDEQ_Snapshot")
    target_sources(TMDEQ_Snapshot PRIVATE tools/Snapshot.cpp ${TMDEQ_SOURCES})
    target_include_directories(TMDEQ_Snapshot PRIVATE Source)
    target_compile_definitions(TMDEQ_Snapshot PRIVATE ${TMDEQ_DEFINITIONS} TMDEQ_SNAPSHOT_TOOL=1)
    target_link_libraries(TMDEQ_Snapshot
        PRIVATE
            TMDEQ_Fonts
            juce::juce_audio_processors
            juce::juce_dsp
            juce::juce_gui_extra
        PUBLIC
            juce::juce_recommended_config_flags
    )
endif()
