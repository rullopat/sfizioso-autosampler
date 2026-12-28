#pragma once

#include "core/SamplingSession.h"

#include <juce_core/juce_core.h>

#include <cmath>

namespace samplemachine
{

class AudioRecorder
{
public:
    virtual ~AudioRecorder() = default;

    // dB → linear amplitude factor. Pure helper, header-only so
    // tests can call it without pulling in any audio-device modules.
    static float dbToLinear (float dB) noexcept
    {
        return std::pow (10.0f, dB / 20.0f);
    }

    // Per-batch capture format. WAV (default) preserves existing
    // behaviour; FLAC switches the writer's underlying juce::AudioFormat.
    // The audio thread is unaffected — both writers wrap the same RT-safe
    // ThreadedWriter, the codec change just makes the background thread
    // work harder.
    virtual bool startRecording (const juce::File& outputFile,
                                  SamplingSession::OutputFormat format
                                      = SamplingSession::OutputFormat::Wav,
                                  int bitDepth = 24) = 0;
    virtual void stopRecording() = 0;
    [[nodiscard]] virtual bool isRecording() const = 0;

    [[nodiscard]] virtual float getPeakLevel (int channel) const = 0;
    [[nodiscard]] virtual int getNumChannels() const = 0;

    // Pre-record gain trim, applied to incoming samples before
    // they hit the WAV writer and the peak meter. The default is a no-op so
    // test mocks can ignore it; both shipping recorders override and apply
    // the gain RT-safely in their audio callback.
    virtual void setInputGainDb (float /*dB*/) {}
};

} // namespace samplemachine
