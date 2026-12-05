cmake_minimum_required(VERSION 3.22)

project(DriveXpert VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Clone JUCE (8.x) into ./JUCE before configuring, or pass -DJUCE_DIR=/path/to/JUCE.
set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" CACHE PATH "Path to JUCE")
if (NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE not found. Clone JUCE into ./JUCE or set -DJUCE_DIR=...")
endif()

option(DRIVEXPERT_BUILD_TESTS "Build the offline DSP/GUI test runner" OFF)

add_subdirectory(${JUCE_DIR} JUCE)

juce_add_plugin(DriveXpert
    COMPANY_NAME "YourCompany"
    BUNDLE_ID com.yourcompany.drivexpert
    PLUGIN_MANUFACTURER_CODE YCmp
    PLUGIN_CODE DXpt
    FORMATS VST3
    PRODUCT_NAME "DriveXpert"
    VST3_CATEGORIES Fx Distortion
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

set(DRIVEXPERT_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_sources(DriveXpert PRIVATE ${DRIVEXPERT_SOURCES})
juce_generate_juce_header(DriveXpert)

target_compile_definitions(DriveXpert PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(DriveXpert PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

if (DRIVEXPERT_BUILD_TESTS)
    juce_add_console_app(DriveXpertTests PRODUCT_NAME "DriveXpertTests")
    target_sources(DriveXpertTests PRIVATE Tests/TestRunner.cpp ${DRIVEXPERT_SOURCES})
    juce_generate_juce_header(DriveXpertTests)
    target_include_directories(DriveXpertTests PRIVATE Source)
    target_compile_definitions(DriveXpertTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="DriveXpert"
        JucePlugin_VersionString="${PROJECT_VERSION}"
    )
    target_link_libraries(DriveXpertTests PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
endif()

