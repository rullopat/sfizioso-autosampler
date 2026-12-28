#include "core/EnvelopeAnalyzer.h"

#include <cmath>
#include <vector>

namespace samplemachine
{

namespace
{
    // Rectify + moving-average to produce a smooth amplitude envelope.
    std::vector<float> computeEnvelope (const float* samples, juce::int64 numSamples,
                                        int smoothingSamples)
    {
        std::vector<float> env (static_cast<size_t> (numSamples), 0.0f);

        if (samples == nullptr || numSamples <= 0)
            return env;

        const int win = juce::jmax (1, smoothingSamples);
        double rolling = 0.0;

        for (juce::int64 i = 0; i < numSamples; ++i)
        {
            rolling += std::abs (samples[i]);
            if (i >= win)
                rolling -= std::abs (samples[i - win]);

            const auto eff = juce::jmin<juce::int64> (i + 1, win);
            env[static_cast<size_t> (i)] = static_cast<float> (rolling / static_cast<double> (eff));
        }

        return env;
    }
}

EnvelopeAnalysis EnvelopeAnalyzer::analyzeBuffer (const float* samples,
                                                  juce::int64 numSamples,
                                                  double sampleRate,
                                                  double noteOffSec)
{
    EnvelopeAnalysis out;

    if (samples == nullptr || numSamples <= 0 || sampleRate <= 0.0)
        return out;

    const int smoothingSamples = static_cast<int> ((smoothingMs / 1000.0) * sampleRate);
    const auto env = computeEnvelope (samples, numSamples, smoothingSamples);

    const juce::int64 noteOffIdx = noteOffSec > 0.0
        ? juce::jmin (numSamples, static_cast<juce::int64> (noteOffSec * sampleRate))
        : numSamples;

    // 1) Peak / attack end — search up to NoteOff (peak should occur within the held portion).
    juce::int64 peakIdx   = 0;
    float       peakValue = 0.0f;
    for (juce::int64 i = 0; i < noteOffIdx; ++i)
    {
        if (env[static_cast<size_t> (i)] > peakValue)
        {
            peakValue = env[static_cast<size_t> (i)];
            peakIdx   = i;
        }
    }

    out.peakValue        = peakValue;
    out.attackEndSamples = peakIdx;

    if (peakValue <= 1.0e-5f)
    {
        // Essentially silent — sentinel values.
        out.sustainStartSamples = peakIdx;
        out.releaseEndSamples   = noteOffIdx;
        return out;
    }

    // 2) Sustain start — scan forward from peak, find where the envelope flattens.
    const int slopeWindowSamples = static_cast<int> ((slopeWindowMs / 1000.0) * sampleRate);
    const float flatThreshold    = slopeFlatRatio * peakValue;

    juce::int64 sustainStart = peakIdx;
    for (juce::int64 i = peakIdx;
         i + slopeWindowSamples < noteOffIdx;
         i += slopeWindowSamples)
    {
        const float a = env[static_cast<size_t> (i)];
        const float b = env[static_cast<size_t> (i + slopeWindowSamples)];
        if (std::abs (a - b) < flatThreshold)
        {
            sustainStart = i;
            break;
        }
    }
    out.sustainStartSamples = sustainStart;

    // 3) Sustain level — average envelope across the sustain region as fraction of peak.
    if (noteOffIdx > sustainStart)
    {
        double sum = 0.0;
        for (juce::int64 i = sustainStart; i < noteOffIdx; ++i)
            sum += env[static_cast<size_t> (i)];
        const double avg = sum / static_cast<double> (noteOffIdx - sustainStart);
        out.sustainLevel = static_cast<float> (avg / peakValue);
    }

    // 4) Release end — scan from NoteOff for first sample below silence threshold.
    const float silenceCutoff = silenceThreshold * peakValue;
    juce::int64 releaseEnd = numSamples;
    for (juce::int64 i = noteOffIdx; i < numSamples; ++i)
    {
        if (env[static_cast<size_t> (i)] < silenceCutoff)
        {
            releaseEnd = i;
            break;
        }
    }
    out.releaseEndSamples = releaseEnd;

    return out;
}

} // namespace samplemachine
