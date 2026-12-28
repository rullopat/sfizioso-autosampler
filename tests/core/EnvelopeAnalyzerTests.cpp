#include <catch2/catch_test_macros.hpp>

#include "core/EnvelopeAnalyzer.h"

#include <cmath>
#include <vector>

using samplemachine::EnvelopeAnalyzer;
using samplemachine::EnvelopeAnalysis;

namespace
{
    constexpr double kSampleRate = 48000.0;
    constexpr double kPi         = 3.14159265358979323846;

    // Build an envelope-shaped buffer by multiplying a 220 Hz sine by a piecewise envelope:
    //   linear attack from 0 → 1 over `attackSec`,
    //   linear decay from 1 → sustainLevel over `decaySec`,
    //   constant at sustainLevel until `noteOffSec`,
    //   linear release from sustainLevel → 0 over `releaseSec`.
    std::vector<float> shapedBuffer (double attackSec, double decaySec, double sustainSec,
                                     double sustainLevel, double releaseSec)
    {
        const double total = attackSec + decaySec + sustainSec + releaseSec;
        const int    n     = static_cast<int> (total * kSampleRate);
        std::vector<float> out (n);

        for (int i = 0; i < n; ++i)
        {
            const double t   = i / kSampleRate;
            const double sin = 0.8 * std::sin (2.0 * kPi * 220.0 * t);

            double env;
            if (t < attackSec)
            {
                env = t / attackSec;
            }
            else if (t < attackSec + decaySec)
            {
                const double k = (t - attackSec) / decaySec;
                env = 1.0 + k * (sustainLevel - 1.0);
            }
            else if (t < attackSec + decaySec + sustainSec)
            {
                env = sustainLevel;
            }
            else
            {
                const double k = (t - attackSec - decaySec - sustainSec) / releaseSec;
                env = sustainLevel * (1.0 - k);
            }

            out[i] = static_cast<float> (sin * env);
        }
        return out;
    }
}

TEST_CASE ("EnvelopeAnalyzer locates the attack peak", "[EnvelopeAnalyzer]")
{
    // 0.1 s attack, 0.2 s decay, 1.0 s sustain at 60%, then 0.5 s release.
    const auto buf = shapedBuffer (0.1, 0.2, 1.0, 0.6, 0.5);
    const auto noteOff = 0.1 + 0.2 + 1.0;  // when the sustain ends and release begins

    const auto a = EnvelopeAnalyzer::analyzeBuffer (
        buf.data(), static_cast<juce::int64> (buf.size()), kSampleRate, noteOff);

    const double peakSec = a.attackEndSamples / kSampleRate;
    REQUIRE (peakSec > 0.05);   // peak shouldn't be at the very start
    REQUIRE (peakSec < 0.20);   // peak should be near the end of attack (with smoothing slack)
}

TEST_CASE ("EnvelopeAnalyzer finds a sustain plateau after the decay", "[EnvelopeAnalyzer]")
{
    const auto buf = shapedBuffer (0.1, 0.2, 1.0, 0.6, 0.5);
    const auto noteOff = 0.1 + 0.2 + 1.0;

    const auto a = EnvelopeAnalyzer::analyzeBuffer (
        buf.data(), static_cast<juce::int64> (buf.size()), kSampleRate, noteOff);

    const double sustainStartSec = a.sustainStartSamples / kSampleRate;
    REQUIRE (sustainStartSec >= 0.10);   // plateau begins at or after attack
    REQUIRE (sustainStartSec <= 0.50);   // and before well into the held portion
}

TEST_CASE ("EnvelopeAnalyzer reports sustain level near the synthesized level", "[EnvelopeAnalyzer]")
{
    const auto buf = shapedBuffer (0.05, 0.1, 1.0, 0.7, 0.3);
    const auto noteOff = 0.05 + 0.1 + 1.0;

    const auto a = EnvelopeAnalyzer::analyzeBuffer (
        buf.data(), static_cast<juce::int64> (buf.size()), kSampleRate, noteOff);

    REQUIRE (a.sustainLevel > 0.50f);
    REQUIRE (a.sustainLevel < 0.90f);
}

TEST_CASE ("EnvelopeAnalyzer release detection lands within the synthesized release", "[EnvelopeAnalyzer]")
{
    const auto buf = shapedBuffer (0.05, 0.1, 0.5, 0.6, 0.4);
    const auto noteOff = 0.05 + 0.1 + 0.5;

    const auto a = EnvelopeAnalyzer::analyzeBuffer (
        buf.data(), static_cast<juce::int64> (buf.size()), kSampleRate, noteOff);

    const double releaseSec = a.releaseEndSamples / kSampleRate;
    REQUIRE (releaseSec >= noteOff);                      // after NoteOff
    REQUIRE (releaseSec <= noteOff + 0.4 + 0.05);          // before release fully completes (with slack)
}

TEST_CASE ("EnvelopeAnalyzer handles silent buffers gracefully", "[EnvelopeAnalyzer]")
{
    std::vector<float> silence (static_cast<size_t> (kSampleRate * 1.0), 0.0f);

    const auto a = EnvelopeAnalyzer::analyzeBuffer (
        silence.data(), static_cast<juce::int64> (silence.size()), kSampleRate, 0.5);

    REQUIRE (a.peakValue < 1.0e-4f);
}

TEST_CASE ("EnvelopeAnalyzer is null-safe", "[EnvelopeAnalyzer]")
{
    const auto a = EnvelopeAnalyzer::analyzeBuffer (nullptr, 1000, kSampleRate);
    REQUIRE (a.peakValue == 0.0f);
}
