#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

namespace samplemachine
{

struct CaptureAnalysis
{
    enum class Severity { Ok, Warning, Critical };

    bool   ok = false;
    float  peakDbfs        = -120.0f;
    float  rmsDbfs         = -120.0f;
    int    lengthMs        = 0;
    int    attackOnsetMs   = -1;        // ms until first sample exceeding the attack threshold; -1 = never
    float  tailRmsDbfs     = -120.0f;   // RMS of the last 100 ms
    bool   clipping        = false;
    bool   underLevel      = false;
    bool   silent          = false;
    bool   tailRinging     = false;
    Severity severity      = Severity::Ok;

    juce::StringArray warnings;
    juce::String      error;             // non-empty when the file/buffer could not be analyzed

    static juce::String severityToString (Severity s);
};

class CaptureAnalyzer
{
public:
    // Thresholds. Public so tests and UI can reference the same numbers the pre-flight test
    // baked into the spec.
    static constexpr float clippingDbfs   = -0.1f;
    static constexpr float underLevelDbfs = -24.0f;
    static constexpr float silentDbfs     = -60.0f;
    static constexpr float attackOnsetDbfs = -40.0f;
    static constexpr float ringingDbfs    = -40.0f;
    static constexpr int   tailWindowMs   = 100;

    static CaptureAnalysis analyzeBuffer (const juce::AudioBuffer<float>& buffer,
                                            double sampleRate,
                                            int sustainMs,
                                            int releaseMs);

    static CaptureAnalysis analyzeFile (const juce::File& wavFile,
                                         int sustainMs,
                                         int releaseMs);
};

} // namespace samplemachine
