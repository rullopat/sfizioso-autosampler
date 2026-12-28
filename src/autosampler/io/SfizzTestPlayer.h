#pragma once

#include "core/AuditionScheduler.h"
#include "core/SamplingSession.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <memory>
#include <optional>

namespace sfz { class Sfizz; }
namespace sfizioso { using Sfizz = ::sfz::Sfizz; } // brand alias; full surface in <sfizioso.hpp>

namespace samplemachine
{

// Pre-flight playback engine. Shares its SFZ generation with the DAW path.
//
// Renders a captured WAV through the same sfizz engine the player plugin
// uses, loaded from the same SFZ text the DAW will see (built via
// SfzExporter::buildAuditionSfzText). The audition runs a real
// noteOn → wait sustainMs → noteOff → wait release-tail cycle so any bug
// that lives in the noteOff-triggered envelope or the global SFZ block is
// audible during the audition — an earlier truncated-release-tails bug was
// invisible to the old audition because it never sent noteOff.
//
// Built as an AudioIODeviceCallback the processor swaps onto its standalone
// AudioDeviceManager in place of the Hardware / HostedPlugin callback.
//
// Threading: prepare() and prepareForDevice() run on the message thread
// BEFORE the player is registered as a callback (sfizz load + setSampleRate
// are not RT-safe). start()/release() queue events that are flushed at the
// top of the next audioDeviceIOCallbackWithContext.
class SfizzTestPlayer : public juce::AudioIODeviceCallback
{
public:
    SfizzTestPlayer();
    ~SfizzTestPlayer() override;

    // Builds an audition SFZ via SfzExporter::buildAuditionSfzText and loads
    // it into the embedded sfizz synth. Must be called when the player is
    // NOT registered as an audio callback (sfizz load is not RT-safe).
    // Returns false if the WAV can't be parsed or the SFZ fails to load.
    bool prepare (const SamplingSession& session,
                  const juce::File& wavFile,
                  int noteNumber,
                  std::optional<int> layerValue);

    // Queues a noteOn for the next audio callback, then schedules a noteOff
    // sustainMs later. After noteOff, isPlaybackComplete() stays false until
    // releaseMs has elapsed AND sfizz reports zero active voices, so the
    // amp envelope's release tail (driven by ampeg_release in the audition
    // SFZ) is fully exercised before the editor reverts the Play button.
    void start   (int noteNumber, int velocity, int sustainMs, int releaseMs);
    void release (int noteNumber);
    void allNotesOff();

    [[nodiscard]] bool hasActiveVoices() const noexcept;

    // True once the queued noteOn has been dispatched, the scheduler has
    // walked through sustain + release, AND sfizz reports zero active voices.
    // Editor uses this to detect a natural playback end and revert the Play
    // button without needing the user to click Stop.
    [[nodiscard]] bool isPlaybackComplete() const noexcept;

    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                            int numInputChannels,
                                            float* const* outputChannelData,
                                            int numOutputChannels,
                                            int numSamples,
                                            const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

private:
    std::unique_ptr<sfizioso::Sfizz> synth;

    std::atomic<int>  pendingNoteOn         { -1 };
    std::atomic<int>  pendingVelocity       { 0 };
    std::atomic<int>  pendingNoteOff        { -1 };
    std::atomic<bool> pendingAllOff         { false };
    std::atomic<int>  pendingSustainMs      { -1 };
    std::atomic<int>  pendingReleaseMs      { -1 };
    std::atomic<int>  activeVoiceCount      { 0 };
    std::atomic<bool> noteOnDispatched      { true };   // false between start() and the next audio cb
    std::atomic<bool> auditionComplete      { false };  // set when scheduler reports Done

    AuditionScheduler scheduler;        // audio-thread only
    int               activeNoteNumber = -1;  // audio-thread only
    double            currentSampleRate = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SfizzTestPlayer)
};

} // namespace samplemachine
