#include "PluginEditor.h"

#include "BinaryData.h"
#include "core/NoteRange.h"
#include "io/StandaloneMidiSink.h"
#include "io/AudioRecorder.h"
#include "io/HostedPluginEngine.h"
#include "io/EnvelopeFinder.h"
#include "io/SustainLoopFinder.h"

namespace samplemachine
{

namespace
{
    // Fixed window size (Logic Auto Sampler-style single page).
    constexpr int kEditorWidth      = 1180;
    constexpr int kEditorHeight     = 900;
    constexpr int kTelemetryTimerHz = 30;

    juce::String mimeForExtension (const juce::String& ext)
    {
        if (ext == "html")  return "text/html";
        if (ext == "js")    return "application/javascript";
        if (ext == "css")   return "text/css";
        if (ext == "svg")   return "image/svg+xml";
        if (ext == "png")   return "image/png";
        if (ext == "woff2") return "font/woff2";
        if (ext == "json")  return "application/json";
        return "application/octet-stream";
    }

    juce::String modeName (SfiziosoAutosamplerProcessor::StandaloneMode m)
    {
        return m == SfiziosoAutosamplerProcessor::StandaloneMode::HostedPlugin
                   ? juce::String ("hostedPlugin")
                   : juce::String ("hardware");
    }
}

SfiziosoAutosamplerEditor::SfiziosoAutosamplerEditor (SfiziosoAutosamplerProcessor& p)
    : juce::AudioProcessorEditor (&p), processor (p)
{
    uiZipStream = std::make_unique<juce::MemoryInputStream> (
        BinaryData::ui_autosampler_zip, BinaryData::ui_autosampler_zipSize, false);
    uiZip = std::make_unique<juce::ZipFile> (uiZipStream.get(), false);

    webView = std::make_unique<juce::WebBrowserComponent> (
        juce::WebBrowserComponent::Options{}
            .withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
            .withWinWebView2Options (juce::WebBrowserComponent::Options::WinWebView2{}
                .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory)))
            .withResourceProvider ([this] (const juce::String& url) { return getResource (url); })
            .withNativeIntegrationEnabled()
            // Relays
            .withOptionsFrom (lowNoteRelay)
            .withOptionsFrom (highNoteRelay)
            .withOptionsFrom (noteStepRelay)
            .withOptionsFrom (roundRobinsRelay)
            .withOptionsFrom (velocityLayersRelay)
            .withOptionsFrom (timbreLayersRelay)
            .withOptionsFrom (sustainMsRelay)
            .withOptionsFrom (releaseMsRelay)
            .withOptionsFrom (lengthModeRelay)
            .withOptionsFrom (velocityResponseRelay)
            .withOptionsFrom (timbreResponseRelay)
            .withOptionsFrom (loopModeRelay)
            .withOptionsFrom (loopStartPctRelay)
            .withOptionsFrom (loopEndPctRelay)
            .withOptionsFrom (loopCrossfadeRelay)
            .withOptionsFrom (oneShotRelay)
            .withOptionsFrom (inputGainDbRelay)
            .withOptionsFrom (outputFormatRelay)
            .withOptionsFrom (bundleFormatRelay)
            .withOptionsFrom (envReleaseAutoRelay)
            .withOptionsFrom (loopStartFracRelay)
            .withOptionsFrom (loopEndFracRelay)
            .withOptionsFrom (loopManualRelay)
            // Native functions
            .withNativeFunction ("getStatus",
                [this] (const auto& a, auto c) { handleGetStatus (a, std::move (c)); })
            .withNativeFunction ("setStateProp",
                [this] (const auto& a, auto c) { handleSetStateProp (a, std::move (c)); })
            .withNativeFunction ("setStandaloneMode",
                [this] (const auto& a, auto c) { handleSetStandaloneMode (a, std::move (c)); })
            .withNativeFunction ("chooseOutputFolder",
                [this] (const auto& a, auto c) { handleChooseOutputFolder (a, std::move (c)); })
            .withNativeFunction ("revealInFinder",
                [this] (const auto& a, auto c) { handleRevealInFinder (a, std::move (c)); })
            .withNativeFunction ("startSampling",
                [this] (const auto& a, auto c) { handleStartSampling (a, std::move (c)); })
            .withNativeFunction ("cancelSampling",
                [this] (const auto& a, auto c) { handleCancelSampling (a, std::move (c)); })
            .withNativeFunction ("openAudioSettings",
                [this] (const auto& a, auto c) { handleOpenAudioSettings (a, std::move (c)); })
            .withNativeFunction ("selectMidiDevice",
                [this] (const auto& a, auto c) { handleSelectMidiDevice (a, std::move (c)); })
            .withNativeFunction ("loadHostedPlugin",
                [this] (const auto& a, auto c) { handleLoadHostedPlugin (a, std::move (c)); })
            .withNativeFunction ("openPluginWindow",
                [this] (const auto& a, auto c) { handleOpenPluginWindow (a, std::move (c)); })
            .withNativeFunction ("setSampleRate",
                [this] (const auto& a, auto c) { handleSetSampleRate (a, std::move (c)); })
            .withNativeFunction ("startTestCapture",
                [this] (const auto& a, auto c) { handleStartTestCapture (a, std::move (c)); })
            .withNativeFunction ("playTestCapture",
                [this] (const auto& a, auto c) { handlePlayTestCapture (a, std::move (c)); })
            .withNativeFunction ("stopTestPlayback",
                [this] (const auto& a, auto c) { handleStopTestPlayback (a, std::move (c)); })
            .withNativeFunction ("analyzeTestEnvelope",
                [this] (const auto& a, auto c) { handleAnalyzeTestEnvelope (a, std::move (c)); })
            .withNativeFunction ("resetToDefaults",
                [this] (const auto& a, auto c) { handleResetToDefaults (a, std::move (c)); }));

    addAndMakeVisible (*webView);

    auto& apvts = processor.getApvts();
    auto bindSlider = [&] (auto& attach, const char* id, auto& relay)
    {
        attach = std::make_unique<juce::WebSliderParameterAttachment> (
            *apvts.getParameter (id), relay, nullptr);
    };
    auto bindCombo = [&] (auto& attach, const char* id, auto& relay)
    {
        attach = std::make_unique<juce::WebComboBoxParameterAttachment> (
            *apvts.getParameter (id), relay, nullptr);
    };

    bindSlider (lowNoteAttach,        ParamIds::lowNote,        lowNoteRelay);
    bindSlider (highNoteAttach,       ParamIds::highNote,       highNoteRelay);
    bindSlider (noteStepAttach,       ParamIds::noteStep,       noteStepRelay);
    bindSlider (roundRobinsAttach,    ParamIds::roundRobins,    roundRobinsRelay);
    bindSlider (velocityLayersAttach, ParamIds::velocityLayers, velocityLayersRelay);
    bindSlider (timbreLayersAttach,   ParamIds::timbreLayers,   timbreLayersRelay);
    bindSlider (sustainMsAttach,      ParamIds::sustainMs,      sustainMsRelay);
    bindSlider (releaseMsAttach,      ParamIds::releaseMs,      releaseMsRelay);
    bindCombo  (lengthModeAttach,     ParamIds::lengthMode,     lengthModeRelay);
    bindCombo  (velocityResponseAttach, ParamIds::velocityResponse, velocityResponseRelay);
    bindCombo  (timbreResponseAttach,   ParamIds::timbreResponse,   timbreResponseRelay);
    bindCombo  (loopModeAttach,       ParamIds::loopMode,       loopModeRelay);
    bindSlider (loopStartPctAttach,   ParamIds::loopStartPct,   loopStartPctRelay);
    bindSlider (loopEndPctAttach,     ParamIds::loopEndPct,     loopEndPctRelay);
    bindSlider (loopCrossfadeAttach,  ParamIds::loopCrossfade,  loopCrossfadeRelay);
    bindSlider (inputGainDbAttach,    ParamIds::inputGainDb,    inputGainDbRelay);
    bindCombo  (outputFormatAttach,   ParamIds::outputFormat,   outputFormatRelay);
    bindCombo  (bundleFormatAttach,   ParamIds::bundleFormat,   bundleFormatRelay);

    oneShotAttach = std::make_unique<juce::WebToggleButtonParameterAttachment> (
        *apvts.getParameter (ParamIds::oneShot), oneShotRelay, nullptr);

    // Amp-envelope editor bindings
    auto bindToggle = [&] (auto& attach, const char* id, auto& relay)
    {
        attach = std::make_unique<juce::WebToggleButtonParameterAttachment> (
            *apvts.getParameter (id), relay, nullptr);
    };
    bindToggle (envReleaseAutoAttach,  ParamIds::envReleaseAuto,  envReleaseAutoRelay);
    bindSlider (loopStartFracAttach,   ParamIds::loopStartFrac,   loopStartFracRelay);
    bindSlider (loopEndFracAttach,     ParamIds::loopEndFrac,     loopEndFracRelay);
    bindToggle (loopManualAttach,      ParamIds::loopManual,      loopManualRelay);

    webView->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());

    setSize (kEditorWidth, kEditorHeight);
    startTimerHz (kTelemetryTimerHz);
}

