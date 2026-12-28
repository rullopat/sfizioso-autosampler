#include "io/SustainLoopFinder.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>

namespace samplemachine
{

namespace
{
    // Reads channel 0 of the file into 'buffer'. Returns the sample rate, or 0
    // on any failure (unreadable file / empty / read error).
    double readMono (const juce::File& wavFile, juce::AudioBuffer<float>& buffer)
    {
        if (! wavFile.existsAsFile())
            return 0.0;

        // registerBasicFormats covers WAV + FLAC captures.
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (wavFile));
        if (reader == nullptr)
            return 0.0;

        const juce::int64 numSamples = reader->lengthInSamples;
        if (numSamples <= 0)
            return 0.0;

        buffer.setSize (1, static_cast<int> (numSamples));
        if (! reader->read (&buffer, 0, static_cast<int> (numSamples), 0, true, false))
            return 0.0;

        return reader->sampleRate;
    }

    // First and last samples whose magnitude clears a small floor (2% of peak,
    // or an absolute -80 dB-ish floor, whichever is larger). Excludes leading
    // silence / pre-roll and the silent tail. Falls back to the whole buffer if
    // nothing clears the floor.
    void detectBody (const float* s, juce::int64 n, juce::int64& onset, juce::int64& tail)
    {
        onset = 0;
        tail  = n > 0 ? n - 1 : 0;
        if (s == nullptr || n <= 0)
            return;

        float peak = 0.0f;
        for (juce::int64 i = 0; i < n; ++i)
            peak = juce::jmax (peak, std::abs (s[i]));

        const float floor = juce::jmax (1.0e-4f, 0.02f * peak);

        juce::int64 first = -1, last = -1;
        for (juce::int64 i = 0; i < n; ++i)
        {
            if (std::abs (s[i]) > floor)
            {
                if (first < 0) first = i;
                last = i;
            }
        }

        if (first >= 0 && last > first)
        {
            onset = first;
            tail  = last;
        }
    }
}

LoopPoints SustainLoopFinder::analyzeWindow (const juce::File& wavFile,
                                             double startPct,
                                             double endPct,
                                             double noteOffSec)
{
    juce::AudioBuffer<float> buffer;
    const double sr = readMono (wavFile, buffer);
    if (sr <= 0.0)
        return {};

    const float* s = buffer.getReadPointer (0);
    const juce::int64 numSamples = buffer.getNumSamples();

    juce::int64 onset = 0, tail = 0;
    detectBody (s, numSamples, onset, tail);

    // Cap the body at note-off: the loop must live in the HELD sustain, never in
    // the release tail. The amplitude floor that detectBody uses keeps the
    // decaying tail "audible" for a long time, so without this the search window
    // (and loop_end) slides into the release, where the level has dropped — the
    // loop then wraps from the quieter release back up to full sustain (a bump).
    if (noteOffSec > 0.0)
    {
        const juce::int64 noteOff = static_cast<juce::int64> (noteOffSec * sr);
        if (noteOff > onset + 1)
            tail = juce::jmin (tail, noteOff);
    }

    const double bodyLen = static_cast<double> (juce::jmax<juce::int64> (1, tail - onset));
    const double sp = juce::jlimit (0.0, 1.0, startPct);
    const double ep = juce::jlimit (0.0, 1.0, endPct);

    const juce::int64 searchStartSamples = onset + static_cast<juce::int64> (sp * bodyLen);
    const double      searchEndSec       = static_cast<double> (onset + static_cast<juce::int64> (ep * bodyLen)) / sr;

    auto lp = SustainLoopAnalyzer::analyzeBuffer (s, numSamples, sr, searchEndSec, searchStartSamples);
    lp.bodyStart = onset;
    lp.bodyEnd   = tail;
    return lp;
}

LoopPoints SustainLoopFinder::refineManualLoop (const juce::File& wavFile,
                                                double startFrac,
                                                double endFrac,
                                                double snapRadiusSec)
{
    juce::AudioBuffer<float> buffer;
    const double sr = readMono (wavFile, buffer);
    if (sr <= 0.0)
        return {};

    const float*      s          = buffer.getReadPointer (0);
    const juce::int64 numSamples = buffer.getNumSamples();

    const juce::int64 loopStart = static_cast<juce::int64> (juce::jlimit (0.0, 1.0, startFrac) * static_cast<double> (numSamples));
    const juce::int64 loopEnd   = static_cast<juce::int64> (juce::jlimit (0.0, 1.0, endFrac)   * static_cast<double> (numSamples));
    const juce::int64 radius    = static_cast<juce::int64> (juce::jmax (0.0, snapRadiusSec) * sr);

    return SustainLoopAnalyzer::refineLoop (s, numSamples, sr, loopStart, loopEnd, radius);
}

LoopPoints SustainLoopFinder::analyze (const juce::File& wavFile,
                                       double sustainEndSec,
                                       juce::int64 attackEndSamples)
{
    if (! wavFile.existsAsFile())
        return {};

    // Route through AudioFormatManager so the analyzer accepts
    // both WAV and FLAC captures. registerBasicFormats() registers WAV,
    // AIFF, FLAC, OggVorbis — same shape as SfzExporter / CaptureAnalyzer.
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (wavFile));
    if (reader == nullptr)
        return {};

    const juce::int64 numSamples = reader->lengthInSamples;
    if (numSamples <= 0)
        return {};

    juce::AudioBuffer<float> buffer (1, static_cast<int> (numSamples));
    const bool ok = reader->read (&buffer, 0, static_cast<int> (numSamples), 0, true, false);
    if (! ok)
        return {};

    return SustainLoopAnalyzer::analyzeBuffer (
        buffer.getReadPointer (0),
        numSamples,
        reader->sampleRate,
        sustainEndSec,
        attackEndSamples);
}

} // namespace samplemachine
