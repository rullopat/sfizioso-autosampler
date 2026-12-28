#include "core/CaptureAnalyzer.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>

namespace samplemachine
{

namespace
{
    constexpr float minLinear = 1.0e-7f;   // -140 dBFS, prevents log10(0)

    float linearToDb (float linear) noexcept
    {
        return 20.0f * std::log10 (std::max (linear, minLinear));
    }

    float dbToLinear (float db) noexcept
    {
        return std::pow (10.0f, db / 20.0f);
    }
}

juce::String CaptureAnalysis::severityToString (Severity s)
{
    switch (s)
    {
        case Severity::Ok:       return "ok";
        case Severity::Warning:  return "warning";
        case Severity::Critical: return "critical";
    }
    return "ok";
}

CaptureAnalysis CaptureAnalyzer::analyzeBuffer (const juce::AudioBuffer<float>& buffer,
                                                  double sampleRate,
                                                  int sustainMs,
                                                  int releaseMs)
{
    CaptureAnalysis a;

    const int numCh     = buffer.getNumChannels();
    const int numFrames = buffer.getNumSamples();

    if (numCh <= 0 || numFrames <= 0 || sampleRate <= 0.0)
    {
        a.error = "Empty audio buffer.";
        a.severity = CaptureAnalysis::Severity::Critical;
        return a;
    }

    a.lengthMs = static_cast<int> (std::round (1000.0 * numFrames / sampleRate));

    float peakLinear = 0.0f;
    double sumSquares = 0.0;
    for (int ch = 0; ch < numCh; ++ch)
    {
        const float* data = buffer.getReadPointer (ch);
        for (int i = 0; i < numFrames; ++i)
        {
            const float x = data[i];
            const float ax = std::fabs (x);
            if (ax > peakLinear)
                peakLinear = ax;
            sumSquares += static_cast<double> (x) * static_cast<double> (x);
        }
    }

    const double meanSquare = sumSquares / (static_cast<double> (numFrames) * numCh);
    const float rmsLinear   = static_cast<float> (std::sqrt (std::max (meanSquare, 0.0)));

    a.peakDbfs = linearToDb (peakLinear);
    a.rmsDbfs  = linearToDb (rmsLinear);

    // Tail RMS over the last `tailWindowMs`.
    const int tailFrames = juce::jmin (numFrames,
                                         static_cast<int> (std::round (sampleRate * tailWindowMs / 1000.0)));
    double tailSum = 0.0;
    if (tailFrames > 0)
    {
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float* data = buffer.getReadPointer (ch);
            for (int i = numFrames - tailFrames; i < numFrames; ++i)
            {
                const float x = data[i];
                tailSum += static_cast<double> (x) * static_cast<double> (x);
            }
        }
        const double tailMs = tailSum / (static_cast<double> (tailFrames) * numCh);
        a.tailRmsDbfs = linearToDb (static_cast<float> (std::sqrt (std::max (tailMs, 0.0))));
    }

    // Attack onset: first frame where any channel crosses the attack threshold.
    const float onsetThresh = dbToLinear (attackOnsetDbfs);
    a.attackOnsetMs = -1;
    for (int i = 0; i < numFrames && a.attackOnsetMs < 0; ++i)
    {
        for (int ch = 0; ch < numCh; ++ch)
        {
            if (std::fabs (buffer.getReadPointer (ch)[i]) >= onsetThresh)
            {
                a.attackOnsetMs = static_cast<int> (std::round (1000.0 * i / sampleRate));
                break;
            }
        }
    }

    a.clipping    = a.peakDbfs > clippingDbfs;
    a.silent      = a.peakDbfs < silentDbfs;
    a.underLevel  = ! a.silent && a.peakDbfs < underLevelDbfs;
    a.tailRinging = a.tailRmsDbfs > ringingDbfs;

    if (a.silent)
    {
        a.warnings.add ("No audio detected — check MIDI routing or audio input.");
        a.severity = CaptureAnalysis::Severity::Critical;
    }
    else if (a.clipping)
    {
        a.warnings.add ("Clipping — reduce input gain.");
        a.severity = CaptureAnalysis::Severity::Critical;
    }
    else
    {
        if (a.underLevel)
        {
            a.warnings.add ("Low input — peak below -24 dBFS, consider raising input gain.");
            a.severity = CaptureAnalysis::Severity::Warning;
        }
        if (a.tailRinging)
        {
            a.warnings.add ("Sample still loud at end — sustain or release too short.");
            a.severity = CaptureAnalysis::Severity::Warning;
        }
    }

    a.ok = a.error.isEmpty();

    juce::ignoreUnused (sustainMs, releaseMs);  // reserved for future per-phase analysis
    return a;
}

CaptureAnalysis CaptureAnalyzer::analyzeFile (const juce::File& wavFile,
                                               int sustainMs,
                                               int releaseMs)
{
    CaptureAnalysis a;

    if (! wavFile.existsAsFile())
    {
        a.error = "Capture file not found: " + wavFile.getFullPathName();
        a.severity = CaptureAnalysis::Severity::Critical;
        return a;
    }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (wavFile));
    if (reader == nullptr)
    {
        a.error = "Could not read capture: " + wavFile.getFileName();
        a.severity = CaptureAnalysis::Severity::Critical;
        return a;
    }

    const int numFrames = static_cast<int> (reader->lengthInSamples);
    const int numCh     = static_cast<int> (reader->numChannels);
    if (numFrames <= 0 || numCh <= 0)
    {
        a.error = "Empty capture file.";
        a.severity = CaptureAnalysis::Severity::Critical;
        return a;
    }

    juce::AudioBuffer<float> buffer (numCh, numFrames);
    if (! reader->read (&buffer, 0, numFrames, 0, true, numCh > 1))
    {
        a.error = "Read failed for capture: " + wavFile.getFileName();
        a.severity = CaptureAnalysis::Severity::Critical;
        return a;
    }

    return analyzeBuffer (buffer, reader->sampleRate, sustainMs, releaseMs);
}

} // namespace samplemachine