SfiziosoAutosamplerEditor::~SfiziosoAutosamplerEditor()
{
    // Close the hosted plugin's editor window if it's still open, so it doesn't
    // outlive the autosampler editor as an orphaned top-level window.
    if (pluginEditorWindow != nullptr)
        pluginEditorWindow.deleteAndZero();
}

void SfiziosoAutosamplerEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour::fromRGB (0x0a, 0x0b, 0x0e));
}

void SfiziosoAutosamplerEditor::resized()
{
    if (webView != nullptr)
        webView->setBounds (getLocalBounds());
}

SfiziosoAutosamplerEditor::ResourceResult SfiziosoAutosamplerEditor::getResource (const juce::String& url)
{
    juce::String path = url.startsWithChar ('/') ? url.substring (1) : url;
    if (path.isEmpty())
        path = "index.html";

    if (uiZip == nullptr)
        return std::nullopt;

    const int index = uiZip->getIndexOfFileName (path);
    if (index < 0)
        return std::nullopt;

    std::unique_ptr<juce::InputStream> entryStream (uiZip->createStreamForEntry (index));
    if (entryStream == nullptr)
        return std::nullopt;

    juce::MemoryBlock block;
    entryStream->readIntoMemoryBlock (block);

    juce::WebBrowserComponent::Resource resource;
    const auto* bytes = static_cast<const std::byte*> (block.getData());
    resource.data.assign (bytes, bytes + block.getSize());
    resource.mimeType = mimeForExtension (path.fromLastOccurrenceOf (".", false, false));
    return resource;
}

