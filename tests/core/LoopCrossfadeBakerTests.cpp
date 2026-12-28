#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "core/LoopCrossfadeBaker.h"

#include <cmath>
#include <vector>

using Catch::Approx;
using samplemachine::LoopCrossfadeBaker;

TEST_CASE ("LoopCrossfadeBaker makes loopEnd continue into loopStart", "[LoopCrossfadeBaker]")
{
    // A ramp so every sample is distinct — after baking, the loopEnd sample must
    // equal the value that naturally precedes loopStart (sample[loopStart-1]), so
    // wrapping loopEnd → loopStart is seamless.
    std::vector<float> buf (1000);
    for (int i = 0; i < 1000; ++i)
        buf[static_cast<size_t> (i)] = static_cast<float> (i);

    const juce::int64 loopStart = 200, loopEnd = 800;
    const float predecessor = buf[static_cast<size_t> (loopStart - 1)];

    const int applied = LoopCrossfadeBaker::bake (buf.data(), 1000, loopStart, loopEnd, 64);
    REQUIRE (applied == 64);
    REQUIRE (buf[static_cast<size_t> (loopEnd)] == Approx (predecessor));
    // The lead-in (before loopStart) must be left untouched.
    REQUIRE (buf[static_cast<size_t> (loopStart - 1)] == Approx (predecessor));
}

TEST_CASE ("LoopCrossfadeBaker keeps a constant signal flat (linear, no bump)", "[LoopCrossfadeBaker]")
{
    // Correlated material: a*x + (1-a)*x = x. A constant must stay constant — an
    // equal-power curve would push the mid-window to ~1.41x here.
    std::vector<float> buf (1000, 0.5f);
    LoopCrossfadeBaker::bake (buf.data(), 1000, 200, 800, 128);
    for (int i = 0; i < 1000; ++i)
        REQUIRE (buf[static_cast<size_t> (i)] == Approx (0.5f));
}

TEST_CASE ("LoopCrossfadeBaker clamps the crossfade to the available lead-in", "[LoopCrossfadeBaker]")
{
    std::vector<float> buf (1000, 1.0f);
    // loopStart=10 leaves only 10 samples of lead-in, so a 500-sample request is
    // clamped down to 10.
    const int applied = LoopCrossfadeBaker::bake (buf.data(), 1000, 10, 800, 500);
    REQUIRE (applied == 10);
}

TEST_CASE ("LoopCrossfadeBaker is a no-op on degenerate input", "[LoopCrossfadeBaker]")
{
    std::vector<float> buf (100, 1.0f);
    REQUIRE (LoopCrossfadeBaker::bake (nullptr, 100, 10, 50, 8) == 0);
    REQUIRE (LoopCrossfadeBaker::bake (buf.data(), 100, 50, 50, 8) == 0); // end == start
    REQUIRE (LoopCrossfadeBaker::bake (buf.data(), 100, 0, 50, 8) == 0);  // no lead-in
    REQUIRE (LoopCrossfadeBaker::bake (buf.data(), 100, 10, 200, 8) == 0); // end out of range
}
