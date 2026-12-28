cmake_minimum_required(VERSION 3.22)

project(SfiziosoAutosampler VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "macOS deployment target")

add_subdirectory(external/JUCE)

# Shared WebView UI build helper from sfizioso-player. Defines add_webview_ui().
include(${CMAKE_SOURCE_DIR}/external/sfizioso-player/cmake/AddWebviewUi.cmake)

# --- sfizioso SFZ engine (renders the test captures played back in the app) ---

set(SFIZZ_JACK       OFF CACHE BOOL "" FORCE)
set(SFIZZ_RENDER     OFF CACHE BOOL "" FORCE)
set(SFIZZ_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(SFIZZ_TESTS      OFF CACHE BOOL "" FORCE)
set(SFIZZ_DEMOS      OFF CACHE BOOL "" FORCE)
set(SFIZZ_DEVTOOLS   OFF CACHE BOOL "" FORCE)
set(SFIZZ_SHARED     OFF CACHE BOOL "" FORCE)

# Demote two warnings that newer Apple Clang elevates to errors inside sfizz's
# vendored deps (atomic_queue's `template`-without-arg-list and Abseil's use of
# the deprecated __is_trivially_relocatable builtin). Both are upstream issues
# in sfizz 1.2.3; harmless for our own code.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_options(
        -Wno-error=missing-template-arg-list-after-template-kw
        -Wno-deprecated-builtins)
endif()

add_subdirectory(external/sfizioso EXCLUDE_FROM_ALL)

# Shared libraries from sfizioso-player. As a subproject it defines only the
# libraries (sfzbundle, player_core, core_prefs) and the SFIZIOSO_UI_SHARED
# path. It skips the Sfizioso Player app and its own nested submodules, and uses
# the JUCE and sfizioso targets added above.
add_subdirectory(external/sfizioso-player)

# --- Autosampler standalone (drives a hardware synth or hosted VI through a programmed note matrix) ---

juce_add_plugin(SfiziosoAutosampler
    VERSION 0.1.0
    COMPANY_NAME "Patrizio Rullo"
    BUNDLE_ID com.patriziorullo.sfizioso-autosampler
    PLUGIN_MANUFACTURER_CODE PtRl
    PLUGIN_CODE Sfas
    FORMATS Standalone
    PRODUCT_NAME "Sfizioso Autosampler"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Sfizioso Autosampler needs audio input access to record your hardware synthesizer.")

target_sources(SfiziosoAutosampler PRIVATE
    src/autosampler/PluginProcessor.cpp
    src/autosampler/core/CaptureAnalyzer.cpp
    src/autosampler/core/NoteRange.cpp
    src/autosampler/core/SampleFilename.cpp
    src/autosampler/core/SfzExporter.cpp
    src/autosampler/core/SilenceDetector.cpp
    src/autosampler/core/SustainLoopAnalyzer.cpp
    src/autosampler/core/LoopCrossfadeBaker.cpp
    src/autosampler/core/EnvelopeAnalyzer.cpp
    src/core_shared/BundleWriter.cpp
    src/autosampler/core/SamplingController.cpp
    src/autosampler/io/SustainLoopFinder.cpp
    src/autosampler/io/EnvelopeFinder.cpp
    src/autosampler/io/StandaloneMidiSink.cpp
    src/autosampler/io/StandaloneAudioRecorder.cpp
    src/autosampler/io/HostedPluginEngine.cpp
    src/autosampler/io/HostedPluginMidiSink.cpp
    src/autosampler/io/HostedPluginAudioRecorder.cpp
    src/autosampler/io/SfizzTestPlayer.cpp)

target_include_directories(SfiziosoAutosampler PRIVATE src/autosampler src/core_shared)

target_compile_definitions(SfiziosoAutosampler PUBLIC
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_PLUGINHOST_AU=1
    JUCE_PLUGINHOST_VST3=1)

target_link_libraries(SfiziosoAutosampler
    PRIVATE
        juce::juce_audio_utils
        sfizioso::sfizioso
        sfizioso_player::sfzbundle
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- Build the React UI and embed it via juce_add_binary_data ----
add_webview_ui(
    TARGET      Autosampler
    UI_DIR      ${CMAKE_SOURCE_DIR}/src/autosampler/ui
    DATA_TARGET SfiziosoAutosamplerUiData
    ZIP_NAME    ui_autosampler.zip
    EXTRA_GLOBS ${SFIZIOSO_UI_SHARED}/*.ts
                ${SFIZIOSO_UI_SHARED}/*.tsx
                ${SFIZIOSO_UI_SHARED}/*.css)

target_sources(SfiziosoAutosampler PRIVATE
    src/autosampler/PluginEditor.cpp)
target_link_libraries(SfiziosoAutosampler PRIVATE SfiziosoAutosamplerUiData)
target_compile_definitions(SfiziosoAutosampler PUBLIC JUCE_WEB_BROWSER=1)

option(SFIZIOSO_AUTOSAMPLER_BUILD_TESTS "Build unit tests with Catch2" ON)
if(SFIZIOSO_AUTOSAMPLER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
