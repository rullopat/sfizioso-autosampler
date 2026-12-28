#pragma once

#include "io/AudioRecorder.h"
#include <juce_audio_utils/juce_audio_utils.h>

#include <atomic>
#include <memory>
#include <vector>

namespace samplemachine
{

class StandaloneAudioRecorder : public AudioRecorder,
                                public juce::AudioIODeviceCallback
{
public:
    explicit StandaloneAudioRecorder (juce::AudioDeviceManager& dm);
    ~StandaloneAudioRecorder() override;

    bool startRecording (const juce::File& outputFile,
                          SamplingSession::OutputFormat format
                              = SamplingSession::OutputFormat::Wav,
                          int bitDepth = 24) override;
    void stopRecording() override;
    [[nodiscard]] bool isRecording() const override;

    [[nodiscard]] float getPeakLevel (int channel) const override;
    [[nodiscard]] int getNumChannels() const override;

    void setInputGainDb (float dB) override;

private:
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                           int numInputChannels,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    juce::AudioDeviceManager& deviceManager;
    juce::TimeSliceThread backgroundThread { "Sfizioso Autosampler Writer Thread" };

    mutable juce::CriticalSection writerLock;
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;

    std::atomic<double> currentSampleRate { 0.0 };
    std::atomic<int>    activeNumChannels { 0 };

    std::atomic<float> peakLeft  { 0.0f };
    std::atomic<float> peakRight { 0.0f };

    // Pre-record gain trim, set from the message thread via
    // setInputGainDb and read on every audio callback. Stored as a linear
    // amplitude factor so the audio thread can multiply without log/exp work.
    std::atomic<float> inputGainLinear { 1.0f };

    // Scratch buffer for gain-applied input copy; resized lazily on the audio
    // thread when the callback's numSamples grows. Keeps the input pointer
    // signature compatible with juce::AudioFormatWriter::write.
    juce::AudioBuffer<float> gainScratch;
    std::vector<const float*> gainScratchPtrs;
};

} // namespace samplemachine
