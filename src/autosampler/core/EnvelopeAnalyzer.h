#pragma once

#include <juce_core/juce_core.h>

namespace samplemachine
{

struct EnvelopeAnalysis
{
    juce::int64 attackEndSamples    = 0;     // index where envelope peaks (end of attack phase)
    juce::int64 sustainStartSamples = 0;     // index where decay flattens into sustain
    juce::int64 releaseEndSamples   = 0;     // post-NoteOff index where envelope falls to silence
    float       sustainLevel        = 1.0f;  // average sustain envelope as fraction of peak (0..1)
    float       peakValue           = 0.0f;
};

// Pure analyzer: rectifies + smooths a mono float buffer into an envelope, then
// extracts ADSR landmarks. The 'noteOffSec' hint constrains where the search for
// peak/sustain stops and where release detection begins; pass <= 0 to use the
// whole buffer.
class EnvelopeAnalyzer
{
public:
    static constexpr int   smoothingMs       = 10;     // moving-average window for the envelope follower
    static constexpr int   slopeWindowMs     = 100;    // delta-detection window for "stable" sustain
    static constexpr float slopeFlatRatio    = 0.05f;  // |delta over window| < 5% of peak → flat
    static constexpr float silenceThreshold  = 0.01f;  // post-NoteOff: fraction of peak considered silent

    static EnvelopeAnalysis analyzeBuffer (const float* samples,
                                           juce::int64 numSamples,
                                           double sampleRate,
                                           double noteOffSec = -1.0);
};

} // namespace samplemachine
