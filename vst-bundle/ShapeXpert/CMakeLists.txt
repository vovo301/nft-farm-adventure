cmake_minimum_required(VERSION 3.22)

project(ShapeXpert VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Clone JUCE (8.x) into ./JUCE before configuring, or pass -DJUCE_DIR=/path/to/JUCE.
set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" CACHE PATH "Path to JUCE")
if (NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE not found. Clone JUCE into ./JUCE or set -DJUCE_DIR=...")
endif()

option(SHAPEXPERT_BUILD_TESTS "Build the offline DSP/GUI test runner" OFF)

add_subdirectory(${JUCE_DIR} JUCE)

juce_add_plugin(ShapeXpert
    COMPANY_NAME "YourCompany"
    BUNDLE_ID com.yourcompany.shapexpert
    PLUGIN_MANUFACTURER_CODE YCmp
    PLUGIN_CODE EXpt
    FORMATS VST3
    PRODUCT_NAME "ShapeXpert"
    VST3_CATEGORIES Fx Dynamics
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

set(SHAPEXPERT_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_sources(ShapeXpert PRIVATE ${SHAPEXPERT_SOURCES})
juce_generate_juce_header(ShapeXpert)

target_compile_definitions(ShapeXpert PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(ShapeXpert PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

if (SHAPEXPERT_BUILD_TESTS)
    juce_add_console_app(ShapeXpertTests PRODUCT_NAME "ShapeXpertTests")
    target_sources(ShapeXpertTests PRIVATE Tests/TestRunner.cpp ${SHAPEXPERT_SOURCES})
    juce_generate_juce_header(ShapeXpertTests)
    target_include_directories(ShapeXpertTests PRIVATE Source)
    target_compile_definitions(ShapeXpertTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="ShapeXpert"
        JucePlugin_VersionString="${PROJECT_VERSION}"
    )
    target_link_libraries(ShapeXpertTests PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
endif()

