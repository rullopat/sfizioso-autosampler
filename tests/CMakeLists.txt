include(FetchContent)

FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.5.4
)
FetchContent_MakeAvailable(Catch2)

add_executable(SfiziosoAutosamplerTests
    core/AuditionSchedulerTests.cpp
    core/BundleWriterTests.cpp
    core/CaptureAnalyzerTests.cpp
    core/InputGainTests.cpp
    core/NoteRangeTests.cpp
    core/SilenceDetectorTests.cpp
    core/SfzExporterTests.cpp
    core/SustainLoopAnalyzerTests.cpp
    core/LoopCrossfadeBakerTests.cpp
    core/EnvelopeAnalyzerTests.cpp
    player_core/PlayerEngineMpeTests.cpp
    player_core/PlayerEngineSampleReaderTests.cpp
    ${CMAKE_SOURCE_DIR}/src/autosampler/core/CaptureAnalyzer.cpp
    ${CMAKE_SOURCE_DIR}/src/autosampler/core/NoteRange.cpp
    ${CMAKE_SOURCE_DIR}/src/autosampler/core/SampleFilename.cpp
    ${CMAKE_SOURCE_DIR}/src/autosampler/core/SfzExporter.cpp
    ${CMAKE_SOURCE_DIR}/src/autosampler/core/SilenceDetector.cpp
    ${CMAKE_SOURCE_DIR}/src/autosampler/core/SustainLoopAnalyzer.cpp
    ${CMAKE_SOURCE_DIR}/src/autosampler/core/LoopCrossfadeBaker.cpp
    ${CMAKE_SOURCE_DIR}/src/autosampler/core/EnvelopeAnalyzer.cpp
    ${CMAKE_SOURCE_DIR}/src/core_shared/BundleWriter.cpp
    ${CMAKE_SOURCE_DIR}/src/autosampler/io/SustainLoopFinder.cpp
    ${CMAKE_SOURCE_DIR}/src/autosampler/io/EnvelopeFinder.cpp)

target_include_directories(SfiziosoAutosamplerTests PRIVATE
    ${CMAKE_SOURCE_DIR}/src/autosampler
    ${CMAKE_SOURCE_DIR}/src/core_shared
    ${CMAKE_SOURCE_DIR}/external/sfizioso/src)

# player_core brings in juce::juce_audio_processors transitively (PUBLIC)
# and sfizioso::sfizioso privately for the PlayerEngine MPE smoke tests in
# tests/player_core/. The SAMPLEMACHINE_SFIZZ_HAS_MPE compile-time symbol
# also propagates through player_core's PUBLIC compile_definitions.
target_link_libraries(SfiziosoAutosamplerTests PRIVATE
    Catch2::Catch2WithMain
    juce::juce_core
    juce::juce_audio_basics
    juce::juce_audio_formats
    juce::juce_graphics
    player_core
    sfizioso_player::sfzbundle)

target_compile_features(SfiziosoAutosamplerTests PRIVATE cxx_std_17)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
catch_discover_tests(SfiziosoAutosamplerTests)
