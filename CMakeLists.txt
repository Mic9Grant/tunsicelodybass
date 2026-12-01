# © 2026 Danvion Michael Grant — all rights reserved
cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(TunsicelodyBass VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(BUILD_HOST_TEST "Build the offline test programs" OFF)
option(DMG_MINIMAL_LINUX_DEPS "Linux test builds without ALSA/Xrandr/Xinerama/Xcursor headers" OFF)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(TunsicelodyBass
    PRODUCT_NAME "Tunsicelody Double Bass"
    COMPANY_NAME "Danvion Michael Grant"
    COMPANY_COPYRIGHT "Copyright (c) 2026 Danvion Michael Grant - all rights reserved"
    BUNDLE_ID com.dmgrant.tunsicelodybass
    PLUGIN_MANUFACTURER_CODE Dmgr
    PLUGIN_CODE Tdbs
    FORMATS VST3 AU Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(TunsicelodyBassAssets SOURCES Assets/background.jpg)

target_sources(TunsicelodyBass PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

set(DMG_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

if(DMG_MINIMAL_LINUX_DEPS)
    list(APPEND DMG_DEFINITIONS JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
endif()

target_compile_definitions(TunsicelodyBass PUBLIC ${DMG_DEFINITIONS})

target_link_libraries(TunsicelodyBass
    PRIVATE
        TunsicelodyBassAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(BUILD_HOST_TEST)
    add_executable(EngineTest Tests/EngineTest.cpp)

    juce_add_console_app(HostTest PRODUCT_NAME "TunsicelodyHostTest")
    target_sources(HostTest PRIVATE
        Tests/HostTest.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
    target_include_directories(HostTest PRIVATE Source)
    target_compile_definitions(HostTest PRIVATE
        ${DMG_DEFINITIONS}
        JucePlugin_Name="Tunsicelody Double Bass"
        JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(HostTest PRIVATE
        TunsicelodyBassAssets
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()
