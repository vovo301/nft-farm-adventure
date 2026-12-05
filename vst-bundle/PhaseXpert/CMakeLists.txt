cmake_minimum_required(VERSION 3.22)

project(PhaseXpert VERSION 1.0.2)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Clone JUCE (8.x) into ./JUCE before configuring, or pass -DJUCE_DIR=/path/to/JUCE.
set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" CACHE PATH "Path to JUCE")
if (NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE not found. Clone JUCE into ./JUCE or set -DJUCE_DIR=...")
endif()

option(PHASEXPERT_BUILD_TESTS "Build the offline DSP/GUI test runner" OFF)

add_subdirectory(${JUCE_DIR} JUCE)

juce_add_plugin(PhaseXpert
    COMPANY_NAME "YourCompany"
    BUNDLE_ID com.yourcompany.phasexpert
    PLUGIN_MANUFACTURER_CODE YCmp
    PLUGIN_CODE PXpt
    FORMATS VST3
    PRODUCT_NAME "PhaseXpert"
    VST3_CATEGORIES Fx Tools
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

set(PHASEXPERT_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_sources(PhaseXpert PRIVATE ${PHASEXPERT_SOURCES})
juce_generate_juce_header(PhaseXpert)

target_compile_definitions(PhaseXpert PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(PhaseXpert PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

if (PHASEXPERT_BUILD_TESTS)
    juce_add_console_app(PhaseXpertTests PRODUCT_NAME "PhaseXpertTests")
    target_sources(PhaseXpertTests PRIVATE Tests/TestRunner.cpp ${PHASEXPERT_SOURCES})
    juce_generate_juce_header(PhaseXpertTests)
    target_include_directories(PhaseXpertTests PRIVATE Source)
    target_compile_definitions(PhaseXpertTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JucePlugin_Name="PhaseXpert"
        JucePlugin_VersionString="${PROJECT_VERSION}"
    )
    target_link_libraries(PhaseXpertTests PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
endif()


option(PHASEXPERT_BUILD_MEASURE "Alignment / symmetry measurement tool" OFF)
if (PHASEXPERT_BUILD_MEASURE)
    juce_add_console_app(PhaseXpertMeasure PRODUCT_NAME "PhaseXpertMeasure")
    target_sources(PhaseXpertMeasure PRIVATE Tests/Measure.cpp ${PHASEXPERT_SOURCES})
    juce_generate_juce_header(PhaseXpertMeasure)
    target_include_directories(PhaseXpertMeasure PRIVATE Source)
    target_compile_definitions(PhaseXpertMeasure PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JucePlugin_Name="PhaseXpert" JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(PhaseXpertMeasure PRIVATE juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
