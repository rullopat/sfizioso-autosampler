#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include "PluginProcessor.h"
#include "core/SamplingSession.h"

namespace samplemachine
{

// WebView + React editor. Member declaration order is intentional —
// the WebBrowserComponent's lambdas reference relays in withOptionsFrom, and
// any ParameterAttachments reference the WebBrowserComponent; C++ destroys
// in reverse, so the order MUST be: relays → webview → attachments.
class SfiziosoAutosamplerEditor : public juce::AudioProcessorEditor,
                            private juce::Timer
{
public:
    explicit SfiziosoAutosamplerEditor (SfiziosoAutosamplerProcessor&);
    ~SfiziosoAutosamplerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using ResourceResult = std::optional<juce::WebBrowserComponent::Resource>;
    using NativeFnCompletion = juce::WebBrowserComponent::NativeFunctionCompletion;

    ResourceResult getResource (const juce::String& url);
    void timerCallback() override;

    // Status / state-prop bridge
    juce::var       makeStatusObject() const;
    void            handleGetStatus      (const juce::Array<juce::var>&, NativeFnCompletion);
    void            handleSetStateProp   (const juce::Array<juce::var>&, NativeFnCompletion);
    void            handleResetToDefaults (const juce::Array<juce::var>&, NativeFnCompletion);
    void            handleSetStandaloneMode (const juce::Array<juce::var>&, NativeFnCompletion);

    // Output folder
    void            handleChooseOutputFolder (const juce::Array<juce::var>&, NativeFnCompletion);
    void            handleRevealInFinder     (const juce::Array<juce::var>&, NativeFnCompletion);

    // Sampling control
    void            handleStartSampling   (const juce::Array<juce::var>&, NativeFnCompletion);
    void            handleCancelSampling  (const juce::Array<juce::var>&, NativeFnCompletion);

    // Native dialogs (kept native — wrapping these in HTML is out of scope for this slice)
    void            handleOpenAudioSettings (const juce::Array<juce::var>&, NativeFnCompletion);
    void            handleSelectMidiDevice  (const juce::Array<juce::var>&, NativeFnCompletion);
    void            handleLoadHostedPlugin  (const juce::Array<juce::var>&, NativeFnCompletion);
    void            handleOpenPluginWindow  (const juce::Array<juce::var>&, NativeFnCompletion);
    void            handleSetSampleRate     (const juce::Array<juce::var>&, NativeFnCompletion);

    // Pre-flight test capture + playback
    void            handleStartTestCapture  (const juce::Array<juce::var>&, NativeFnCompletion);
    void            handlePlayTestCapture   (const juce::Array<juce::var>&, NativeFnCompletion);
    void            handleStopTestPlayback  (const juce::Array<juce::var>&, NativeFnCompletion);

    // Analyze the last test capture into a downsampled envelope curve
    // + ADSR landmarks for the visual envelope editor.
    void            handleAnalyzeTestEnvelope (const juce::Array<juce::var>&, NativeFnCompletion);

    SamplingSession buildSession() const;

    SfiziosoAutosamplerProcessor& processor;

    // --- Relays (declared first; lambdas inside withOptionsFrom hold refs) ---
    juce::WebSliderRelay       lowNoteRelay          { "lowNote" };
    juce::WebSliderRelay       highNoteRelay         { "highNote" };
    juce::WebSliderRelay       noteStepRelay         { "noteStep" };
    juce::WebSliderRelay       roundRobinsRelay      { "roundRobins" };
    juce::WebSliderRelay       velocityLayersRelay   { "velocityLayers" };
    juce::WebSliderRelay       timbreLayersRelay     { "timbreLayers" };
    juce::WebSliderRelay       sustainMsRelay        { "sustainMs" };
    juce::WebSliderRelay       releaseMsRelay        { "releaseMs" };
    juce::WebComboBoxRelay     lengthModeRelay       { "lengthMode" };
    juce::WebComboBoxRelay     velocityResponseRelay { "velocityResponse" };
    juce::WebComboBoxRelay     timbreResponseRelay   { "timbreResponse" };
    juce::WebComboBoxRelay     loopModeRelay         { "loopMode" };
    juce::WebSliderRelay       loopStartPctRelay     { "loopStartPct" };
    juce::WebSliderRelay       loopEndPctRelay       { "loopEndPct" };
    juce::WebSliderRelay       loopCrossfadeRelay    { "loopCrossfade" };
    juce::WebToggleButtonRelay oneShotRelay          { "oneShot" };
    juce::WebSliderRelay       inputGainDbRelay      { "inputGainDb" };
    juce::WebComboBoxRelay     outputFormatRelay     { "outputFormat" };
    juce::WebComboBoxRelay     bundleFormatRelay     { "bundleFormat" };
    // Loop & Release editor: release-length gate (release marker).
    juce::WebToggleButtonRelay envReleaseAutoRelay   { "envReleaseAuto" };
    // Loop & Release editor
    juce::WebSliderRelay       loopStartFracRelay    { "loopStartFrac" };
    juce::WebSliderRelay       loopEndFracRelay      { "loopEndFrac" };
    juce::WebToggleButtonRelay loopManualRelay       { "loopManual" };

    // --- Embedded UI bundle ---
    std::unique_ptr<juce::MemoryInputStream> uiZipStream;
    std::unique_ptr<juce::ZipFile>           uiZip;

    // --- WebView (after relays, before attachments) ---
    std::unique_ptr<juce::WebBrowserComponent> webView;

    // --- Attachments (last; destroyed first) ---
    std::unique_ptr<juce::WebSliderParameterAttachment>       lowNoteAttach;
    std::unique_ptr<juce::WebSliderParameterAttachment>       highNoteAttach;
    std::unique_ptr<juce::WebSliderParameterAttachment>       noteStepAttach;
    std::unique_ptr<juce::WebSliderParameterAttachment>       roundRobinsAttach;
    std::unique_ptr<juce::WebSliderParameterAttachment>       velocityLayersAttach;
    std::unique_ptr<juce::WebSliderParameterAttachment>       timbreLayersAttach;
    std::unique_ptr<juce::WebSliderParameterAttachment>       sustainMsAttach;
    std::unique_ptr<juce::WebSliderParameterAttachment>       releaseMsAttach;
    std::unique_ptr<juce::WebComboBoxParameterAttachment>     lengthModeAttach;
    std::unique_ptr<juce::WebComboBoxParameterAttachment>     velocityResponseAttach;
    std::unique_ptr<juce::WebComboBoxParameterAttachment>     timbreResponseAttach;
    std::unique_ptr<juce::WebComboBoxParameterAttachment>     loopModeAttach;
    std::unique_ptr<juce::WebSliderParameterAttachment>       loopStartPctAttach;
    std::unique_ptr<juce::WebSliderParameterAttachment>       loopEndPctAttach;
    std::unique_ptr<juce::WebSliderParameterAttachment>       loopCrossfadeAttach;
    std::unique_ptr<juce::WebToggleButtonParameterAttachment> oneShotAttach;
    std::unique_ptr<juce::WebSliderParameterAttachment>       inputGainDbAttach;
    std::unique_ptr<juce::WebComboBoxParameterAttachment>     outputFormatAttach;
    std::unique_ptr<juce::WebComboBoxParameterAttachment>     bundleFormatAttach;
    // Loop & Release editor: release-length gate (release marker).
    std::unique_ptr<juce::WebToggleButtonParameterAttachment> envReleaseAutoAttach;
    // Loop & Release editor
    std::unique_ptr<juce::WebSliderParameterAttachment>       loopStartFracAttach;
    std::unique_ptr<juce::WebSliderParameterAttachment>       loopEndFracAttach;
    std::unique_ptr<juce::WebToggleButtonParameterAttachment> loopManualAttach;

    // Async file/folder choosers (separate handles so a hosted-plugin chooser
    // and an output-folder chooser can be in flight at the same time)
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::FileChooser> pluginChooser;
    // Plugin's own editor — opened in a juce::DialogWindow that the user can
    // close manually; we keep the launched window so subsequent clicks bring
    // it to front instead of opening a second copy. SafePointer because a
    // launchAsync() dialog deletes itself when closed — a raw pointer would
    // dangle and break every reopen after the first close.
    juce::Component::SafePointer<juce::DialogWindow> pluginEditorWindow;

    // Test capture / playback state. lastTestCaptureFile is set when
    // a SamplingController::isTestRun() transitions to Completed; the React
    // play button reads `hasTestCapture` from the recordingState event to
    // decide whether to enable itself.
    juce::File                         lastTestCaptureFile;
    bool                               hasTestCapture { false };
    bool                               wasTestRun     { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SfiziosoAutosamplerEditor)
};

} // namespace samplemachine
