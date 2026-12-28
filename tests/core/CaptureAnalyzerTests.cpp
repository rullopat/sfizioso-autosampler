#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/CaptureAnalyzer.h"

#include <cmath>

using namespace samplemachine;

namespace
{
    constexpr double sr = 48000.0;

    juce::AudioBuffer<float> makeStereoSine (float peakLinear, double seconds, float frequencyHz = 440.0f)
    {
        const int numFrames = static_cast<int> (std::round (sr * seconds));
        juce::AudioBuffer<float> buf (2, numFrames);
        for (int i = 0; i < numFrames; ++i)
        {
            const auto v = peakLinear * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi
                                                                       * frequencyHz * i / sr));
            buf.setSample (0, i, v);
            buf.setSample (1, i, v);
        }
        return buf;
    }

    juce::AudioBuffer<float> makeRamp (float startLinear, float endLinear, double seconds)
    {
        const int numFrames = static_cast<int> (std::round (sr * seconds));
        juce::AudioBuffer<float> buf (2, numFrames);
        for (int i = 0; i < numFrames; ++i)
        {
            const float t = static_cast<float> (i) / static_cast<float> (numFrames - 1);
            const float v = startLinear + (endLinear - startLinear) * t;
            buf.setSample (0, i, v);
            buf.setSample (1, i, v);
        }
        return buf;
    }

    float dbToLinear (float db) { return std::pow (10.0f, db / 20.0f); }
}

TEST_CASE ("CaptureAnalyzer flags empty buffers as critical", "[CaptureAnalyzer]")
{
    juce::AudioBuffer<float> empty;
    const auto a = CaptureAnalyzer::analyzeBuffer (empty, sr, 1000, 500);
    REQUIRE (a.error.isNotEmpty());
    REQUIRE (a.severity == CaptureAnalysis::Severity::Critical);
}

TEST_CASE ("CaptureAnalyzer flags silence as critical (no signal)", "[CaptureAnalyzer]")
{
    juce::AudioBuffer<float> silent (2, static_cast<int> (sr));   // 1 s of zeros
    silent.clear();

    const auto a = CaptureAnalyzer::analyzeBuffer (silent, sr, 1000, 500);
    REQUIRE (a.silent);
    REQUIRE (a.severity == CaptureAnalysis::Severity::Critical);
    REQUIRE (a.peakDbfs < CaptureAnalyzer::silentDbfs);
    REQUIRE (a.attackOnsetMs == -1);
    REQUIRE_FALSE (a.warnings.isEmpty());
}

TEST_CASE ("CaptureAnalyzer flags clipping at peak above -0.1 dBFS", "[CaptureAnalyzer]")
{
    auto buf = makeStereoSine (1.0f, 1.0);   // peak = 0 dBFS
    const auto a = CaptureAnalyzer::analyzeBuffer (buf, sr, 1000, 500);
    REQUIRE (a.clipping);
    REQUIRE (a.severity == CaptureAnalysis::Severity::Critical);
    REQUIRE (a.peakDbfs > CaptureAnalyzer::clippingDbfs);
}

TEST_CASE ("CaptureAnalyzer flags under-level captures (peak below -24 dBFS)", "[CaptureAnalyzer]")
{
    auto buf = makeStereoSine (dbToLinear (-30.0f), 1.0);
    const auto a = CaptureAnalyzer::analyzeBuffer (buf, sr, 1000, 500);
    REQUIRE_FALSE (a.silent);
    REQUIRE (a.underLevel);
    REQUIRE (a.severity == CaptureAnalysis::Severity::Warning);
    REQUIRE (a.peakDbfs < CaptureAnalyzer::underLevelDbfs);
    REQUIRE (a.peakDbfs > CaptureAnalyzer::silentDbfs);
}

TEST_CASE ("CaptureAnalyzer reports a clean capture as ok", "[CaptureAnalyzer]")
{
    // -12 dBFS sine: well above under-level (-24), below clipping (-0.1).
    // 2 seconds of decaying ramp so the tail is below the ringing threshold.
    auto buf = makeRamp (dbToLinear (-12.0f), dbToLinear (-80.0f), 2.0);
    const auto a = CaptureAnalyzer::analyzeBuffer (buf, sr, 1500, 500);
    REQUIRE_FALSE (a.silent);
    REQUIRE_FALSE (a.clipping);
    REQUIRE_FALSE (a.underLevel);
    REQUIRE_FALSE (a.tailRinging);
    REQUIRE (a.severity == CaptureAnalysis::Severity::Ok);
    REQUIRE (a.warnings.isEmpty());
}

TEST_CASE ("CaptureAnalyzer flags tails that are still ringing", "[CaptureAnalyzer]")
{
    // Constant -10 dBFS for the whole capture: tail RMS will be ~-13 dBFS,
    // well above the ringing threshold of -40 dBFS.
    auto buf = makeStereoSine (dbToLinear (-10.0f), 2.0);
    const auto a = CaptureAnalyzer::analyzeBuffer (buf, sr, 1500, 500);
    REQUIRE (a.tailRinging);
    REQUIRE (a.severity == CaptureAnalysis::Severity::Warning);
    REQUIRE (a.tailRmsDbfs > CaptureAnalyzer::ringingDbfs);
}

TEST_CASE ("CaptureAnalyzer reports approximate attack onset", "[CaptureAnalyzer]")
{
    // 100 ms of silence followed by 900 ms of -6 dBFS sine.
    const int totalFrames    = static_cast<int> (sr);
    const int attackFrame    = static_cast<int> (sr * 0.1);
    juce::AudioBuffer<float> buf (2, totalFrames);
    buf.clear();
    for (int i = attackFrame; i < totalFrames; ++i)
    {
        const auto v = dbToLinear (-6.0f) * static_cast<float> (
            std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / sr));
        buf.setSample (0, i, v);
        buf.setSample (1, i, v);
    }

    const auto a = CaptureAnalyzer::analyzeBuffer (buf, sr, 800, 200);
    REQUIRE (a.attackOnsetMs >= 0);
    REQUIRE (a.attackOnsetMs >= 95);
    REQUIRE (a.attackOnsetMs <= 110);
}
