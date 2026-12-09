cmake_minimum_required(VERSION 3.22)

project(LumaMuMidiEditor VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE)
    # Universal binary (Apple Silicon + Intel)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()
if(MSVC)
    # Static runtime: the VST3 does not need the VC++ redistributable
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# JUCE 8 (AGPLv3): -DJUCE_DIR=/path/to/JUCE (e.g. /Applications/JUCE), else
# deps/JUCE (a clone, as the CI makes), else downloaded.
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE 8 checkout (optional)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/deps/JUCE/CMakeLists.txt)
    add_subdirectory(deps/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.17-security
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

option(LUMA_COPY_PLUGINS "Copy the built plugins to the user's plug-in folders" ON)

juce_add_plugin(LumaMuEditor
    PRODUCT_NAME "Luma-mu MIDI Editor"
    COMPANY_NAME "Deftaudio"
    COMPANY_WEBSITE "https://deftaudio.com/lumamu"
    BUNDLE_ID com.deftaudio.lumamumidieditor
    PLUGIN_MANUFACTURER_CODE Dfta
    PLUGIN_CODE LmuE
    DESCRIPTION "Editor for the Luma-mu MIDI firmware: samples, bass, drum synths, presets"
    FORMATS AU VST3 Standalone
    # An instrument (silent), so it fits every DAW: Ableton Live has no slot for MIDI-only plugins
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    VST3_CATEGORIES Instrument Tools
    NEEDS_WEBVIEW2 TRUE
    COPY_PLUGIN_AFTER_BUILD ${LUMA_COPY_PLUGINS})

# The editor page (editor/: the web editor of the Luma-mu MIDI firmware, see
# tools/sync_editor.sh) plus the plugin's host script
juce_add_binary_data(LumaMuEditorWeb
    SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/editor/index.html
        ${CMAKE_CURRENT_SOURCE_DIR}/editor/luma_midi.js
        ${CMAKE_CURRENT_SOURCE_DIR}/web/juce_host.js)

target_sources(LumaMuEditor PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/WebResources.cpp)

target_compile_definitions(LumaMuEditor PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(LumaMuEditor
    PRIVATE LumaMuEditorWeb juce::juce_audio_utils juce::juce_audio_devices juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Tests: routing, state, served page; on macOS also a fake Luma-mu on virtual MIDI ports
juce_add_console_app(LumaMuEditorTests PRODUCT_NAME "LumaMuEditorTests")
target_sources(LumaMuEditorTests PRIVATE
    Source/PluginProcessor.cpp
    Source/WebResources.cpp
    Tests/Tests.cpp)
target_compile_definitions(LumaMuEditorTests PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 LUMA_NO_EDITOR=1 JUCE_MODAL_LOOPS_PERMITTED=1
    JucePlugin_Name="Luma-mu MIDI Editor")
target_link_libraries(LumaMuEditorTests
    PRIVATE LumaMuEditorWeb juce::juce_audio_processors juce::juce_audio_devices
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

enable_testing()
add_test(NAME LumaMuEditorTests COMMAND LumaMuEditorTests)
