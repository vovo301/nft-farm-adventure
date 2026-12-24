cmake_minimum_required(VERSION 3.22)

project(WaxXpert VERSION 1.5.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Clone JUCE (8.x) into ./JUCE before configuring, or pass -DJUCE_DIR=/path/to/JUCE.
set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" CACHE PATH "Path to JUCE")
if (NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE not found. Clone JUCE into ./JUCE or set -DJUCE_DIR=...")
endif()

option(WAXXPERT_BUILD_TESTS "Build the offline DSP/GUI test runner" OFF)

add_subdirectory(${JUCE_DIR} JUCE)

juce_add_plugin(WaxXpert
    COMPANY_NAME "YourCompany"
    BUNDLE_ID com.yourcompany.waxxpert
    PLUGIN_MANUFACTURER_CODE YCmp
    PLUGIN_CODE WxXp
    FORMATS VST3
    PRODUCT_NAME "WaxXpert"
    VST3_CATEGORIES Instrument Synth
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

set(WAXXPERT_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_sources(WaxXpert PRIVATE ${WAXXPERT_SOURCES})
juce_generate_juce_header(WaxXpert)

target_compile_definitions(WaxXpert PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(WaxXpert PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

if (WAXXPERT_BUILD_TESTS)
    juce_add_console_app(WaxXpertTests PRODUCT_NAME "WaxXpertTests")
    target_sources(WaxXpertTests PRIVATE Tests/TestRunner.cpp ${WAXXPERT_SOURCES})
    juce_generate_juce_header(WaxXpertTests)
    target_include_directories(WaxXpertTests PRIVATE Source)
    target_compile_definitions(WaxXpertTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="WaxXpert"
        JucePlugin_VersionString="${PROJECT_VERSION}"
    )
    target_link_libraries(WaxXpertTests PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
endif()