void SfiziosoAutosamplerEditor::timerCallback()
{
    if (webView == nullptr)
        return;

    // Auto-revert the audition: if a test playback has played out (release
    // tail done + no active voices) tear it down here so the UI flips Stop →
    // Play without the operator pressing Stop.
    processor.pollTestPlaybackFinished();

    // Recording state + progress
    if (auto* ctrl = processor.getSamplingController())
    {
        juce::DynamicObject::Ptr st = new juce::DynamicObject();
        const auto state = ctrl->getState();
        const char* phase = "idle";
        switch (state)
        {
            case SamplingController::State::Idle:       phase = "idle";       break;
            case SamplingController::State::Running:    phase = "running";    break;
            case SamplingController::State::Cancelling: phase = "cancelling"; break;
            case SamplingController::State::Completed:  phase = "completed";  break;
            case SamplingController::State::Cancelled:  phase = "cancelled";  break;
            case SamplingController::State::Failed:     phase = "failed";     break;
        }

        // Capture lastTestCaptureFile on the Running → Completed
        // edge whenever the controller is running a test (single-cell) run.
        // ctrl->isTestRun() is a sticky flag — it stays true after a test
        // completes (only a real batch start() clears it). The UI needs to
        // know whether a test is *actively running*, so gate it on the live
        // state; otherwise the Cancel/Test button never reverts and Play
        // stays disabled after a capture finishes.
        const bool testRunActive = ctrl->isTestRun()
            && (state == SamplingController::State::Running
                || state == SamplingController::State::Cancelling);
        if (testRunActive)
            wasTestRun = true;
        if (wasTestRun && state == SamplingController::State::Completed)
        {
            lastTestCaptureFile = ctrl->getTestCapturedFile();
            hasTestCapture = lastTestCaptureFile.existsAsFile();
            wasTestRun = false;
        }
        else if (state == SamplingController::State::Cancelled
                 || state == SamplingController::State::Failed)
        {
            wasTestRun = false;
        }

        st->setProperty ("phase", juce::String (phase));
        st->setProperty ("isTestRun", testRunActive);
        st->setProperty ("hasTestCapture", hasTestCapture);
        st->setProperty ("testPlaybackActive", processor.isTestPlaybackActive());
        webView->emitEventIfBrowserIsVisible ("recordingState", juce::var (st.get()));

        juce::DynamicObject::Ptr pr = new juce::DynamicObject();
        pr->setProperty ("cellIdx",   ctrl->getCellIndex());
        pr->setProperty ("totalCells", ctrl->getTotalCells());
        pr->setProperty ("statusText", ctrl->getCurrentCellLabel());
        pr->setProperty ("remainingMs", ctrl->getEstimatedRemainingMs());
        webView->emitEventIfBrowserIsVisible ("progress", juce::var (pr.get()));
    }

    // Meter — pull instantaneous peak from whichever recorder backend is
    // active. AudioRecorder::getPeakLevel stores the peak of the LAST audio
    // callback (not a running max), so the React side's decay logic produces
    // a correct PPM fall.
    //
    // CRITICAL: do NOT call processor.getActiveAudioRecorder() here — that
    // calls ensureActiveCallbackRegistered() which removes and re-adds the
    // callback, and JUCE fires audioDeviceStopped() on the removed callback,
    // which resets peakLeft/peakRight to 0. At 30 Hz that's a continuous
    // reset of the peak we're trying to read. The mode-specific getters
    // here don't touch the callback list, so the engine / recorder can keep
    // running with their peak values intact between ticks.
    juce::DynamicObject::Ptr m = new juce::DynamicObject();
    double peakL = 0.0, peakR = 0.0;
    if (processor.getStandaloneMode() == SfiziosoAutosamplerProcessor::StandaloneMode::HostedPlugin)
    {
        if (auto* eng = processor.getHostedPluginEngine())
        {
            peakL = static_cast<double> (eng->getPeakLevel (0));
            peakR = static_cast<double> (eng->getPeakLevel (1));
        }
    }
    else if (auto* rec = processor.getStandaloneAudioRecorder())
    {
        peakL = static_cast<double> (rec->getPeakLevel (0));
        peakR = static_cast<double> (rec->getPeakLevel (1));
    }
    m->setProperty ("peakL", peakL);
    m->setProperty ("peakR", peakR);
    webView->emitEventIfBrowserIsVisible ("meter", juce::var (m.get()));
}

juce::var SfiziosoAutosamplerEditor::makeStatusObject() const
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    const auto state = processor.getApvts().state;

    obj->setProperty ("standaloneMode", modeName (processor.getStandaloneMode()));

    auto getProp = [&] (const char* key) -> juce::String
    {
        return state.getProperty (juce::Identifier (key), juce::String()).toString();
    };

    obj->setProperty ("instrumentName",   getProp (StateProps::instrumentName));
    obj->setProperty ("patchName",        getProp (StateProps::patchName));
    obj->setProperty ("outputFolderPath", getProp (StateProps::outputFolderPath));
    obj->setProperty ("layerSource",      getProp (StateProps::layerSource));
    obj->setProperty ("layerCcNumber",    getProp (StateProps::layerCcNumber));
    obj->setProperty ("layerValues",      getProp (StateProps::layerValues));

    {
        const auto bd = getProp (StateProps::captureBitDepth);
        obj->setProperty ("captureBitDepth", bd.isEmpty() ? juce::String ("24") : bd);
    }

    // Sample-rate inventory pulled from whichever device the standalone
    // AudioDeviceManager currently has open. Empty if nothing is open yet.
    {
        auto& dm = processor.getStandaloneDeviceManager();
        juce::Array<juce::var> rates;
        double currentSr = 0.0;
        if (auto* device = dm.getCurrentAudioDevice())
        {
            currentSr = device->getCurrentSampleRate();
            for (double sr : device->getAvailableSampleRates())
                rates.add (juce::var (sr));
        }
        obj->setProperty ("availableSampleRates", rates);
        obj->setProperty ("currentSampleRate",    currentSr);
    }

    // MIDI devices for the hardware-mode dropdown.
    auto& sink = processor.getStandaloneMidiSink();
    juce::Array<juce::var> deviceArr;
    for (const auto& dev : sink.getAvailableDevices())
    {
        juce::DynamicObject::Ptr d = new juce::DynamicObject();
        d->setProperty ("name",       dev.name);
        d->setProperty ("identifier", dev.identifier);
        deviceArr.add (juce::var (d.get()));
    }
    obj->setProperty ("midiDevices", deviceArr);
    obj->setProperty ("midiOpen",    sink.isOpen());

    // Hosted plugin description (empty if no plugin loaded yet)
    if (auto* engine = processor.getHostedPluginEngine())
    {
        if (auto* p = engine->getPluginInstance())
            obj->setProperty ("hostedPluginName", p->getName());
        else
            obj->setProperty ("hostedPluginName", juce::String());
    }
    else
    {
        obj->setProperty ("hostedPluginName", juce::String());
    }

    return juce::var (obj.get());
}

