#include "PluginProcessor.h"
#include "PluginEditor.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace samplemachine
{

SfiziosoAutosamplerProcessor::SfiziosoAutosamplerProcessor()
    // No input bus: processBlock is a no-op and all sampling I/O flows through
    // the separate standaloneDeviceManager, not the wrapper's audio chain.
    // Declaring an input made JUCE's Standalone wrapper assume a feedback loop
    // and show its "Audio input is muted…" notification bar; with output only,
    // the wrapper has nothing to mute and the bar never appears.
    : AudioProcessor (BusesProperties()
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    // Seed string-typed config as ValueTree properties on apvts.state so they
    // round-trip through getStateInformation alongside the APVTS parameters.
    if (! apvts.state.hasProperty (StateProps::instrumentName))
        apvts.state.setProperty (StateProps::instrumentName, "Instrument", nullptr);
    if (! apvts.state.hasProperty (StateProps::outputFolderPath))
    {
        const auto defaultFolder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                       .getChildFile ("Sfizioso Autosampler Recordings");
        apvts.state.setProperty (StateProps::outputFolderPath, defaultFolder.getFullPathName(), nullptr);
    }
    // Forward inputGainDb edits to whichever recorder backend is
    // active. The actual value gets pushed each time a recorder is created,
    // and on every parameter change here.
    apvts.addParameterListener (ParamIds::inputGainDb, this);
}

SfiziosoAutosamplerProcessor::~SfiziosoAutosamplerProcessor()
{
    apvts.removeParameterListener (ParamIds::inputGainDb, this);
}

juce::AudioProcessorValueTreeState::ParameterLayout SfiziosoAutosamplerProcessor::createParameterLayout()
{
    using IntParam    = juce::AudioParameterInt;
    using BoolParam   = juce::AudioParameterBool;
    using ChoiceParam = juce::AudioParameterChoice;
    using FloatParam  = juce::AudioParameterFloat;

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Defaults match Logic Pro Auto Sampler so first-time users land on a
    // familiar configuration: C2..B6, 6-semitone step, 10 s sustain, 1 RR.
    layout.add (
        std::make_unique<IntParam> (juce::ParameterID { ParamIds::lowNote,     1 }, "Low Note",     0, 127, 36),
        std::make_unique<IntParam> (juce::ParameterID { ParamIds::highNote,    1 }, "High Note",    0, 127, 95),
        std::make_unique<IntParam> (juce::ParameterID { ParamIds::noteStep,    1 }, "Note Step",    1,  24,  6),
        std::make_unique<IntParam> (juce::ParameterID { ParamIds::roundRobins, 1 }, "Round Robins", 1,  32,  1),
        std::make_unique<IntParam> (juce::ParameterID { ParamIds::velocityLayers, 1 }, "Velocity Layers", 1, 16, 1),
        // Timbre-layer count. The editor spreads N evenly across 0..127
        // for the chosen modulation source (replaces the old free-form values list).
        std::make_unique<IntParam> (juce::ParameterID { ParamIds::timbreLayers, 1 }, "Timbre Layers", 1, 16, 4),
        // Timbre-layer crossfade response. Mirrors Velocity Response's
        // curve set; shapes how the player blends across the modulation domain.
        std::make_unique<ChoiceParam> (juce::ParameterID { ParamIds::timbreResponse, 1 }, "Timbre Response",
                                        juce::StringArray { "Linear", "Log1", "Log2", "Log3",
                                                             "Exp1",  "Exp2", "Exp3" }, 0),
        std::make_unique<IntParam> (juce::ParameterID { ParamIds::sustainMs,   1 }, "Sustain (ms)", 100, 30000, 10000),
        // Release slider kept as an app-specific
        // extra. Logic only times Sustain, but hardware-synth pads with
        // multi-second tails need an operator-tunable post-Note-Off window.
        std::make_unique<IntParam> (juce::ParameterID { ParamIds::releaseMs,   1 }, "Release (ms)", 0,   30000, 1500),
        std::make_unique<ChoiceParam> (juce::ParameterID { ParamIds::lengthMode, 1 }, "Length Mode",
                                        juce::StringArray { "Fixed time", "dB threshold" }, 1),
        // 7 velocity curves (Linear + Log1..3 + Exp1..3).
        std::make_unique<ChoiceParam> (juce::ParameterID { ParamIds::velocityResponse, 1 }, "Velocity Response",
                                        juce::StringArray { "Linear", "Log1", "Log2", "Log3",
                                                             "Exp1",  "Exp2", "Exp3" }, 0),
        // Auto-Loop matches Logic's algorithm-based dropdown. Logic
        // also exposes "Search w/ Rev XFade" and "Penrose Machine"; we
        // haven't implemented those yet so we don't list them.
        std::make_unique<ChoiceParam> (juce::ParameterID { ParamIds::loopMode, 1 }, "Auto-Loop",
                                        juce::StringArray { "None", "Search", "Search with XFade" }, 1),
        std::make_unique<IntParam>   (juce::ParameterID { ParamIds::loopStartPct, 1 }, "Auto Loop Start (%)", 0, 100, 40),
        std::make_unique<IntParam>   (juce::ParameterID { ParamIds::loopEndPct,   1 }, "Auto Loop End (%)",   0, 100, 90),
        // Loop crossfade length (SearchXFade only). The loop wrap is now
        // phase-aligned, so the crossfade is just SEAM POLISH for content that
        // can't be perfectly looped (noise/breath, detuned/chorused, evolving, or
        // wide-stereo material) — not the primary smoother it used to be. Default
        // dropped from 0.25 s (the old "crossfade is the only fix" era, which
        // caused the long-xfade cancellation bump) to a light 0.02 s; 0 is fine on
        // a clean periodic source.
        std::make_unique<FloatParam> (juce::ParameterID { ParamIds::loopCrossfade, 1 }, "Loop crossfade (s)",
                                       juce::NormalisableRange<float> (0.0f, 2.0f, 0.01f), 0.02f),
        std::make_unique<BoolParam>  (juce::ParameterID { ParamIds::oneShot,       1 }, "One Shot", false),
        std::make_unique<FloatParam> (juce::ParameterID { ParamIds::inputGainDb,   1 }, "Input Gain (dB)",
                                       juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f));

    // Capture file format combobox. WAV is the default to preserve
    // existing behaviour for operators who edit captures in a DAW; FLAC is
    // the opt-in for ~50%-smaller packs that drop straight into the Player
    // or feed a later bundling step with one less encode.
    layout.add (
        std::make_unique<ChoiceParam> (juce::ParameterID { ParamIds::outputFormat, 1 }, "Output format",
                                        juce::StringArray { "WAV", "FLAC" }, 0));

    layout.add (
        std::make_unique<ChoiceParam> (juce::ParameterID { ParamIds::bundleFormat, 1 }, "Bundle format",
                                        juce::StringArray { "Folder", ".sfzbundle" }, 0));

    // Release-length gate for the Loop & Release editor. Auto (default)
    // keeps the historical fixed ampeg_release=10.0; the release marker flips it
    // Manual so the engine emits the operator's release time. (The ADSR
    // attack/decay/sustain params + sfzEnvelopeMode were removed — they'd stack a
    // second envelope on the already-baked capture. The engine keeps its FullAdsr path.)
    layout.add (
        std::make_unique<BoolParam>   (juce::ParameterID { ParamIds::envReleaseAuto, 1 }, "Env Release Auto", true));

    // Loop & Release editor. Manual loop points as fractions (0..1) of
    // the sample length, gated by loopManual; default Auto (search window).
    layout.add (
        std::make_unique<FloatParam> (juce::ParameterID { ParamIds::loopStartFrac, 1 }, "Loop Start",
                                       juce::NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.40f),
        std::make_unique<FloatParam> (juce::ParameterID { ParamIds::loopEndFrac,   1 }, "Loop End",
                                       juce::NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.90f),
        std::make_unique<BoolParam>  (juce::ParameterID { ParamIds::loopManual,    1 }, "Loop Manual", false));

    return layout;
}

juce::AudioDeviceManager& SfiziosoAutosamplerProcessor::getStandaloneDeviceManager()
{
    // Share the JUCE Standalone wrapper's `deviceManager` instead of
    // owning a second one. Two AudioDeviceManager instances opening the same
    // physical device caused continuous distortion in HostedPlugin monitor —
    // CoreAudio runs both clients but their callback chains drift against
    // each other and double-write the device output.
    //
    // The wrapper guarantees `currentInstance` is set before our processor's
    // constructor runs (StandalonePluginHolder::handleCreatePlugin in its
    // constructor body sets currentInstance first, then creates the
    // processor). The autosampler is Standalone-only, so this
    // is the only build path we ever exercise.
   #if JucePlugin_Build_Standalone
    auto* holder = juce::StandalonePluginHolder::getInstance();
    jassert (holder != nullptr);
    return holder->deviceManager;
   #else
    static juce::AudioDeviceManager dummy;
    jassertfalse;   // SfiziosoAutosampler is Standalone-only.
    return dummy;
   #endif
}

StandaloneAudioRecorder* SfiziosoAutosamplerProcessor::getStandaloneAudioRecorder()
{
    if (standaloneRecorder == nullptr)
    {
        standaloneRecorder = std::make_unique<StandaloneAudioRecorder> (getStandaloneDeviceManager());
        standaloneRecorder->setInputGainDb (*apvts.getRawParameterValue (ParamIds::inputGainDb));
    }
    return standaloneRecorder.get();
}

HostedPluginEngine* SfiziosoAutosamplerProcessor::getHostedPluginEngine()
{
    if (hostedEngine == nullptr)
    {
        hostedEngine = std::make_unique<HostedPluginEngine> (getStandaloneDeviceManager());
        hostedMidi   = std::make_unique<HostedPluginMidiSink> (*hostedEngine);
        hostedAudio  = std::make_unique<HostedPluginAudioRecorder> (*hostedEngine);
        hostedAudio->setInputGainDb (*apvts.getRawParameterValue (ParamIds::inputGainDb));
    }
    return hostedEngine.get();
}

void SfiziosoAutosamplerProcessor::parameterChanged (const juce::String& parameterID, float newValue)
{
    if (parameterID == ParamIds::inputGainDb)
        pushInputGainToRecorders (newValue);
}

void SfiziosoAutosamplerProcessor::pushInputGainToRecorders (float dB)
{
    if (standaloneRecorder != nullptr)
        standaloneRecorder->setInputGainDb (dB);
    if (hostedAudio != nullptr)
        hostedAudio->setInputGainDb (dB);
}

void SfiziosoAutosamplerProcessor::ensureActiveCallbackRegistered()
{
    auto& dm = getStandaloneDeviceManager();

    // Drop all three first, then add the active one. Idempotent — safe to
    // call repeatedly. Test playback owns the device while active and is
    // restored to the recording callback by stopTestPlayback().
    if (standaloneRecorder != nullptr)
        dm.removeAudioCallback (standaloneRecorder.get());
    if (hostedEngine != nullptr)
        dm.removeAudioCallback (hostedEngine.get());
    if (sfizzPlayer != nullptr)
        dm.removeAudioCallback (sfizzPlayer.get());

    if (testPlaybackActive && sfizzPlayer != nullptr)
    {
        dm.addAudioCallback (sfizzPlayer.get());
        return;
    }

    if (standaloneMode == StandaloneMode::Hardware)
    {
        auto* rec = getStandaloneAudioRecorder();
        if (rec != nullptr)
            dm.addAudioCallback (rec);
    }
    else
    {
        auto* eng = getHostedPluginEngine();
        if (eng != nullptr)
            dm.addAudioCallback (eng);
    }
}

SfizzTestPlayer* SfiziosoAutosamplerProcessor::getSfizzTestPlayer()
{
    if (sfizzPlayer == nullptr)
        sfizzPlayer = std::make_unique<SfizzTestPlayer>();
    return sfizzPlayer.get();
}

juce::File SfiziosoAutosamplerProcessor::getTestCaptureFile() const
{
    return juce::File::getSpecialLocation (juce::File::tempDirectory)
               .getChildFile ("SfiziosoAutosampler")
               .getChildFile ("test_capture.wav");
}

bool SfiziosoAutosamplerProcessor::beginTestPlayback (const SamplingSession& session,
                                                 const juce::File& wavFile,
                                                 int noteNumber,
                                                 int velocity,
                                                 std::optional<int> layerValue)
{
    auto* player = getSfizzTestPlayer();
    if (player == nullptr)
        return false;

    // Make sure the recording callback is detached before sfizz loads (sfizz
    // load is not RT-safe and prepare() / setSampleRate run on the message
    // thread).
    testPlaybackActive = false;
    ensureActiveCallbackRegistered();   // drops the player too if it was up

    if (! player->prepare (session, wavFile, noteNumber, layerValue))
        return false;

    testPlaybackActive = true;
    ensureActiveCallbackRegistered();   // installs the player

    // Sustain/release flow from the session so the audition cycles
    // noteOn → noteOff → release tail the same way the DAW would.
    //
    // A loop only does anything when the note is held LONGER than the
    // sample's natural length — that's the whole point of looping. The capture's
    // own sustain (session.sustainMs) is ~the recorded length, so note-off lands
    // right as the playhead first reaches loop_end and the loop never audibly
    // repeats: the audition sounds like a one-shot and the loop boundaries seem
    // ignored. When a loop is in play, hold for the full capture length plus a
    // few seconds of loop tail so the loop clearly cycles before release.
    int auditionSustainMs = session.sustainMs;
    if (! session.oneShot && session.loopMode != SamplingSession::LoopMode::None)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (wavFile));
        if (reader != nullptr && reader->sampleRate > 0.0 && reader->lengthInSamples > 0)
        {
            constexpr int kLoopAuditionTailMs = 4000;
            const int lenMs = static_cast<int> (1000.0 * static_cast<double> (reader->lengthInSamples)
                                                       / reader->sampleRate);
            auditionSustainMs = juce::jmax (session.sustainMs, lenMs + kLoopAuditionTailMs);
        }
    }

    player->start (noteNumber, velocity, auditionSustainMs, session.releaseMs);
    return true;
}

