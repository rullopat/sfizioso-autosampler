#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "io/StandaloneMidiSink.h"
#include "io/StandaloneAudioRecorder.h"
#include "io/HostedPluginEngine.h"
#include "io/HostedPluginMidiSink.h"
#include "io/HostedPluginAudioRecorder.h"
#include "io/SfizzTestPlayer.h"
#include "core/SamplingController.h"
#include "core/SamplingSession.h"

#include <optional>

namespace samplemachine
{

// Centralized APVTS parameter and state-property identifiers — kept here so
// editor + processor never drift out of sync. Numeric / choice / bool fields
// are exposed as APVTS parameters (so DAWs can automate them); free-form
// text fields persist as juce::var properties on apvts.state.
namespace ParamIds
{
    inline constexpr const char* lowNote          = "lowNote";
    inline constexpr const char* highNote         = "highNote";
    inline constexpr const char* noteStep         = "noteStep";
    inline constexpr const char* roundRobins      = "roundRobins";
    inline constexpr const char* velocityLayers   = "velocityLayers";
    inline constexpr const char* timbreLayers     = "timbreLayers";
    inline constexpr const char* timbreResponse   = "timbreResponse";
    inline constexpr const char* sustainMs        = "sustainMs";
    inline constexpr const char* releaseMs        = "releaseMs";
    inline constexpr const char* lengthMode       = "lengthMode";
    inline constexpr const char* velocityResponse = "velocityResponse";
    inline constexpr const char* loopMode         = "loopMode";
    // % values are search-window bounds, not literal loop_start/end.
    inline constexpr const char* loopStartPct     = "loopStartPct";
    inline constexpr const char* loopEndPct       = "loopEndPct";
    // Tunable crossfade kept as an app-specific
    // extra. LoopMode::SearchXFade emits this value; LoopMode::Search ignores it.
    inline constexpr const char* loopCrossfade    = "loopCrossfade";
    inline constexpr const char* oneShot          = "oneShot";
    inline constexpr const char* inputGainDb      = "inputGainDb";
    // Capture file format. ChoiceParam, "WAV" (0, default) / "FLAC" (1).
    inline constexpr const char* outputFormat     = "outputFormat";
    // Output container. ChoiceParam, "Folder" (0, default) / ".sfzbundle" (1).
    inline constexpr const char* bundleFormat     = "bundleFormat";
    // Release length gate for the Loop & Release editor. The release
    // marker flips this Manual so the engine emits ampeg_release at the chosen
    // value; Auto keeps the historical fixed ampeg_release=10.0. (The abandoned
    // ADSR attack/decay/sustain param surface + sfzEnvelopeMode were removed —
    // attack/decay are baked into the captured WAV, so emitting them would just
    // stack a second envelope. The engine keeps its FullAdsr path.)
    inline constexpr const char* envReleaseAuto   = "envReleaseAuto";
    // Loop & Release editor: manual sustain-loop placement (fractions of
    // the sample length) gated by loopManual. When off, the search-window
    // analyzer (loopStartPct/loopEndPct) runs as before.
    inline constexpr const char* loopStartFrac    = "loopStartFrac";
    inline constexpr const char* loopEndFrac      = "loopEndFrac";
    inline constexpr const char* loopManual       = "loopManual";
}

namespace StateProps
{
    inline constexpr const char* instrumentName    = "instrumentName";
    inline constexpr const char* patchName         = "patchName";
    inline constexpr const char* outputFolderPath  = "outputFolderPath";
    // Timbre-layer capture
    inline constexpr const char* layerSource       = "layerSource";   // "none" | "cc" | "channelAftertouch" | "modWheel"
    inline constexpr const char* layerCcNumber     = "layerCcNumber"; // int as string
    inline constexpr const char* layerValues       = "layerValues";   // comma-separated ints
    // WebView editor: written-WAV bit depth ("16" | "24" | "32"), 24 if absent.
    // Kept as a free-form state prop rather than an APVTS choice because it's
    // a writer-side setting (no DSP automation surface needed).
    inline constexpr const char* captureBitDepth   = "captureBitDepth";
}

class SfiziosoAutosamplerProcessor : public juce::AudioProcessor,
                               private juce::AudioProcessorValueTreeState::Listener
{
public:
    SfiziosoAutosamplerProcessor();
    ~SfiziosoAutosamplerProcessor() override;

    enum class StandaloneMode
    {
        Hardware,       // MIDI device + audio interface input
        HostedPlugin    // internally-hosted AU/VST3 instrument
    };

    StandaloneMidiSink&        getStandaloneMidiSink() noexcept { return standaloneSink; }
    StandaloneAudioRecorder*   getStandaloneAudioRecorder();
    SamplingController*        getSamplingController();

    HostedPluginEngine*        getHostedPluginEngine();

    juce::AudioDeviceManager&  getStandaloneDeviceManager();

    [[nodiscard]] StandaloneMode getStandaloneMode() const noexcept { return standaloneMode; }
    void                       setStandaloneMode (StandaloneMode);

    // Reset every SAMPLING-form value to its default: all APVTS parameters plus
    // the free-form text props (instrument / patch / output folder / timbre-layer
    // fields / bit depth). Leaves the audio device, sub-mode, and loaded hosted
    // plugin alone — those aren't form "defaults". Drives the Reset button.
    void                       resetFormToDefaults();

    AudioRecorder*             getActiveAudioRecorder();
    MidiSink&                  getActiveMidiSink();

    // Pre-flight test playback. The sfizz player swaps in as the
    // active audio callback while a captured WAV is auditioned, then
    // ensureActiveCallbackRegistered() restores the Hardware / HostedPlugin
    // callback when playback ends or a fresh capture starts.
    SfizzTestPlayer*           getSfizzTestPlayer();
    juce::File                 getTestCaptureFile() const;
    // Takes the SamplingSession so the audition's SFZ + timing
    // (sustainMs / releaseMs) match what the DAW would do with the same
    // session.
    bool                       beginTestPlayback (const SamplingSession& session,
                                                   const juce::File& wavFile,
                                                   int noteNumber,
                                                   int velocity,
                                                   std::optional<int> layerValue);
    void                       stopTestPlayback();
    // Polled from the editor timer: if a test audition has played out (release
    // tail done + zero active voices), tear it down so the UI reverts Stop → Play
    // on its own. Returns true if it stopped playback on this call.
    bool                       pollTestPlaybackFinished();
    [[nodiscard]] bool         isTestPlaybackActive() const noexcept { return testPlaybackActive; }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override            { return JucePlugin_Name; }
    bool acceptsMidi() const override                       { return true; }
    bool producesMidi() const override                      { return true; }
    bool isMidiEffect() const override                      { return false; }
    double getTailLengthSeconds() const override            { return 0.0; }

    int getNumPrograms() override                           { return 1; }
    int getCurrentProgram() override                        { return 0; }
    void setCurrentProgram (int) override                   {}
    const juce::String getProgramName (int) override        { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getApvts() noexcept { return apvts; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void ensureActiveCallbackRegistered();

    // Opens the shared device OUTPUT-ONLY in HostedPlugin mode (the synth is
    // rendered internally — no audio input is used), and restores a real input
    // device in Hardware mode (where an external instrument is recorded). This
    // stops a phantom/virtual input device left selected in the saved config
    // (e.g. a videoconf driver) from stalling the duplex IO proc and starving
    // the hosted plugin of callbacks.
    void applyDeviceInputForMode();

    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void pushInputGainToRecorders (float dB);

    juce::AudioProcessorValueTreeState apvts;
    StandaloneMidiSink standaloneSink;
    std::unique_ptr<StandaloneAudioRecorder> standaloneRecorder;
    std::unique_ptr<HostedPluginEngine>        hostedEngine;
    std::unique_ptr<HostedPluginMidiSink>      hostedMidi;
    std::unique_ptr<HostedPluginAudioRecorder> hostedAudio;
    std::unique_ptr<SfizzTestPlayer>           sfizzPlayer;
    std::unique_ptr<SamplingController> samplingController;
    StandaloneMode standaloneMode = StandaloneMode::Hardware;
    bool testPlaybackActive = false;
    // The input device the user had configured before HostedPlugin mode forced
    // the device output-only — restored when switching back to Hardware mode.
    juce::String savedHardwareInputDevice;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SfiziosoAutosamplerProcessor)
};

} // namespace samplemachine