void SfiziosoAutosamplerEditor::handleGetStatus (const juce::Array<juce::var>&, NativeFnCompletion completion)
{
    completion (makeStatusObject());
}

void SfiziosoAutosamplerEditor::handleSetStateProp (const juce::Array<juce::var>& args, NativeFnCompletion completion)
{
    if (args.size() < 2 || ! args[0].isString())
    {
        completion (juce::var (false));
        return;
    }
    auto& state = processor.getApvts().state;
    state.setProperty (juce::Identifier (args[0].toString()), args[1], nullptr);
    completion (juce::var (true));
}

void SfiziosoAutosamplerEditor::handleResetToDefaults (const juce::Array<juce::var>&, NativeFnCompletion completion)
{
    processor.resetFormToDefaults();
    // Return the fresh status so the text fields (instrument / patch / folder /
    // layers) repopulate; the param sliders update themselves through the relays.
    completion (makeStatusObject());
}

void SfiziosoAutosamplerEditor::handleSetStandaloneMode (const juce::Array<juce::var>& args, NativeFnCompletion completion)
{
    if (args.size() < 1)
    {
        completion (juce::var (false));
        return;
    }
    const auto m = args[0].toString();
    processor.setStandaloneMode (m == "hostedPlugin"
                                     ? SfiziosoAutosamplerProcessor::StandaloneMode::HostedPlugin
                                     : SfiziosoAutosamplerProcessor::StandaloneMode::Hardware);
    completion (makeStatusObject());
}

void SfiziosoAutosamplerEditor::handleChooseOutputFolder (const juce::Array<juce::var>&, NativeFnCompletion completion)
{
    auto& state = processor.getApvts().state;
    const auto current = state.getProperty (juce::Identifier (StateProps::outputFolderPath),
                                            juce::String()).toString();
    juce::File initial = current.isNotEmpty() ? juce::File (current)
                                              : juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    chooser = std::make_unique<juce::FileChooser> ("Choose output folder", initial);
    const auto flags = juce::FileBrowserComponent::openMode
                     | juce::FileBrowserComponent::canSelectDirectories;

    auto shared = std::make_shared<NativeFnCompletion> (std::move (completion));
    chooser->launchAsync (flags, [this, shared] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f == juce::File())
        {
            (*shared) (makeStatusObject());
            return;
        }
        processor.getApvts().state.setProperty (
            juce::Identifier (StateProps::outputFolderPath), f.getFullPathName(), nullptr);
        (*shared) (makeStatusObject());
    });
}

void SfiziosoAutosamplerEditor::handleRevealInFinder (const juce::Array<juce::var>&, NativeFnCompletion completion)
{
    auto& state = processor.getApvts().state;
    const auto path = state.getProperty (juce::Identifier (StateProps::outputFolderPath),
                                         juce::String()).toString();
    if (path.isNotEmpty())
        juce::File (path).revealToUser();
    completion (juce::var (true));
}