void SfiziosoAutosamplerProcessor::stopTestPlayback()
{
    if (! testPlaybackActive)
        return;

    if (sfizzPlayer != nullptr)
        sfizzPlayer->allNotesOff();

    testPlaybackActive = false;
    ensureActiveCallbackRegistered();   // restores Hardware / HostedPlugin callback
}

bool SfiziosoAutosamplerProcessor::pollTestPlaybackFinished()
{
    if (! testPlaybackActive || sfizzPlayer == nullptr)
        return false;
    if (! sfizzPlayer->isPlaybackComplete())
        return false;

    stopTestPlayback();
    return true;
}

void SfiziosoAutosamplerProcessor::applyDeviceInputForMode()
{
    auto& dm = getStandaloneDeviceManager();
    auto setup = dm.getAudioDeviceSetup();

    if (standaloneMode == StandaloneMode::HostedPlugin)
    {
        // Remember the input so Hardware mode can restore it, then open the
        // device output-only. A virtual/phantom input device that isn't being
        // serviced (a videoconf driver, an idle aggregate) would otherwise stop
        // the duplex IO proc from ever firing — the device reports playing but
        // delivers zero callbacks, and the hosted synth's watchdog flags itself
        // suspended.
        if (setup.inputDeviceName.isNotEmpty())
            savedHardwareInputDevice = setup.inputDeviceName;

        const bool alreadyOutputOnly = setup.inputDeviceName.isEmpty()
                                    && ! setup.useDefaultInputChannels
                                    && setup.inputChannels.isZero();
        if (alreadyOutputOnly)
            return;

        setup.inputDeviceName         = {};
        setup.useDefaultInputChannels = false;
        setup.inputChannels.clear();
        dm.setAudioDeviceSetup (setup, true);
    }
    else
    {
        // Hardware mode records an external instrument, so it needs an input.
        // Restore whatever was selected before HostedPlugin forced output-only;
        // if nothing was stashed we leave the saved config untouched (the user's
        // own Audio-settings choice stands).
        if (setup.inputDeviceName.isEmpty() && savedHardwareInputDevice.isNotEmpty())
        {
            setup.inputDeviceName         = savedHardwareInputDevice;
            setup.useDefaultInputChannels = true;
            dm.setAudioDeviceSetup (setup, true);
        }
    }
}

