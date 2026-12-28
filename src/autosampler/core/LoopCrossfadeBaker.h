#pragma once

#include <juce_core/juce_core.h>

namespace samplemachine
{

// Bakes an equal-power crossfade into a sample so a sustain loop wraps
// seamlessly with NO runtime loop_crossfade. Logic-Auto-Sampler style: the loop
// is already smooth on disk, so playback (sfizz / Sforzando) just loops it.
//
// The window of `xfade` samples ending at loopEnd is rewritten as a LINEAR
// (equal-gain) crossfade FROM its own natural tail TO the lead-in that precedes
// loopStart, so the baked loopEnd equals sample[loopStart - 1]: wrapping
// loopEnd → loopStart is then continuous. Linear (not equal-power) because the
// two stretches are the same steady-state material — equal-power would bump
// correlated content ~+3 dB mid-window. `xfade` is clamped to the lead-in
// available before loopStart and to the loop length.
class LoopCrossfadeBaker
{
public:
    // Mono / single channel, in place. Returns the crossfade length actually
    // applied (0 if the loop is degenerate or there's no room to crossfade).
    static int bake (float* samples,
                     juce::int64 numSamples,
                     juce::int64 loopStart,
                     juce::int64 loopEnd,
                     int xfadeSamples);
};

} // namespace samplemachine