SamplingSession SfiziosoAutosamplerEditor::buildSession() const
{
    SamplingSession s;
    auto& apvts = processor.getApvts();
    const auto state = apvts.state;

    auto getProp = [&] (const char* key) -> juce::String
    {
        return state.getProperty (juce::Identifier (key), juce::String()).toString();
    };

    s.instrumentName = getProp (StateProps::instrumentName).trim();
    if (s.instrumentName.isEmpty()) s.instrumentName = "Instrument";
    s.patchName = getProp (StateProps::patchName).trim();

    const int low  = static_cast<int> (*apvts.getRawParameterValue (ParamIds::lowNote));
    const int high = static_cast<int> (*apvts.getRawParameterValue (ParamIds::highNote));
    const int step = static_cast<int> (*apvts.getRawParameterValue (ParamIds::noteStep));
    s.notes = (step <= 1) ? NoteRange::range (low, high)
                          : NoteRange::interval (low, high, step);

    // velocityLayers auto-distributes N velocities evenly across 1..127.
    const int velLayers = juce::jlimit (1, 16,
                                        static_cast<int> (*apvts.getRawParameterValue (ParamIds::velocityLayers)));
    s.velocities.clear();
    s.velocities.reserve (static_cast<std::size_t> (velLayers));
    for (int i = 0; i < velLayers; ++i)
    {
        const int v = static_cast<int> (std::round (127.0 * (i + 1) / velLayers));
        s.velocities.push_back (juce::jlimit (1, 127, v));
    }

    s.roundRobins = static_cast<int> (*apvts.getRawParameterValue (ParamIds::roundRobins));
    s.sustainMs   = static_cast<int> (*apvts.getRawParameterValue (ParamIds::sustainMs));
    s.releaseMs   = static_cast<int> (*apvts.getRawParameterValue (ParamIds::releaseMs));
    s.lengthMode  = static_cast<int> (*apvts.getRawParameterValue (ParamIds::lengthMode)) == 0
                        ? SamplingSession::LengthMode::FixedTime
                        : SamplingSession::LengthMode::DbThreshold;
    s.silenceThresholdLinear = 0.001f;
    s.minTailMs              = 1000;
    s.silenceTimeoutMs       = 30000;
    s.interCellGapMs         = 200;
    s.velocityResponse = static_cast<SamplingSession::VelocityResponse> (
        juce::jlimit (0, 6, static_cast<int> (*apvts.getRawParameterValue (ParamIds::velocityResponse))));
    s.timbreResponse = static_cast<SamplingSession::VelocityResponse> (
        juce::jlimit (0, 6, static_cast<int> (*apvts.getRawParameterValue (ParamIds::timbreResponse))));
    s.loopMode = static_cast<SamplingSession::LoopMode> (
        juce::jlimit (0, 2, static_cast<int> (*apvts.getRawParameterValue (ParamIds::loopMode))));
    s.loopSearchStartPercent = static_cast<int> (*apvts.getRawParameterValue (ParamIds::loopStartPct));
    s.loopSearchEndPercent   = static_cast<int> (*apvts.getRawParameterValue (ParamIds::loopEndPct));
    s.loopCrossfadeSeconds   = *apvts.getRawParameterValue (ParamIds::loopCrossfade);
    s.oneShot = *apvts.getRawParameterValue (ParamIds::oneShot) > 0.5f;

    // Timbre layers
    const auto sourceStr = getProp (StateProps::layerSource);
    if      (sourceStr == "cc")                  s.layerSource = SamplingSession::LayerSource::Cc;
    else if (sourceStr == "channelAftertouch")   s.layerSource = SamplingSession::LayerSource::ChannelAftertouch;
    else if (sourceStr == "modWheel")            s.layerSource = SamplingSession::LayerSource::ModWheel;
    else                                         s.layerSource = SamplingSession::LayerSource::None;
    s.layerCcNumber = juce::jlimit (0, 127, getProp (StateProps::layerCcNumber).getIntValue());
    s.layerValues.clear();
    if (s.layerSource != SamplingSession::LayerSource::None)
    {
        // The editor now picks a layer COUNT (like Velocity Layers);
        // spread it evenly across the full 0..127 modulation range (inclusive
        // endpoints so the first/last layers sit at the extremes). A single
        // layer degenerates to the midpoint.
        const int layers = juce::jlimit (1, 16,
            static_cast<int> (*apvts.getRawParameterValue (ParamIds::timbreLayers)));
        if (layers <= 1)
        {
            s.layerValues.push_back (64);
        }
        else
        {
            s.layerValues.reserve (static_cast<std::size_t> (layers));
            for (int i = 0; i < layers; ++i)
                s.layerValues.push_back (
                    juce::jlimit (0, 127, static_cast<int> (std::round (127.0 * i / (layers - 1)))));
        }
    }

    const auto folderPath = getProp (StateProps::outputFolderPath);
    s.outputFolder = folderPath.isNotEmpty() ? juce::File (folderPath)
                                             : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    s.channel = 1;
    s.outputFormat = static_cast<int> (*apvts.getRawParameterValue (ParamIds::outputFormat)) == 1
                        ? SamplingSession::OutputFormat::Flac
                        : SamplingSession::OutputFormat::Wav;
    s.bundleFormat = static_cast<int> (*apvts.getRawParameterValue (ParamIds::bundleFormat)) == 1
                        ? SamplingSession::BundleFormat::SfzBundle
                        : SamplingSession::BundleFormat::Folder;
    {
        const auto bd = getProp (StateProps::captureBitDepth);
        const int parsed = bd.getIntValue();
        s.captureBitDepth = (parsed == 16 || parsed == 32) ? parsed : 24;
    }

    // Only the ampeg_release override is operator-facing (via the Loop &
    // Release editor's release marker). Auto leaves it unset → the historical
    // fixed ampeg_release=10.0; Manual emits the recording-window value
    // (s.releaseMs). sfzEnvelopeMode stays at its default (ReleaseOnly) and the
    // attack/decay/sustain overrides stay nullopt — those are baked into the WAV,
    // so the engine's FullAdsr path isn't driven from the UI.
    s.envelopeOverrides.releaseMs = (*apvts.getRawParameterValue (ParamIds::envReleaseAuto) > 0.5f)
                                        ? std::optional<int>{}
                                        : std::optional<int> (s.releaseMs);

    // Manual loop override (Loop & Release editor). Only when loopManual
    // is on; otherwise the manual fracs stay unset and the search-window analyzer
    // (loopStartPct/loopEndPct) runs as before.
    if (*apvts.getRawParameterValue (ParamIds::loopManual) > 0.5f)
    {
        s.manualLoopStartFrac = static_cast<double> (*apvts.getRawParameterValue (ParamIds::loopStartFrac));
        s.manualLoopEndFrac   = static_cast<double> (*apvts.getRawParameterValue (ParamIds::loopEndFrac));
    }

    return s;
}

