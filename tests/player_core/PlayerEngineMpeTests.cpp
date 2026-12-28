// PlayerEngine-level MPE smoke tests.
//
// These exercise the dispatch path through PlayerEngine::processBlock, not
// sfizz's internal Synth/Voice/MidiState plumbing — that's covered by
// external/sfizz/tests/MPET.cpp. The point here is to catch regressions in
// the player_core glue: branching on MpeMode, channel translation
// (JUCE 1..16 → sfizz 0..15), and routing through the noteOn / cc /
// pitchWheel / channelAftertouch / polyAftertouch entry points
// of the engine.
//
// We use sfizz's built-in `*sine` generator so no external sample files
// are needed.

#include <PlayerEngine.h>

#include <juce_audio_basics/juce_audio_basics.h>

#include <catch2/catch_test_macros.hpp>

using namespace samplemachine;

namespace
{

// Minimal SFZ that's audible and bend-sensitive. Wide bend range so a
// pitch wheel of any magnitude produces a measurable frequency shift.
constexpr const char* kMpeSineSfz = R"(
<region>
sample=*sine
pitch_keycenter=60
lokey=0
hikey=127
ampeg_attack=0.001
ampeg_release=0.05
bend_up=4800
bend_down=-4800
volume=-12
)";

constexpr const char* kProgramSineSfz = R"(
<region>
sample=*sine
key=60
loprog=5
hiprog=5
ampeg_release=0.05
volume=-12
)";

// PlayerEngine is non-copyable + non-moveable, so the helper takes the
// engine by reference and configures it in place rather than returning
// a fresh instance.
void prepareEngine (PlayerEngine& engine, MpeMode mode)
{
    engine.prepareToPlay (44100.0, 256);
    engine.setMpeMode (mode, 48);
    REQUIRE (engine.loadSfzString (kMpeSineSfz, "test://mpe.sfz"));
}

float renderAndPeak (PlayerEngine& engine, juce::MidiBuffer&& midi, int blocks = 4)
{
    juce::AudioBuffer<float> buf (2, 256);
    float peak = 0.0f;
    for (int i = 0; i < blocks; ++i)
    {
        buf.clear();
        juce::MidiBuffer block;
        if (i == 0) block.swapWith (midi); // events fire on the first block
        engine.processBlock (buf, block);
        peak = std::max (peak, buf.getMagnitude (0, buf.getNumSamples()));
    }
    return peak;
}

} // namespace

TEST_CASE ("PlayerEngine renders audio in MpeMode::None", "[mpe][player_core]")
{
    PlayerEngine engine;
    prepareEngine (engine, MpeMode::None);

    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, juce::uint8 (100)), 0);

    const float peak = renderAndPeak (engine, std::move (midi));
    CHECK (peak > 0.0f);
    CHECK (engine.getNumActiveVoices() >= 1);
}

TEST_CASE ("PlayerEngine routes a member-channel noteOn in MpeMode::Full", "[mpe][player_core]")
{
    PlayerEngine engine;
    prepareEngine (engine, MpeMode::Full);

    juce::MidiBuffer midi;
    // JUCE channels are 1..16; channel 2 is an MPE member channel under
    // the standard MPE 1.0 lower-zone convention (master=1, members=2..16).
    midi.addEvent (juce::MidiMessage::noteOn (2, 60, juce::uint8 (100)), 0);

    const float peak = renderAndPeak (engine, std::move (midi));
    CHECK (peak > 0.0f);
    CHECK (engine.getNumActiveVoices() >= 1);
}

TEST_CASE ("PlayerEngine handles parallel notes on independent member channels", "[mpe][player_core]")
{
    PlayerEngine engine;
    prepareEngine (engine, MpeMode::Full);

    // Three notes simultaneously on three different member channels —
    // simulates a 3-finger MPE chord. Smoke-tests the per-channel
    // noteOn dispatch path doesn't trample state across channels.
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (2, 60, juce::uint8 (100)), 0);
    midi.addEvent (juce::MidiMessage::noteOn (3, 64, juce::uint8 (100)), 0);
    midi.addEvent (juce::MidiMessage::noteOn (4, 67, juce::uint8 (100)), 0);

    const float peak = renderAndPeak (engine, std::move (midi));
    CHECK (peak > 0.0f);
    CHECK (engine.getNumActiveVoices() >= 3);
}

TEST_CASE ("PlayerEngine accepts pitch bend / CC / aftertouch on member channels", "[mpe][player_core]")
{
    // Smoke-tests the full dispatch surface: pitchWheel,
    // cc, channelAftertouch, polyAftertouch all reachable through
    // the JUCE message → channel-aware sfizz API path. We don't assert
    // on the specific modulation result (that's sfizz's MPET.cpp); we
    // just verify the dispatch doesn't drop events or crash.
    PlayerEngine engine;
    prepareEngine (engine, MpeMode::Full);

    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn          (2, 60, juce::uint8 (100)), 0);
    midi.addEvent (juce::MidiMessage::pitchWheel      (2, 12000),                  10);
    midi.addEvent (juce::MidiMessage::controllerEvent (2, 74, 90),                 20);
    midi.addEvent (juce::MidiMessage::channelPressureChange (2, 110),              30);
    midi.addEvent (juce::MidiMessage::aftertouchChange      (2, 60, 80),           40);

    const float peak = renderAndPeak (engine, std::move (midi));
    CHECK (peak > 0.0f);
    CHECK (engine.getNumActiveVoices() >= 1);
}

TEST_CASE ("PlayerEngine forwards global Program Change with MPE filtering", "[mpe][program_change][player_core]")
{
    PlayerEngine engine;
    engine.prepareToPlay (44100.0, 256);
    REQUIRE (engine.loadSfzString (kProgramSineSfz, "test://program.sfz"));

    juce::MidiBuffer midi;

    SECTION ("MPE off accepts Program Change globally from a non-Manager channel")
    {
        engine.setMpeMode (MpeMode::None);
        midi.addEvent (juce::MidiMessage::programChange (2, 5), 0);
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, juce::uint8 (100)), 1);
        CHECK (renderAndPeak (engine, std::move (midi)) > 0.0f);
        CHECK (engine.getNumActiveVoices() >= 1);
    }

    SECTION ("MPE Full drops Program Change from a Member Channel")
    {
        engine.setMpeMode (MpeMode::Full);
        midi.addEvent (juce::MidiMessage::programChange (2, 5), 0);
        midi.addEvent (juce::MidiMessage::noteOn (2, 60, juce::uint8 (100)), 1);
        CHECK (renderAndPeak (engine, std::move (midi)) == 0.0f);
        CHECK (engine.getNumActiveVoices() == 0);
    }
}

TEST_CASE ("PlayerEngine setMpeMode is callable mid-session without crashing", "[mpe][player_core]")
{
    // Mirrors what a plugin does when the user
    // flips the runtime MPE selector during playback. The host shell
    // brackets the call with suspendProcessing(true/false); here we just
    // verify the engine survives the mode change and renders cleanly
    // afterwards.
    PlayerEngine engine;
    prepareEngine (engine, MpeMode::Full);

    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (2, 60, juce::uint8 (100)), 0);
    (void) renderAndPeak (engine, std::move (midi), 2);

    engine.setMpeMode (MpeMode::None);
    engine.setMpeMode (MpeMode::Pressure);
    engine.setMpeMode (MpeMode::Full, 48);

    juce::MidiBuffer midi2;
    midi2.addEvent (juce::MidiMessage::noteOn (3, 64, juce::uint8 (100)), 0);
    const float peak = renderAndPeak (engine, std::move (midi2));
    CHECK (peak > 0.0f);
}
