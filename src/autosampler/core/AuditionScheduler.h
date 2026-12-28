#pragma once

namespace samplemachine
{

// Phase machine for the Test/Play audition.
//
// Fed elapsed-ms deltas (audio thread reads block size + sample rate; tests
// hand-crank), it emits the next action the audition should take so the
// audition's noteOn → noteOff → release tail mirrors what the DAW would do
// when it plays the same SFZ. Pure C++ with no JUCE dependency — the test
// target compiles it standalone without juce_audio_devices.
//
// Threading: scheduler state is touched on the audio thread only after
// start() is observed by it (the message thread sets pending sustainMs/
// releaseMs into atomics; the audio callback picks them up on its next tick
// and calls start() locally). stop() is called from the audio thread too
// (Stop button → allSoundOff path runs after the callback has been detached,
// so the audio thread is no longer racing).
class AuditionScheduler
{
public:
    enum class Phase
    {
        Idle,      // no audition running
        Sustain,   // noteOn dispatched; counting down to noteOff
        Release,   // noteOff dispatched; counting down to playback-complete
        Done       // sustain + release elapsed; waiting on voice-count drop
    };

    enum class Action
    {
        Hold,         // no transition this tick
        EmitNoteOff,  // sustainMs reached → caller should send noteOff
        Complete      // sustain + release elapsed → playback may report complete
    };

    void start (int sustainMs_, int releaseMs_) noexcept
    {
        sustainMs = sustainMs_ > 0 ? sustainMs_ : 0;
        releaseMs = releaseMs_ > 0 ? releaseMs_ : 0;
        elapsedMs_ = 0;
        phase_     = Phase::Sustain;
    }

    Action advance (int deltaMs) noexcept
    {
        if (phase_ == Phase::Idle || phase_ == Phase::Done)
            return Action::Hold;
        if (deltaMs > 0)
            elapsedMs_ += deltaMs;

        if (phase_ == Phase::Sustain && elapsedMs_ >= sustainMs)
        {
            phase_ = Phase::Release;
            return Action::EmitNoteOff;
        }
        if (phase_ == Phase::Release && elapsedMs_ >= sustainMs + releaseMs)
        {
            phase_ = Phase::Done;
            return Action::Complete;
        }
        return Action::Hold;
    }

    void stop() noexcept
    {
        phase_     = Phase::Idle;
        elapsedMs_ = 0;
    }

    [[nodiscard]] Phase phase()      const noexcept { return phase_; }
    [[nodiscard]] int   elapsedMs()  const noexcept { return elapsedMs_; }
    [[nodiscard]] bool  hasReleased() const noexcept
    {
        return phase_ == Phase::Release || phase_ == Phase::Done;
    }
    [[nodiscard]] bool  isDone()     const noexcept { return phase_ == Phase::Done; }

private:
    Phase phase_     = Phase::Idle;
    int   sustainMs  = 0;
    int   releaseMs  = 0;
    int   elapsedMs_ = 0;
};

} // namespace samplemachine
