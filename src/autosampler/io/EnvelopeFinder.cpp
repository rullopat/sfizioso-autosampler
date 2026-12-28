#include "io/EnvelopeFinder.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>

namespace samplemachine
{

EnvelopeFileResult EnvelopeFinder::analyze (const juce::File& wavFile, double noteOffSec, int downsampleBuckets)
{
    EnvelopeFileResult result;

    if (! wavFile.existsAsFile())
        return result;

    // AudioFormatManager + registerBasicFormats accepts WAV and
    // FLAC alike. Same shape as SfzExporter / CaptureAnalyzer / the
    // SustainLoopFinder companion.
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (wavFile));
    if (reader == nullptr)
        return result;

    const juce::int64 numSamples = reader->lengthInSamples;
    if (numSamples <= 0)
        return result;

    juce::AudioBuffer<float> buffer (1, static_cast<int> (numSamples));
    if (! reader->read (&buffer, 0, static_cast<int> (numSamples), 0, true, false))
        return result;

    result.sampleRate = reader->sampleRate;
    result.numSamples = numSamples;
    result.analysis = EnvelopeAnalyzer::analyzeBuffer (
        buffer.getReadPointer (0),
        numSamples,
        reader->sampleRate,
        noteOffSec);

    // Peak-per-bucket envelope for the visual editor, normalised so the
    // plot fills 0..1 vertically. Normalise against the RAW sample peak — NOT
    // analysis.peakValue, which is the peak of the *smoothed* (moving-average)
    // envelope and is always lower than the instantaneous sample peak. Using the
    // smoothed value made per-bucket raw peaks exceed 1.0 across the attack
    // transients and clip flat against the plot ceiling (no audible clipping —
    // purely a display-normalisation mismatch).
    if (downsampleBuckets > 0)
    {
        const auto* data = buffer.getReadPointer (0);

        float rawPeak = 0.0f;
        for (juce::int64 i = 0; i < numSamples; ++i)
            rawPeak = juce::jmax (rawPeak, std::abs (data[i]));
        const float peak = rawPeak > 1.0e-6f ? rawPeak : 1.0f;

        result.envelope.assign (static_cast<std::size_t> (downsampleBuckets), 0.0f);
        for (int b = 0; b < downsampleBuckets; ++b)
        {
            const juce::int64 start = (numSamples * b) / downsampleBuckets;
            const juce::int64 end   = juce::jmax (start + 1, (numSamples * (b + 1)) / downsampleBuckets);
            float mx = 0.0f;
            for (juce::int64 i = start; i < end && i < numSamples; ++i)
                mx = juce::jmax (mx, std::abs (data[i]));
            result.envelope[static_cast<std::size_t> (b)] = juce::jlimit (0.0f, 1.0f, mx / peak);
        }
    }

    return result;
}

} // namespace samplemachine
