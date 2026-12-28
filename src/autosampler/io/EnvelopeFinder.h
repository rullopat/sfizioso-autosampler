#pragma once

#include "core/EnvelopeAnalyzer.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace samplemachine
{

struct EnvelopeFileResult
{
    EnvelopeAnalysis   analysis;
    double             sampleRate = 0.0;   // 0 on read failure
    juce::int64        numSamples = 0;      // frames analysed (0 on read failure)
    // Peak-per-bucket envelope for the visual editor, normalised 0..1
    // against the detected peak. Empty unless analyze() is given downsampleBuckets > 0.
    std::vector<float> envelope;
};

class EnvelopeFinder
{
public:
    // Reads the WAV at 'wavFile', analyses channel 0, returns ADSR landmarks plus the
    // file's sample rate so callers can convert manual ms-overrides to sample indices.
    // noteOffSec hints where the held portion ends (typically session.sustainMs / 1000).
    // On any read failure: returns { default analysis, sampleRate=0 }.
    // downsampleBuckets > 0 also fills result.envelope with that many
    // peak-per-bucket samples (the editor's envelope plot); 0 leaves it empty.
    static EnvelopeFileResult analyze (const juce::File& wavFile,
                                       double noteOffSec = -1.0,
                                       int downsampleBuckets = 0);
};

} // namespace samplemachine
