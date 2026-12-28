#include <catch2/catch_test_macros.hpp>

#include "core/AuditionScheduler.h"

using samplemachine::AuditionScheduler;

// Pure scheduler unit test. Confirms the noteOn → noteOff →
// release-tail cycle the audio thread will drive when feeding elapsed-ms
// deltas into the scheduler. No JUCE Timer, no real audio — just deterministic
// hand-cranks so the regression of "audition never sends noteOff" (the bug
// that hid truncated release tails) is caught here without needing a device.

TEST_CASE ("scheduler stays Idle until start()", "[AuditionScheduler]")
{
    AuditionScheduler s;
    REQUIRE (s.phase() == AuditionScheduler::Phase::Idle);
    REQUIRE (s.advance (100) == AuditionScheduler::Action::Hold);
    REQUIRE (s.phase() == AuditionScheduler::Phase::Idle);
}

TEST_CASE ("scheduler emits noteOff exactly once at sustainMs", "[AuditionScheduler]")
{
    AuditionScheduler s;
    s.start (1000, 500);

    // 99 ticks of 10 ms = 990 ms — still below the sustain threshold.
    for (int i = 0; i < 99; ++i)
        REQUIRE (s.advance (10) == AuditionScheduler::Action::Hold);

    REQUIRE (s.phase() == AuditionScheduler::Phase::Sustain);

    // The 100th tick takes us to 1000 ms — this is where noteOff fires.
    REQUIRE (s.advance (10) == AuditionScheduler::Action::EmitNoteOff);
    REQUIRE (s.phase() == AuditionScheduler::Phase::Release);

    // Subsequent ticks during the release window must not re-emit noteOff.
    REQUIRE (s.advance (10) == AuditionScheduler::Action::Hold);
    REQUIRE (s.advance (10) == AuditionScheduler::Action::Hold);
}

TEST_CASE ("scheduler reports Complete after sustain + release have elapsed",
           "[AuditionScheduler]")
{
    AuditionScheduler s;
    s.start (1000, 500);

    // Walk through the sustain phase.
    for (int i = 0; i < 100; ++i)
        s.advance (10);
    REQUIRE (s.phase() == AuditionScheduler::Phase::Release);

    // 49 more ticks of 10 ms = 1490 ms — still inside the release window.
    for (int i = 0; i < 49; ++i)
        REQUIRE (s.advance (10) == AuditionScheduler::Action::Hold);

    // The 50th post-release tick crosses 1500 ms total — Done fires once.
    REQUIRE (s.advance (10) == AuditionScheduler::Action::Complete);
    REQUIRE (s.phase() == AuditionScheduler::Phase::Done);

    // Done is sticky.
    REQUIRE (s.advance (1000) == AuditionScheduler::Action::Hold);
    REQUIRE (s.phase() == AuditionScheduler::Phase::Done);
}

TEST_CASE ("scheduler stop() returns to Idle and ignores subsequent ticks",
           "[AuditionScheduler]")
{
    AuditionScheduler s;
    s.start (1000, 500);
    s.advance (200);
    REQUIRE (s.phase() == AuditionScheduler::Phase::Sustain);

    s.stop();
    REQUIRE (s.phase() == AuditionScheduler::Phase::Idle);
    REQUIRE (s.advance (10000) == AuditionScheduler::Action::Hold);
    REQUIRE (s.phase() == AuditionScheduler::Phase::Idle);
}

TEST_CASE ("scheduler tolerates large block-quantised deltas overshooting sustainMs",
           "[AuditionScheduler]")
{
    // A 256-sample block at 48 kHz is ~5 ms, which gives clean 1000 ms /
    // 5 ms boundaries. A 4096-sample block at 48 kHz is ~85 ms, so the
    // first tick after sustainMs may overshoot by up to one block. The
    // scheduler must still emit noteOff on the first overshooting tick
    // and not silently swallow it.
    AuditionScheduler s;
    s.start (100, 100);

    REQUIRE (s.advance (85) == AuditionScheduler::Action::Hold);
    REQUIRE (s.phase() == AuditionScheduler::Phase::Sustain);

    // 85 + 85 = 170 ms — overshoots sustainMs by 70 ms in a single step.
    REQUIRE (s.advance (85) == AuditionScheduler::Action::EmitNoteOff);
    REQUIRE (s.phase() == AuditionScheduler::Phase::Release);
}

TEST_CASE ("scheduler fast-paths Complete when releaseMs is zero", "[AuditionScheduler]")
{
    // Defensive: a session with releaseMs = 0 (legal — it means "no
    // post-noteOff capture window") should still let the audition end. No
    // separate Hold tick required between EmitNoteOff and Complete.
    AuditionScheduler s;
    s.start (100, 0);
    REQUIRE (s.advance (100) == AuditionScheduler::Action::EmitNoteOff);
    REQUIRE (s.advance (1)   == AuditionScheduler::Action::Complete);
}
