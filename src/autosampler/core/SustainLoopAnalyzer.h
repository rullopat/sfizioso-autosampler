#pragma once

#include <juce_core/juce_core.h>

namespace samplemachine
{

struct LoopPoints
{
    bool        hasLoop    = false;
    juce::int64 loopStart  = 0;
    juce::int64 loopEnd    = 0;
    bool        isDecaying = false;

    // The musical body the search window was mapped onto — first and last
    // samples above a small amplitude floor (i.e. leading silence and the
    // silent tail excluded). Set by SustainLoopFinder::analyzeWindow so the
    // editor can draw the search band over the actual content rather than the
    // raw file. Both 0 when the finder ran on a buffer (analyzeBuffer) directly.
    juce::int64 bodyStart  = 0;
    juce::int64 bodyEnd    = 0;
};

// Pure analyzer: takes a mono float buffer + sample rate, returns suggested loop
// points within its sustained portion, or { hasLoop=false } if the buffer looks
// percussive or decaying.
class SustainLoopAnalyzer
{
public:
    static constexpr int    skipAttackMs        = 500;    // generous: most synth attack envelopes settle by then
    static constexpr int    skipReleaseMs       = 200;
    static constexpr int    minSustainMs        = 200;
    static constexpr int    targetLoopMs        = 1000;   // loop length near start of sustain
    static constexpr float  decayingRmsRatio    = 0.05f;  // last-third < 5% of first-third → decaying

    // sustainEndSec: time at which the synth received NoteOff (i.e. end of the
    // steady portion of the sample). Used to constrain the analysis region so
    // that the release tail isn't treated as a "decaying" signal. Pass any
    // value <= 0 to fall back to "whole buffer minus a small release-skip".
    //
    // attackEndSamples: where the attack/decay phase ends and the sustain begins.
    // When >= 0 this overrides the default `skipAttackMs` heuristic (so the loop
    // sits inside the steady portion regardless of how long the synth takes to
    // settle). Pass any value < 0 to use the default skip.
    static LoopPoints analyzeBuffer (const float* samples,
                                     juce::int64 numSamples,
                                     double sampleRate,
                                     double sustainEndSec   = -1.0,
                                     juce::int64 attackEndSamples = -1);

    // Snap an operator-placed (manual) loop to a seamless wrap. loop_start
    // is kept exactly where the operator put it; loop_end is searched within
    // ±searchRadiusSamples for the nearest phase-aligned point (the length closest
    // to a whole number of periods), so a hand-drawn loop stops clicking without
    // visibly moving. Returns { hasLoop=false } on degenerate input.
    static LoopPoints refineLoop (const float* samples,
                                  juce::int64 numSamples,
                                  double sampleRate,
                                  juce::int64 loopStart,
                                  juce::int64 loopEnd,
                                  juce::int64 searchRadiusSamples);
};

} // namespace samplemachine
