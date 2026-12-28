#pragma once

#include "io/AudioRecorder.h"

namespace samplemachine
{

class HostedPluginEngine;

class HostedPluginAudioRecorder : public AudioRecorder
{
public:
    explicit HostedPluginAudioRecorder (HostedPluginEngine& e) : engine (e) {}

    bool startRecording (const juce::File& outputFile,
                          SamplingSession::OutputFormat format
                              = SamplingSession::OutputFormat::Wav,
                          int bitDepth = 24) override;
    void stopRecording() override;
    [[nodiscard]] bool  isRecording() const override;
    [[nodiscard]] float getPeakLevel (int channel) const override;
    [[nodiscard]] int   getNumChannels() const override;

    void setInputGainDb (float dB) override;

private:
    HostedPluginEngine& engine;
};

} // namespace samplemachine
