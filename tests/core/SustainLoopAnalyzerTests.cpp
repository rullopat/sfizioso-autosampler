#include <catch2/catch_test_macros.hpp>

#include "core/SustainLoopAnalyzer.h"

#include <cmath>
#include <vector>

using samplemachine::SustainLoopAnalyzer;
using samplemachine::LoopPoints;

namespace
{
    constexpr double kSampleRate  = 48000.0;
    constexpr double kPi          = 3.14159265358979323846;

    std::vector<float> sineBuffer (int numSamples, double freqHz, float amp = 0.5f)
    {
        std::vector<float> out (numSamples);
        for (int i = 0; i < numSamples; ++i)
            out[i] = amp * static_cast<float> (std::sin (2.0 * kPi * freqHz * (i / kSampleRate)));
        return out;
    }

    std::vector<float> exponentialDecay (int numSamples, double freqHz,
                                         float startAmp, float decayPerSecond)
    {
        std::vector<float> out (numSamples);
        for (int i = 0; i < numSamples; ++i)
        {
            const float t   = static_cast<float> (i / kSampleRate);
            const float env = startAmp * std::exp (-decayPerSecond * t);
            out[i] = env * static_cast<float> (std::sin (2.0 * kPi * freqHz * t));
        }
        return out;
    }
}

TEST_CASE ("SustainLoopAnalyzer flags hasLoop=true on a steady 2-second sine", "[SustainLoopAnalyzer]")
{
    const int n = static_cast<int> (kSampleRate * 2.0);  // 2 seconds
    const auto buf = sineBuffer (n, 440.0);

    const auto lp = SustainLoopAnalyzer::analyzeBuffer (buf.data(), n, kSampleRate);

    REQUIRE (lp.hasLoop);
    REQUIRE_FALSE (lp.isDecaying);
    REQUIRE (lp.loopStart > 0);
    REQUIRE (lp.loopEnd   > lp.loopStart);
    REQUIRE (lp.loopEnd   < n);
}

TEST_CASE ("SustainLoopAnalyzer flags isDecaying for a fast exponential decay", "[SustainLoopAnalyzer]")
{
    // Decay so the late third has dropped well below 30% of the early third.
    const int n = static_cast<int> (kSampleRate * 2.0);
    const auto buf = exponentialDecay (n, 440.0, /*startAmp*/ 0.8f, /*decayPerSecond*/ 4.0f);

    const auto lp = SustainLoopAnalyzer::analyzeBuffer (buf.data(), n, kSampleRate);

    REQUIRE_FALSE (lp.hasLoop);
    REQUIRE (lp.isDecaying);
}

TEST_CASE ("SustainLoopAnalyzer rejects buffers that are too short to loop", "[SustainLoopAnalyzer]")
{
    // 300 ms total — after attack/release skip there's effectively no sustain.
    const int n = static_cast<int> (kSampleRate * 0.3);
    const auto buf = sineBuffer (n, 440.0);

    const auto lp = SustainLoopAnalyzer::analyzeBuffer (buf.data(), n, kSampleRate);

    REQUIRE_FALSE (lp.hasLoop);
}

TEST_CASE ("SustainLoopAnalyzer flags isDecaying for a near-silent buffer", "[SustainLoopAnalyzer]")
{
    const int n = static_cast<int> (kSampleRate * 2.0);
    std::vector<float> silence (n, 0.0f);

    const auto lp = SustainLoopAnalyzer::analyzeBuffer (silence.data(), n, kSampleRate);

    REQUIRE_FALSE (lp.hasLoop);
    REQUIRE (lp.isDecaying);
}

TEST_CASE ("SustainLoopAnalyzer picks a seamless (phase-aligned) loop wrap", "[SustainLoopAnalyzer]")
{
    const int n = static_cast<int> (kSampleRate * 2.0);
    const auto buf = sineBuffer (n, 440.0);

    const auto lp = SustainLoopAnalyzer::analyzeBuffer (buf.data(), n, kSampleRate);
    REQUIRE (lp.hasLoop);

    // loop_start anchors on a zero crossing (clean start point).
    REQUIRE (std::abs (buf[lp.loopStart]) < 0.05f);

    // The wrap is phase-continuous: the samples that FOLLOW loop_end line up with
    // the samples AT loop_start, so wrapping introduces no discontinuity. (A
    // misaligned loop length scores ~the signal energy, 0.125 here.)
    double ssd = 0.0;
    int    w   = 0;
    for (int k = 0; k < 256 && lp.loopEnd + 1 + k < n; ++k)
    {
        const double d = buf[lp.loopStart + k] - buf[lp.loopEnd + 1 + k];
        ssd += d * d;
        ++w;
    }
    ssd /= std::max (1, w);
    REQUIRE (ssd < 1.0e-3);
}