void SfiziosoAutosamplerProcessor::setStandaloneMode (StandaloneMode m)
{
    if (m == standaloneMode)
        return;

    if (samplingController != nullptr
        && samplingController->getState() == SamplingController::State::Running)
        samplingController->cancel();

    if (testPlaybackActive && sfizzPlayer != nullptr)
        sfizzPlayer->allNotesOff();
    testPlaybackActive = false;

    standaloneMode = m;
    samplingController.reset();
    applyDeviceInputForMode();
    ensureActiveCallbackRegistered();
}

void SfiziosoAutosamplerProcessor::resetFormToDefaults()
{
    // APVTS parameters → their declared defaults. setValueNotifyingHost takes the
    // normalised default; the WebView attachments relay each change back to the UI
    // sliders, so they update without an explicit refresh.
    for (auto* p : getParameters())
        p->setValueNotifyingHost (p->getDefaultValue());

    // Free-form text props back to their seed values (see the constructor).
    auto& st = apvts.state;
    const auto defaultFolder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                   .getChildFile ("Sfizioso Autosampler Recordings");
    st.setProperty (StateProps::instrumentName,   "Instrument", nullptr);
    st.setProperty (StateProps::patchName,        juce::String(), nullptr);
    st.setProperty (StateProps::outputFolderPath, defaultFolder.getFullPathName(), nullptr);
    st.setProperty (StateProps::layerSource,      juce::String(), nullptr);   // → none
    st.setProperty (StateProps::layerCcNumber,    juce::String(), nullptr);
    st.setProperty (StateProps::layerValues,      juce::String(), nullptr);
    st.setProperty (StateProps::captureBitDepth,  juce::String(), nullptr);   // → 24 (getProp fallback)
}

