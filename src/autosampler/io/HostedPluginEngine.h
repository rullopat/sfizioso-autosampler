#pragma once

#include "core/SamplingSession.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_processors/format/juce_AudioPluginFormatManagerHelpers.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <memory>

namespace samplemachine
{

// Hosts a single AU/VST3 instrument. Subscribes as an AudioIODeviceCallback on a
// shared juce::AudioDeviceManager — the device's audio thread drives processBlock,
// output is mirrored to both the device's outputs (monitoring) and the recording
// WAV writer. MIDI events queued from any thread are delivered on the next callback.
class HostedPluginEngine : public juce::AudioIODeviceCallback
{
public:
    explicit HostedPluginEngine (juce::AudioDeviceManager& dm);
    ~HostedPluginEngine() override;

    bool loadPluginFromFile (const juce::File& pluginFile, juce::String& errorOut);
    void unloadPlugin();

    [[nodiscard]] juce::String                getCurrentPluginName() const;
    [[nodiscard]] juce::AudioPluginInstance*  getPluginInstance() const noexcept;

    void pushNoteOn       (int channel, int note, juce::uint8 velocity);
    void pushNoteOff      (int channel, int note, juce::uint8 velocity = 0);
    void pushController   (int channel, int ccNumber, int value);
    void pushChannelAftertouch (int channel, int value);

    bool startRecording (const juce::File& outputFile,
                          SamplingSession::OutputFormat format
                              = SamplingSession::OutputFormat::Wav,
                          int bitDepth = 24);
    void stopRecording();
    [[nodiscard]] bool  isRecording() const;
    [[nodiscard]] float getPeakLevel (int channel) const;
    [[nodiscard]] int   getNumChannels() const;

    // Pre-record gain trim, applied to the rendered plugin output
    // before metering and writing. Set from the message thread.
    void setInputGainDb (float dB);

private:
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                           int numInputChannels,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    class AlwaysPlayingHead : public juce::AudioPlayHead
    {
    public:
        void setSampleRate (double sr) noexcept            { rate = sr; }
        void advance (juce::int64 numSamples) noexcept     { samplePosition += numSamples; }

        juce::Optional<PositionInfo> getPosition() const override
        {
            const auto pos = samplePosition.load();
            const auto sr  = rate.load();

            constexpr double bpm           = 120.0;
            const double samplesPerBeat    = sr * (60.0 / bpm);
            const double ppq               = samplesPerBeat > 0.0
                                               ? static_cast<double> (pos) / samplesPerBeat
                                               : 0.0;

            PositionInfo info;
            info.setIsPlaying    (true);
            info.setIsRecording  (false);
            info.setIsLooping    (false);
            info.setBpm          (bpm);
            juce::AudioPlayHead::TimeSignature ts;
            ts.numerator   = 4;
            ts.denominator = 4;
            info.setTimeSignature (ts);
            info.setTimeInSamples (pos);
            info.setTimeInSeconds (static_cast<double> (pos) / juce::jmax (1.0, sr));
            info.setPpqPosition   (ppq);
            info.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0);
            info.setFrameRate     (juce::AudioPlayHead::fps24);

            const auto ticks = juce::Time::getHighResolutionTicks();
            const auto tps   = juce::Time::getHighResolutionTicksPerSecond();
            if (tps > 0)
                info.setHostTimeNs (static_cast<juce::uint64> ((ticks * 1'000'000'000LL) / tps));

            return info;
        }

    private:
        std::atomic<juce::int64> samplePosition { 0 };
        std::atomic<double>      rate { 48000.0 };
    };

    juce::AudioDeviceManager& deviceManager;
    juce::AudioPluginFormatManager formatManager;
    AlwaysPlayingHead playHead;

    mutable juce::CriticalSection pluginLock;
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    juce::String currentPluginName;

    juce::CriticalSection midiLock;
    juce::MidiBuffer pendingMidi;

    juce::TimeSliceThread writerBackgroundThread { "Sfizioso Autosampler Hosted Writer" };
    mutable juce::CriticalSection writerLock;
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;

    std::atomic<float>  peakLeft   { 0.0f };
    std::atomic<float>  peakRight  { 0.0f };
    std::atomic<double> sampleRate { 0.0 };
    std::atomic<int>    blockSize  { 512 };
    std::atomic<int>    numOutputChannels { 0 };

    // Input gain (linear amplitude) applied to the plugin's
    // rendered output before metering / writing. Stored linear so the audio
    // thread does not need to call std::pow.
    std::atomic<float>  inputGainLinear { 1.0f };

    juce::AudioBuffer<float> renderBuffer;
};

} // namespace samplemachine