TEST_CASE ("SustainLoopAnalyzer::refineLoop snaps a manual loop_end to a seamless wrap", "[SustainLoopAnalyzer]")
{
    const int  n   = static_cast<int> (kSampleRate * 1.0);
    const auto buf = sineBuffer (n, 440.0);

    const juce::int64 loopStart = 10000;
    const juce::int64 manualEnd = 10000 + 5050;  // arbitrary length, not period-aligned
    const juce::int64 radius    = static_cast<juce::int64> (0.025 * kSampleRate);

    auto wrapSsd = [&] (juce::int64 e)
    {
        double s = 0.0; int w = 0;
        for (int k = 0; k < 256 && e + 1 + k < n; ++k) { const double d = buf[loopStart + k] - buf[e + 1 + k]; s += d * d; ++w; }
        return s / std::max (1, w);
    };

    const auto lp = SustainLoopAnalyzer::refineLoop (buf.data(), n, kSampleRate, loopStart, manualEnd, radius);
    REQUIRE (lp.hasLoop);
    REQUIRE (lp.loopStart == loopStart);                       // start stays exactly put
    REQUIRE (std::abs (lp.loopEnd - manualEnd) <= radius);     // end moved only within the radius
    REQUIRE (wrapSsd (lp.loopEnd) < wrapSsd (manualEnd) * 0.1); // wrap is far smoother
    REQUIRE (wrapSsd (lp.loopEnd) < 5.0e-3);                   // near-seamless
}

TEST_CASE ("SustainLoopAnalyzer is null-safe", "[SustainLoopAnalyzer]")
{
    const auto lp = SustainLoopAnalyzer::analyzeBuffer (nullptr, 1000, kSampleRate);
    REQUIRE_FALSE (lp.hasLoop);
}

TEST_CASE ("SustainLoopAnalyzer respects sustainEndSec when the tail decays", "[SustainLoopAnalyzer]")
{
    // Build a buffer that has 1 second of steady sustain followed by 1 second
    // of exponential decay (the kind dB-threshold mode produces).
    const int sustainSamples = static_cast<int> (kSampleRate * 1.0);
    const int releaseSamples = static_cast<int> (kSampleRate * 1.0);
    const int total          = sustainSamples + releaseSamples;
    const double freq        = 440.0;

    std::vector<float> buf (total);
    for (int i = 0; i < sustainSamples; ++i)
        buf[i] = 0.5f * static_cast<float> (std::sin (2.0 * kPi * freq * (i / kSampleRate)));
    for (int i = 0; i < releaseSamples; ++i)
    {
        const float t   = static_cast<float> (i / kSampleRate);
        const float env = 0.5f * std::exp (-3.0f * t);  // moderate decay, not silenced
        buf[sustainSamples + i] = env * static_cast<float> (
            std::sin (2.0 * kPi * freq * ((sustainSamples + i) / kSampleRate)));
    }

    SECTION ("without sustainEndSec — the seamless loop is still found in the steady region")
    {
        const auto lp = SustainLoopAnalyzer::analyzeBuffer (buf.data(), total, kSampleRate);
        REQUIRE (lp.hasLoop);
        // The wrap-match search prefers the periodic steady portion: a loop_end in
        // the decaying tail no longer matches loop_start's amplitude, so it scores
        // worse. (Old behaviour let loop_end drift into the decay.)
        REQUIRE (lp.loopEnd <= sustainSamples);
    }

    SECTION ("with sustainEndSec=1.0 — loop_end stays inside the steady portion")
    {
        const auto lp = SustainLoopAnalyzer::analyzeBuffer (buf.data(), total, kSampleRate, 1.0);
        REQUIRE (lp.hasLoop);
        REQUIRE_FALSE (lp.isDecaying);
        REQUIRE (lp.loopEnd <= sustainSamples);
    }
}
