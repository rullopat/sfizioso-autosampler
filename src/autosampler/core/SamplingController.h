#pragma once

#include <juce_events/juce_events.h>

#include "core/SamplingSession.h"
#include "core/SilenceDetector.h"

#include <functional>
#include <optional>

namespace samplemachine
{

class MidiSink;
class AudioRecorder;

class SamplingController : private juce::Timer
{
public:
    enum class State
    {
        Idle,
        Running,
        Cancelling,
        Completed,
        Cancelled,
        Failed
    };

    SamplingController (MidiSink& midiSink, AudioRecorder& audioRecorder);
    ~SamplingController() override;

    bool start (SamplingSession session);

    // Pre-flight test capture: runs ONE cell using `base`'s timing /
    // length-mode / envelope settings on the given note + velocity, writing the
    // WAV to `outputWav`. Skips SFZ export and round robins. Editor distinguishes
    // test runs from real ones via isTestRun().
    bool startTest (SamplingSession base, int testNote, int testVelocity, juce::File outputWav);

    void cancel();

    [[nodiscard]] State           getState() const noexcept       { return state; }
    [[nodiscard]] int             getCellIndex() const noexcept   { return cellIndex; }
    [[nodiscard]] int             getTotalCells() const noexcept  { return totalCells; }
    [[nodiscard]] juce::String    getCurrentCellLabel() const;
    [[nodiscard]] juce::String    getLastError() const noexcept   { return lastError; }
    [[nodiscard]] juce::File      getOutputFolder() const;
    [[nodiscard]] int             getEstimatedRemainingMs() const noexcept;

    [[nodiscard]] bool       isTestRun() const noexcept       { return testRunActive; }
    [[nodiscard]] juce::File getTestCapturedFile() const      { return testRunFile; }
    [[nodiscard]] int        getTestSustainMs() const noexcept { return testRunActive ? session.sustainMs : 0; }
    [[nodiscard]] int        getTestReleaseMs() const noexcept { return testRunActive ? session.releaseMs : 0; }

    std::function<void()>          onProgress;
    std::function<void (State)>    onStateChanged;

private:
    enum class CellPhase
    {
        Sustain,
        Release,
        InterCellGap
    };

    void timerCallback() override;
    void enterPhase (CellPhase newPhase);
    bool startCommon (SamplingSession s);
    bool startCurrentCell();
    bool advanceToNextCell();
    void exportCurrentBatchSfz();
    void finishBatch (State finalState, const juce::String& message);
    bool releaseDone (int elapsedMs);
    int  elapsedSincePhaseStart() const;

    [[nodiscard]] int currentNote()     const noexcept;
    [[nodiscard]] int currentVelocity() const noexcept;
    [[nodiscard]] juce::String currentBatchLabel() const;
    [[nodiscard]] juce::File   currentBatchFolder() const;
    [[nodiscard]] juce::File makeFileForCurrentCell() const;

    // Layer helpers. When session.layerSource == None these all
    // collapse to no-ops / single-pass behavior.
    [[nodiscard]] int                layerCount() const noexcept;
    [[nodiscard]] std::optional<int> currentLayerValue() const noexcept;
    void sendCurrentLayerModSource(); // emit MIDI to hold the layer value before a cell's Note On

    void setState (State newState);

    MidiSink&       midi;
    AudioRecorder&  audio;
    SamplingSession session;

    State     state = State::Idle;
    CellPhase phase = CellPhase::Sustain;

    juce::int64 phaseStartMs = 0;

    int cellIndex  = 0;  // 1-based, monotonic
    int totalCells = 0;  // notes × vels × RRs × layers

    std::size_t noteIdx    = 0;
    std::size_t velIdx     = 0;
    int         rrIdx      = 0;
    std::size_t layerIdx   = 0;  // 0..max(1,layerValues.size())-1 (timbre layers)

    SilenceDetector silenceDetector;
    juce::String    lastError;

    bool       testRunActive = false;
    juce::File testRunFile;

    static constexpr int tickIntervalMs = 25;
};

} // namespace samplemachine
