#include "core/SamplingController.h"

#include "core/SampleFilename.h"
#include "core/SfzExporter.h"
#include "io/MidiSink.h"
#include "io/AudioRecorder.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace samplemachine
{

SamplingController::SamplingController (MidiSink& m, AudioRecorder& a)
    : midi (m), audio (a)
{
}

SamplingController::~SamplingController()
{
    if (state == State::Running)
        cancel();
    stopTimer();
}

bool SamplingController::start (SamplingSession s)
{
    testRunActive = false;
    testRunFile = juce::File();
    return startCommon (std::move (s));
}

bool SamplingController::startTest (SamplingSession base, int testNote, int testVelocity, juce::File outputWav)
{
    if (state == State::Running)
        return false;

    base.notes        = NoteRange::range (testNote, testNote);
    base.velocities   = { testVelocity };
    base.roundRobins  = 1;
    // Timbre layers also collapse to a single capture for the
    // pre-flight test — without this, a session with N layers configured
    // would run N captures (one per layer) instead of just the requested
    // single note.
    base.layerSource  = SamplingSession::LayerSource::None;
    base.layerValues.clear();
    if (base.instrumentName.trim().isEmpty())
        base.instrumentName = "Test";

    // outputFolder is only used when testRunActive is false; the test path
    // short-circuits makeFileForCurrentCell() to return testRunFile directly.
    if (base.outputFolder == juce::File())
        base.outputFolder = outputWav.getParentDirectory();

    testRunActive = true;
    testRunFile   = outputWav;

    if (! startCommon (std::move (base)))
    {
        testRunActive = false;
        testRunFile = juce::File();
        return false;
    }
    return true;
}

bool SamplingController::startCommon (SamplingSession s)
{
    if (state == State::Running)
        return false;

    if (! s.isValid())
    {
        lastError = "Invalid sampling session.";
        return false;
    }

    if (audio.getNumChannels() < 1)
    {
        lastError = "No audio input. Configure Audio settings before sampling.";
        return false;
    }

    session = std::move (s);

    totalCells = session.totalCells();
    cellIndex  = 0;
    noteIdx    = 0;
    velIdx     = 0;
    rrIdx      = 0;
    layerIdx   = 0;
    lastError.clear();

    silenceDetector.configure (session.silenceThresholdLinear, session.minTailMs);

    setState (State::Running);

    auto folder = currentBatchFolder();
    if (! folder.createDirectory().wasOk())
    {
        lastError = "Cannot create output folder: " + folder.getFullPathName();
        finishBatch (State::Failed, lastError);
        return false;
    }

    if (! startCurrentCell())
    {
        finishBatch (State::Failed, lastError);
        return false;
    }

    startTimer (tickIntervalMs);
    return true;
}

void SamplingController::cancel()
{
    if (state != State::Running)
        return;

    setState (State::Cancelling);

    // Only send Note Off if a note is actually sounding (Sustain phase).
    // In Release / InterCellGap we've already released, and sending an extra
    // Note Off can confuse some synths.
    if (phase == CellPhase::Sustain)
        midi.sendNoteOff (session.channel, currentNote(), 0);

    audio.stopRecording();

    // Emit a partial SFZ for the in-progress batch (PRD F-SAMP-4) unless this
    // is a test run (no SFZ output) or we never finished the first cell.
    if (! testRunActive && cellIndex > 0)
        exportCurrentBatchSfz();

    finishBatch (State::Cancelled, "Cancelled by user.");
}

bool SamplingController::startCurrentCell()
{
    auto file = makeFileForCurrentCell();
    file.getParentDirectory().createDirectory();

    if (! audio.startRecording (file, session.outputFormat, session.captureBitDepth))
    {
        lastError = "Failed to start recording: " + file.getFullPathName();
        return false;
    }

    // Hold the timbre-layer modulation source at this layer's value.
    // No-op when session.layerSource == None.
    sendCurrentLayerModSource();

    midi.sendNoteOn (session.channel, currentNote(), static_cast<juce::uint8> (currentVelocity()));
    enterPhase (CellPhase::Sustain);

    const std::size_t cellsPerLayer =
        session.notes.size() * session.velocities.size() * static_cast<std::size_t> (session.roundRobins);

    cellIndex = static_cast<int> (
        layerIdx * cellsPerLayer
        + noteIdx * session.velocities.size() * static_cast<std::size_t> (session.roundRobins)
        + velIdx * static_cast<std::size_t> (session.roundRobins)
        + static_cast<std::size_t> (rrIdx)) + 1;

    if (onProgress)
        onProgress();

    return true;
}

void SamplingController::enterPhase (CellPhase newPhase)
{
    phase        = newPhase;
    phaseStartMs = static_cast<juce::int64> (juce::Time::getMillisecondCounter());
    if (newPhase == CellPhase::Release)
        silenceDetector.reset();
}

bool SamplingController::advanceToNextCell()
{
    ++rrIdx;
    if (rrIdx >= session.roundRobins)
    {
        rrIdx = 0;
        ++velIdx;
        if (velIdx >= session.velocities.size())
        {
            velIdx = 0;
            ++noteIdx;
            if (noteIdx >= session.notes.size())
            {
                // Matrix exhausted for this layer. The SFZ is written ONCE per
                // batch (not once per layer) — emit it only on the last layer.
                // Test runs skip SFZ output entirely.
                const bool lastLayer = (layerIdx + 1 >= static_cast<std::size_t> (layerCount()));
                if (! testRunActive && lastLayer)
                    exportCurrentBatchSfz();

                ++layerIdx;
                if (layerIdx >= static_cast<std::size_t> (layerCount()))
                    return false;
                // Next layer: re-run the matrix from the start.
                noteIdx = 0;
                velIdx  = 0;
                rrIdx   = 0;
            }
        }
    }
    return startCurrentCell();
}

void SamplingController::finishBatch (State finalState, const juce::String& message)
{
    stopTimer();

    if (finalState == State::Failed)
        lastError = message;

    // SFZ export already happened in advanceToNextCell when the matrix
    // completed (and on cancel, in cancel()).
    setState (finalState);
}

void SamplingController::exportCurrentBatchSfz()
{
    // SfzExporter resolves output to session.outputFolder.getChildFile(instrumentName)
    // and looks up WAVs by makeSampleFilename(instrumentName, ...). To target
    // outputFolder/<instrument>/<patch>/<patch>.sfz with WAVs named
    // <patch>_<note>_v<vel>_rr<N>.wav, hand the exporter a session copy whose
    // outputFolder is the instrument folder and whose instrumentName is the
    // patch label. When no patch is supplied, the unmodified session writes
    // outputFolder/<instrument>/<instrument>.sfz (legacy single-batch layout).
    SamplingSession batch = session;
    const bool hasPatch = session.patchName.trim().isNotEmpty();
    if (hasPatch)
    {
        batch.outputFolder   = session.outputFolder.getChildFile (session.instrumentName);
        batch.instrumentName = session.patchName;
        batch.patchName.clear();
    }

    const auto result = SfzExporter::exportToSfz (batch);
    if (! result.success)
    {
        const auto note = "SFZ export failed for \"" + currentBatchLabel() + "\": " + result.errorMessage;
        if (lastError.isEmpty())
            lastError = note;
    }
}

bool SamplingController::releaseDone (int elapsedMs)
{
    if (session.lengthMode == SamplingSession::LengthMode::FixedTime)
        return elapsedMs >= session.releaseMs;

    const float peakL = audio.getPeakLevel (0);
    const float peakR = audio.getPeakLevel (1);
    silenceDetector.pushPeak (juce::jmax (peakL, peakR), tickIntervalMs);

    if (silenceDetector.isSilent())
        return true;
    if (elapsedMs >= session.silenceTimeoutMs)
        return true;
    return false;
}

void SamplingController::timerCallback()
{
    if (state != State::Running)
        return;

    const int elapsed = elapsedSincePhaseStart();

    switch (phase)
    {
        case CellPhase::Sustain:
            if (elapsed >= session.sustainMs)
            {
                midi.sendNoteOff (session.channel, currentNote(), 0);
                enterPhase (CellPhase::Release);
            }
            break;

        case CellPhase::Release:
            if (releaseDone (elapsed))
            {
                audio.stopRecording();
                enterPhase (CellPhase::InterCellGap);
            }
            break;

        case CellPhase::InterCellGap:
            if (elapsed >= session.interCellGapMs)
            {
                if (! advanceToNextCell())
                    finishBatch (State::Completed, {});
            }
            break;
    }
}

int SamplingController::elapsedSincePhaseStart() const
{
    return static_cast<int> (
        static_cast<juce::int64> (juce::Time::getMillisecondCounter()) - phaseStartMs);
}

int SamplingController::currentNote() const noexcept
{
    return session.notes.notes()[noteIdx];
}

int SamplingController::currentVelocity() const noexcept
{
    return session.velocities[velIdx];
}

juce::File SamplingController::makeFileForCurrentCell() const
{
    if (testRunActive)
        return testRunFile;

    const auto fileName = makeSampleFilename (currentBatchLabel(),
                                              currentNote(),
                                              currentVelocity(),
                                              rrIdx + 1,
                                              currentLayerValue(),
                                              session.outputFormat);

    return currentBatchFolder().getChildFile (fileName);
}

int SamplingController::layerCount() const noexcept
{
    return session.layerCount();
}

std::optional<int> SamplingController::currentLayerValue() const noexcept
{
    if (session.layerSource == SamplingSession::LayerSource::None
        || session.layerValues.empty())
        return std::nullopt;

    if (layerIdx >= session.layerValues.size())
        return std::nullopt;

    return session.layerValues[layerIdx];
}

void SamplingController::sendCurrentLayerModSource()
{
    const auto v = currentLayerValue();
    if (! v.has_value()) return;

    switch (session.layerSource)
    {
        case SamplingSession::LayerSource::Cc:
            midi.sendController (session.channel, session.layerCcNumber, *v);
            break;
        case SamplingSession::LayerSource::ChannelAftertouch:
            midi.sendChannelAftertouch (session.channel, *v);
            break;
        case SamplingSession::LayerSource::ModWheel:
            midi.sendController (session.channel, 1, *v);
            break;
        case SamplingSession::LayerSource::None:
        default:
            break;
    }
}

juce::String SamplingController::currentBatchLabel() const
{
    if (session.patchName.trim().isNotEmpty())
        return session.patchName;
    return session.instrumentName;
}

juce::File SamplingController::currentBatchFolder() const
{
    // Layout:
    //   no patch: outputFolder/<instrument>/                  (legacy)
    //   patch:    outputFolder/<instrument>/<patch>/
    auto base = session.outputFolder.getChildFile (session.instrumentName);
    if (session.patchName.trim().isNotEmpty())
        return base.getChildFile (session.patchName);
    return base;
}

juce::File SamplingController::getOutputFolder() const
{
    // Reveal the instrument-level folder so the operator sees the per-patch
    // subfolder inside it (or the WAVs directly when no patch is set).
    return session.outputFolder.getChildFile (session.instrumentName);
}

void SamplingController::setState (State newState)
{
    state = newState;
    if (onStateChanged)
        onStateChanged (newState);
}

juce::String SamplingController::getCurrentCellLabel() const
{
    if (state == State::Idle || cellIndex == 0)
        return juce::String::fromUTF8 ("\xE2\x80\x94"); // U+2014 em-dash

    const int note = currentNote();
    const auto noteName = juce::MidiMessage::getMidiNoteName (note, true, true, 3);
    return noteName + " v" + juce::String (currentVelocity()) + " rr" + juce::String (rrIdx + 1);
}

int SamplingController::getEstimatedRemainingMs() const noexcept
{
    if (state != State::Running || totalCells <= 0)
        return 0;

    const int remainingCells = juce::jmax (0, totalCells - cellIndex + 1);
    const int releaseEstimate = (session.lengthMode == SamplingSession::LengthMode::FixedTime)
        ? session.releaseMs
        : session.minTailMs;  // lower-bound estimate for dB-threshold mode
    const int perCellMs = session.sustainMs + releaseEstimate + session.interCellGapMs;
    return remainingCells * perCellMs;
}

} // namespace samplemachine