AudioRecorder* SfiziosoAutosamplerProcessor::getActiveAudioRecorder()
{
    ensureActiveCallbackRegistered();
    if (standaloneMode == StandaloneMode::HostedPlugin)
        return hostedAudio.get();
    return standaloneRecorder.get();
}

MidiSink& SfiziosoAutosamplerProcessor::getActiveMidiSink()
{
    ensureActiveCallbackRegistered();
    if (standaloneMode == StandaloneMode::HostedPlugin)
        return *hostedMidi;
    return standaloneSink;
}

SamplingController* SfiziosoAutosamplerProcessor::getSamplingController()
{
    if (samplingController == nullptr)
        if (auto* rec = getActiveAudioRecorder())
            samplingController = std::make_unique<SamplingController> (getActiveMidiSink(), *rec);

    return samplingController.get();
}

void SfiziosoAutosamplerProcessor::prepareToPlay (double, int) {}

void SfiziosoAutosamplerProcessor::releaseResources() {}

bool SfiziosoAutosamplerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainOut = layouts.getMainOutputChannelSet();
    const auto& mainIn  = layouts.getMainInputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    // Output-only is the norm now (no input bus); also accept a matching input
    // if a host ever supplies one.
    return mainIn.isDisabled() || mainIn == mainOut;
}

void SfiziosoAutosamplerProcessor::processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) {}

juce::AudioProcessorEditor* SfiziosoAutosamplerProcessor::createEditor()
{
    return new SfiziosoAutosamplerEditor (*this);
}

void SfiziosoAutosamplerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto state = apvts.copyState(); state.isValid())
        if (auto xml = state.createXml())
            copyXmlToBinary (*xml, destData);
}

void SfiziosoAutosamplerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

} // namespace samplemachine

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new samplemachine::SfiziosoAutosamplerProcessor();
}