void SfiziosoAutosamplerEditor::handleStartSampling (const juce::Array<juce::var>&, NativeFnCompletion completion)
{
    auto* ctrl = processor.getSamplingController();
    auto makeErr = [&] (const juce::String& msg)
    {
        juce::DynamicObject::Ptr r = new juce::DynamicObject();
        r->setProperty ("ok", false);
        r->setProperty ("error", msg);
        completion (juce::var (r.get()));
    };

    if (ctrl == nullptr)
        return makeErr ("Sampling controller not available.");
    if (ctrl->getState() == SamplingController::State::Running)
        return makeErr ("Already running.");

    const bool hosted = processor.getStandaloneMode()
                            == SfiziosoAutosamplerProcessor::StandaloneMode::HostedPlugin;

    if (! hosted && ! processor.getStandaloneMidiSink().isOpen())
        return makeErr ("Pick a MIDI output device first.");
    if (hosted)
    {
        auto* engine = processor.getHostedPluginEngine();
        if (engine == nullptr || engine->getPluginInstance() == nullptr)
            return makeErr ("Load a hosted plugin first.");
    }

    auto* rec = processor.getActiveAudioRecorder();
    if (rec == nullptr || rec->getNumChannels() < 1)
        return makeErr (hosted ? juce::String ("Hosted engine isn't ready — try reloading the plugin.")
                               : juce::String ("No audio input — open Audio settings."));

    auto& apvts = processor.getApvts();
    const auto state = apvts.state;
    if (state.getProperty (juce::Identifier (StateProps::instrumentName),
                           juce::String()).toString().trim().isEmpty())
        return makeErr ("Instrument name is empty.");
    if (state.getProperty (juce::Identifier (StateProps::patchName),
                           juce::String()).toString().trim().isEmpty())
        return makeErr ("Patch name is empty.");

    const int low  = static_cast<int> (*apvts.getRawParameterValue (ParamIds::lowNote));
    const int high = static_cast<int> (*apvts.getRawParameterValue (ParamIds::highNote));
    if (low > high)
        return makeErr ("Low note must be at or below high note.");

    auto session = buildSession();
    if (! session.isValid())
    {
        // Walk the same conditions SamplingSession::isValid checks and
        // return a specific reason — "Invalid sampling configuration." was
        // a silent catch-all that hid the real issue.
        juce::String why = "Invalid sampling configuration.";
        if (session.notes.isEmpty())
            why = "Note range is empty (check low / high / step).";
        else if (session.velocities.empty())
            why = "Velocity layers must be at least 1.";
        else if (session.roundRobins < 1)
            why = "Round robins must be at least 1.";
        else if (session.sustainMs <= 0)
            why = "Sustain must be greater than 0 ms.";
        else if (session.lengthMode == SamplingSession::LengthMode::FixedTime
                 && session.releaseMs < 0)
            why = "Release must be 0 ms or longer.";
        else if (session.instrumentName.trim().isEmpty())
            why = "Instrument name is empty.";
        else if (session.layerSource != SamplingSession::LayerSource::None
                 && session.layerValues.empty())
            why = juce::String::fromUTF8 (
                "Timbre layer values are empty — enter comma-separated values "
                "(e.g. 0,32,64,96,127) or set Source to None.");
        else if (session.layerSource == SamplingSession::LayerSource::Cc
                 && (session.layerCcNumber < 0 || session.layerCcNumber > 127))
            why = "Timbre layer CC number must be between 0 and 127.";
        return makeErr (why);
    }

    if (! ctrl->start (std::move (session)))
        return makeErr ("Failed to start: " + ctrl->getLastError());

    juce::DynamicObject::Ptr ok = new juce::DynamicObject();
    ok->setProperty ("ok", true);
    completion (juce::var (ok.get()));
}

void SfiziosoAutosamplerEditor::handleCancelSampling (const juce::Array<juce::var>&, NativeFnCompletion completion)
{
    if (auto* ctrl = processor.getSamplingController())
        ctrl->cancel();
    completion (juce::var (true));
}

void SfiziosoAutosamplerEditor::handleOpenAudioSettings (const juce::Array<juce::var>&, NativeFnCompletion completion)
{
    auto& dm = processor.getStandaloneDeviceManager();
    auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (
        dm, 0, 2, 0, 2, false, false, true, false);
    selector->setSize (520, 420);

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned (selector.release());
    opts.dialogTitle = "Audio settings";
    opts.dialogBackgroundColour = juce::Colour::fromRGB (0x10, 0x12, 0x15);
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    opts.launchAsync();

    completion (juce::var (true));
}

void SfiziosoAutosamplerEditor::handleSelectMidiDevice (const juce::Array<juce::var>& args, NativeFnCompletion completion)
{
    auto& sink = processor.getStandaloneMidiSink();
    if (args.size() == 0 || ! args[0].isString() || args[0].toString().isEmpty())
    {
        sink.closeDevice();
        completion (makeStatusObject());
        return;
    }
    sink.openDevice (args[0].toString());
    completion (makeStatusObject());
}

void SfiziosoAutosamplerEditor::handleLoadHostedPlugin (const juce::Array<juce::var>&, NativeFnCompletion completion)
{
    auto* engine = processor.getHostedPluginEngine();
    if (engine == nullptr)
    {
        juce::DynamicObject::Ptr r = new juce::DynamicObject();
        r->setProperty ("ok", false);
        r->setProperty ("error", "Hosted plugin engine not available.");
        completion (juce::var (r.get()));
        return;
    }

    auto startDir = juce::File ("/Library/Audio/Plug-Ins/Components");
    if (! startDir.isDirectory())
        startDir = juce::File::getSpecialLocation (juce::File::userHomeDirectory);

    pluginChooser = std::make_unique<juce::FileChooser> (
        "Select an AU (.component) or VST3 (.vst3) plugin",
        startDir,
        "*.component;*.vst3");

    const auto flags = juce::FileBrowserComponent::openMode
                     | juce::FileBrowserComponent::canSelectDirectories
                     | juce::FileBrowserComponent::canSelectFiles;

    auto shared = std::make_shared<NativeFnCompletion> (std::move (completion));
    pluginChooser->launchAsync (flags, [this, engine, shared] (const juce::FileChooser& fc)
    {
        const auto chosen = fc.getResult();
        if (chosen == juce::File())
        {
            (*shared) (makeStatusObject());
            return;
        }

        juce::String err;
        const bool ok = engine->loadPluginFromFile (chosen, err);

        // Always return the latest status so the React UI can refresh
        // hostedPluginName; tack on ok/error fields so the UI can surface a
        // load failure without an extra round-trip.
        auto status = makeStatusObject();
        if (auto* obj = status.getDynamicObject())
        {
            obj->setProperty ("ok", ok);
            if (! ok) obj->setProperty ("error", err.isEmpty() ? juce::String ("Unknown plugin load error.") : err);
        }
        (*shared) (status);
    });
}

