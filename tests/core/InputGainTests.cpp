#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <juce_audio_basics/juce_audio_basics.h>

#include "io/AudioRecorder.h"

using Catch::Approx;
using samplemachine::AudioRecorder;

// Pre-record gain trim. The gain stage lives inside both
// StandaloneAudioRecorder (input pass-through) and HostedPluginEngine (rendered
// plugin output). Both call AudioRecorder::dbToLinear and feed the result into
// juce::FloatVectorOperations multiply / copyWithMultiply, so unit-testing the
// math + the multiply behaviour fully covers what the audio thread does.

TEST_CASE ("dbToLinear: 0 dB is unity gain", "[InputGain]")
{
    REQUIRE (AudioRecorder::dbToLinear (0.0f) == Approx (1.0f).margin (1e-6f));
}

TEST_CASE ("dbToLinear: +6 dB is approximately 2x amplitude", "[InputGain]")
{
    REQUIRE (AudioRecorder::dbToLinear (6.0f) == Approx (1.99526f).margin (1e-3f));
}

TEST_CASE ("dbToLinear: -6 dB is approximately 0.5x amplitude", "[InputGain]")
{
    REQUIRE (AudioRecorder::dbToLinear (-6.0f) == Approx (0.50118f).margin (1e-3f));
}

TEST_CASE ("dbToLinear: range endpoints", "[InputGain]")
{
    // -24 dB ≈ 1/15.85 ≈ 0.0631
    REQUIRE (AudioRecorder::dbToLinear (-24.0f) == Approx (0.0630957f).margin (1e-3f));
    // +12 dB ≈ 3.981
    REQUIRE (AudioRecorder::dbToLinear (12.0f)  == Approx (3.98107f).margin (1e-3f));
}

TEST_CASE ("dbToLinear is monotonic and symmetric across ±dB", "[InputGain]")
{
    REQUIRE (AudioRecorder::dbToLinear (-12.0f) < AudioRecorder::dbToLinear (-6.0f));
    REQUIRE (AudioRecorder::dbToLinear (-6.0f)  < AudioRecorder::dbToLinear (0.0f));
    REQUIRE (AudioRecorder::dbToLinear (0.0f)   < AudioRecorder::dbToLinear (6.0f));
    REQUIRE (AudioRecorder::dbToLinear (6.0f)   < AudioRecorder::dbToLinear (12.0f));

    // dbToLinear(+x) * dbToLinear(-x) ≈ 1 for any x — gain and trim cancel.
    REQUIRE (AudioRecorder::dbToLinear (6.0f)  * AudioRecorder::dbToLinear (-6.0f)
             == Approx (1.0f).margin (1e-3f));
    REQUIRE (AudioRecorder::dbToLinear (24.0f) * AudioRecorder::dbToLinear (-24.0f)
             == Approx (1.0f).margin (1e-3f));
}

TEST_CASE ("Gain applied via FloatVectorOperations::copyWithMultiply scales the buffer",
           "[InputGain]")
{
    // Mirrors what StandaloneAudioRecorder does on the audio thread: copy the
    // input buffer into a scratch buffer with a multiply, then use the scratch
    // pointers for write + meter. This test verifies the resulting samples
    // come out at exactly the configured gain.
    constexpr int N = 64;
    std::vector<float> src (N, 0.25f);   // -12 dBFS-ish input
    std::vector<float> dst (N, 0.0f);

    const float gain = AudioRecorder::dbToLinear (6.0f);   // ~2x
    juce::FloatVectorOperations::copyWithMultiply (dst.data(), src.data(), gain, N);

    for (int i = 0; i < N; ++i)
        REQUIRE (dst[i] == Approx (0.25f * gain).margin (1e-6f));
}

TEST_CASE ("Negative gain via FloatVectorOperations attenuates the buffer",
           "[InputGain]")
{
    constexpr int N = 64;
    std::vector<float> src (N, 1.0f);    // 0 dBFS clip-edge
    std::vector<float> dst (N, 0.0f);

    const float gain = AudioRecorder::dbToLinear (-12.0f);   // ~0.25x
    juce::FloatVectorOperations::copyWithMultiply (dst.data(), src.data(), gain, N);

    for (int i = 0; i < N; ++i)
        REQUIRE (dst[i] == Approx (gain).margin (1e-6f));
    // Sanity: the output peak is well below the input peak.
    REQUIRE (gain < 0.5f);
}