void SfiziosoAutosamplerEditor::handleOpenPluginWindow (const juce::Array<juce::var>&, NativeFnCompletion completion)
{
    auto* engine = processor.getHostedPluginEngine();
    juce::DynamicObject::Ptr r = new juce::DynamicObject();

    if (engine == nullptr || engine->getPluginInstance() == nullptr)
    {
        r->setProperty ("ok", false);
        r->setProperty ("error", "Load a plugin first.");
        completion (juce::var (r.get()));
        return;
    }

    if (pluginEditorWindow != nullptr)
    {
        pluginEditorWindow->toFront (true);
        r->setProperty ("ok", true);
        completion (juce::var (r.get()));
        return;
    }

    auto* inst = engine->getPluginInstance();
    auto* editor = inst->createEditorIfNeeded();
    if (editor == nullptr)
    {
        r->setProperty ("ok", false);
        r->setProperty ("error", "This plugin has no built-in editor.");
        completion (juce::var (r.get()));
        return;
    }

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned (editor);
    opts.dialogTitle = inst->getName();
    opts.useNativeTitleBar = true;
    opts.escapeKeyTriggersCloseButton = true;
    opts.resizable = false;
    pluginEditorWindow = opts.launchAsync();

    r->setProperty ("ok", true);
    completion (juce::var (r.get()));
}

void SfiziosoAutosamplerEditor::handleSetSampleRate (const juce::Array<juce::var>& args, NativeFnCompletion completion)
{
    auto& dm = processor.getStandaloneDeviceManager();
    auto* device = dm.getCurrentAudioDevice();
    if (device == nullptr || args.size() < 1)
    {
        completion (makeStatusObject());
        return;
    }

    const double sr = static_cast<double> (args[0]);
    juce::AudioDeviceManager::AudioDeviceSetup setup;
    dm.getAudioDeviceSetup (setup);
    setup.sampleRate = sr;
    dm.setAudioDeviceSetup (setup, true);

    completion (makeStatusObject());
}

void SfiziosoAutosamplerEditor::handleStartTestCapture (const juce::Array<juce::var>& args, NativeFnCompletion completion)
{
    auto* ctrl = processor.getSamplingController();
    auto makeErr = [&] (const juce::String& msg)
    {
        juce::DynamicObject::Ptr r = new juce::DynamicObject();
        r->setProperty ("ok", false);
        r->setProperty ("error", msg);
        completion (juce::var (r.get()));
    };

    if (ctrl == nullptr)
        return makeErr ("Sampling controller not available.");

    // If a test is currently running, treat the click as Cancel.
    if (ctrl->getState() == SamplingController::State::Running)
    {
        if (ctrl->isTestRun())
        {
            ctrl->cancel();
            juce::DynamicObject::Ptr r = new juce::DynamicObject();
            r->setProperty ("ok", true);
            completion (juce::var (r.get()));
            return;
        }
        return makeErr ("A full sampling run is in progress.");
    }

    // Test playback may be holding the device — release it before capture.
    processor.stopTestPlayback();

    const bool hosted = processor.getStandaloneMode()
                            == SfiziosoAutosamplerProcessor::StandaloneMode::HostedPlugin;
    if (! hosted && ! processor.getStandaloneMidiSink().isOpen())
        return makeErr ("Pick a MIDI output device first.");
    if (hosted)
    {
        auto* engine = processor.getHostedPluginEngine();
        if (engine == nullptr || engine->getPluginInstance() == nullptr)
            return makeErr ("Load a hosted plugin first.");
    }

    auto* rec = processor.getActiveAudioRecorder();
    if (rec == nullptr || rec->getNumChannels() < 1)
        return makeErr (hosted ? juce::String ("Hosted engine isn't ready — try reloading the plugin.")
                               : juce::String::fromUTF8 ("No audio input — open Audio settings."));

    const int note = (args.size() > 0 && args[0].isInt())
                         ? juce::jlimit (0, 127, static_cast<int> (args[0])) : 60;
    const int vel  = (args.size() > 1 && args[1].isInt())
                         ? juce::jlimit (1, 127, static_cast<int> (args[1])) : 100;

    auto session = buildSession();
    const auto outFile = processor.getTestCaptureFile();
    outFile.getParentDirectory().createDirectory();

    hasTestCapture = false;
    if (! ctrl->startTest (std::move (session), note, vel, outFile))
        return makeErr ("Test failed to start: " + ctrl->getLastError());

    juce::DynamicObject::Ptr ok = new juce::DynamicObject();
    ok->setProperty ("ok", true);
    completion (juce::var (ok.get()));
}

void SfiziosoAutosamplerEditor::handlePlayTestCapture (const juce::Array<juce::var>& args, NativeFnCompletion completion)
{
    auto makeErr = [&] (const juce::String& msg)
    {
        juce::DynamicObject::Ptr r = new juce::DynamicObject();
        r->setProperty ("ok", false);
        r->setProperty ("error", msg);
        completion (juce::var (r.get()));
    };

    if (! hasTestCapture || ! lastTestCaptureFile.existsAsFile())
        return makeErr ("No test capture available — run a test first.");

    if (processor.isTestPlaybackActive())
    {
        processor.stopTestPlayback();
        juce::DynamicObject::Ptr ok = new juce::DynamicObject();
        ok->setProperty ("ok", true);
        ok->setProperty ("playing", false);
        completion (juce::var (ok.get()));
        return;
    }

    const int note = (args.size() > 0 && args[0].isInt())
                         ? juce::jlimit (0, 127, static_cast<int> (args[0])) : 60;
    const int vel  = (args.size() > 1 && args[1].isInt())
                         ? juce::jlimit (1, 127, static_cast<int> (args[1])) : 100;

    const auto session = buildSession();
    if (! processor.beginTestPlayback (session, lastTestCaptureFile, note, vel, std::nullopt))
        return makeErr ("Could not load capture for playback.");

    juce::DynamicObject::Ptr ok = new juce::DynamicObject();
    ok->setProperty ("ok", true);
    ok->setProperty ("playing", true);
    completion (juce::var (ok.get()));
}

void SfiziosoAutosamplerEditor::handleStopTestPlayback (const juce::Array<juce::var>&, NativeFnCompletion completion)
{
    processor.stopTestPlayback();
    completion (juce::var (true));
}

void SfiziosoAutosamplerEditor::handleAnalyzeTestEnvelope (const juce::Array<juce::var>&, NativeFnCompletion completion)
{
    auto makeErr = [&] (const juce::String& msg)
    {
        juce::DynamicObject::Ptr r = new juce::DynamicObject();
        r->setProperty ("ok", false);
        r->setProperty ("error", msg);
        completion (juce::var (r.get()));
    };

    if (! hasTestCapture || ! lastTestCaptureFile.existsAsFile())
        return makeErr ("No test capture available — run Test capture first.");

    // The held portion ended at sustainMs (the value this capture was recorded
    // with), so hint the analyzer where note-off was for release detection.
    const double sustainSec = static_cast<double> (
        *processor.getApvts().getRawParameterValue (ParamIds::sustainMs)) / 1000.0;

    constexpr int kEnvelopeBuckets = 600;
    const auto r = EnvelopeFinder::analyze (lastTestCaptureFile, sustainSec, kEnvelopeBuckets);
    if (r.sampleRate <= 0.0 || r.numSamples <= 0)
        return makeErr ("Could not read the test capture.");

    // Run the loop analyzer within the current search window so the
    // editor can show where the Auto loop lands (the manual loop overrides it).
    // The percentages map onto the detected musical body (onset → last audible
    // sample), not the raw file, so leading silence / pre-roll doesn't push the
    // window off the sustaining content. bodyStart/bodyEnd come back so the UI
    // can draw the search band over the same region the analyzer searched.
    auto& apvts = processor.getApvts();
    const double loopStartPct = juce::jlimit (0.0, 1.0,
        static_cast<double> (*apvts.getRawParameterValue (ParamIds::loopStartPct)) / 100.0);
    const double loopEndPct = juce::jlimit (0.0, 1.0,
        static_cast<double> (*apvts.getRawParameterValue (ParamIds::loopEndPct)) / 100.0);
    // sustainSec = note-off — bounds the loop search to the held sustain (see
    // SustainLoopFinder::analyzeWindow), keeping loop_end out of the release tail.
    const auto foundLoop = SustainLoopFinder::analyzeWindow (
        lastTestCaptureFile, loopStartPct, loopEndPct, sustainSec);

    juce::Array<juce::var> samples;
    samples.ensureStorageAllocated (static_cast<int> (r.envelope.size()));
    for (const float v : r.envelope)
        samples.add (juce::var (static_cast<double> (v)));

    const double noteOffSamples = juce::jlimit (
        0.0, static_cast<double> (r.numSamples), sustainSec * r.sampleRate);

    juce::DynamicObject::Ptr o = new juce::DynamicObject();
    o->setProperty ("ok", true);
    o->setProperty ("sampleRate",          r.sampleRate);
    o->setProperty ("numSamples",          static_cast<double> (r.numSamples));
    o->setProperty ("attackEndSamples",    static_cast<double> (r.analysis.attackEndSamples));
    o->setProperty ("sustainStartSamples", static_cast<double> (r.analysis.sustainStartSamples));
    o->setProperty ("releaseEndSamples",   static_cast<double> (r.analysis.releaseEndSamples));
    o->setProperty ("noteOffSamples",      noteOffSamples);
    o->setProperty ("sustainLevel",        static_cast<double> (r.analysis.sustainLevel));
    o->setProperty ("peakValue",           static_cast<double> (r.analysis.peakValue));
    o->setProperty ("foundLoop",           foundLoop.hasLoop);
    o->setProperty ("foundLoopStart",      static_cast<double> (foundLoop.loopStart));
    o->setProperty ("foundLoopEnd",        static_cast<double> (foundLoop.loopEnd));
    o->setProperty ("bodyStart",           static_cast<double> (foundLoop.bodyStart));
    o->setProperty ("bodyEnd",             static_cast<double> (foundLoop.bodyEnd));
    o->setProperty ("samples",             juce::var (samples));
    completion (juce::var (o.get()));
}

} // namespace samplemachine
