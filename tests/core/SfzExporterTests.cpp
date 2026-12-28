#include <catch2/catch_test_macros.hpp>

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>

#include "core/SampleFilename.h"
#include "core/SfzExporter.h"
#include "core/SamplingSession.h"

using samplemachine::SamplingSession;
using samplemachine::SfzExporter;
using samplemachine::makeSampleFilename;
using samplemachine::midiNoteName;

namespace
{
    int countOccurrences (const juce::String& haystack, const juce::String& needle)
    {
        int count = 0;
        int from  = 0;
        for (;;)
        {
            const int idx = haystack.indexOf (from, needle);
            if (idx < 0) break;
            ++count;
            from = idx + needle.length();
        }
        return count;
    }
}

TEST_CASE ("midiNoteName uses C3 = 60 convention with sharps as 's'", "[SampleFilename]")
{
    REQUIRE (midiNoteName (60)  == "C3");
    REQUIRE (midiNoteName (61)  == "Cs3");
    REQUIRE (midiNoteName (48)  == "C2");
    REQUIRE (midiNoteName (72)  == "C4");
    REQUIRE (midiNoteName (21)  == "A-1");   // Yamaha/Logic convention: C3 = middle C
    REQUIRE (midiNoteName (108) == "C7");
}

TEST_CASE ("makeSampleFilename matches the convention used by SamplingController", "[SampleFilename]")
{
    REQUIRE (makeSampleFilename ("Prophet5", 60, 100, 1) == "Prophet5_C3_v100_rr1.wav");
    REQUIRE (makeSampleFilename ("Prophet5", 61, 100, 2) == "Prophet5_Cs3_v100_rr2.wav");
}

TEST_CASE ("makeSampleFilename appends _t<value> when a layer value is supplied",
           "[SampleFilename]")
{
    REQUIRE (makeSampleFilename ("Messenger", 60, 100, 1, 0)
                == "Messenger_C3_v100_rr1_t0.wav");
    REQUIRE (makeSampleFilename ("Messenger", 60, 100, 1, 64)
                == "Messenger_C3_v100_rr1_t64.wav");
    REQUIRE (makeSampleFilename ("Messenger", 60, 100, 1, 127)
                == "Messenger_C3_v100_rr1_t127.wav");
    // Default-constructed optional means "no layer suffix" — same as the legacy form.
    REQUIRE (makeSampleFilename ("Messenger", 60, 100, 1, std::nullopt)
                == "Messenger_C3_v100_rr1.wav");
}

TEST_CASE ("makeSampleFilename swaps the extension to .flac when the FLAC format is chosen",
           "[SampleFilename]")
{
    using OutputFormat = samplemachine::SamplingSession::OutputFormat;

    // Default arg keeps the WAV-era behaviour for every existing call site.
    REQUIRE (makeSampleFilename ("Prophet5", 60, 100, 1) == "Prophet5_C3_v100_rr1.wav");
    REQUIRE (makeSampleFilename ("Prophet5", 60, 100, 1, std::nullopt, OutputFormat::Wav)
                == "Prophet5_C3_v100_rr1.wav");

    // Explicit FLAC switches the extension; the rest of the name pattern is unchanged.
    REQUIRE (makeSampleFilename ("Prophet5", 60, 100, 1, std::nullopt, OutputFormat::Flac)
                == "Prophet5_C3_v100_rr1.flac");
    REQUIRE (makeSampleFilename ("Messenger", 60, 100, 1, 64, OutputFormat::Flac)
                == "Messenger_C3_v100_rr1_t64.flac");
}

TEST_CASE ("SFZ generator emits header blocks", "[SfzExporter]")
{
    SamplingSession s;
    s.notes        = samplemachine::NoteRange::range (60, 60);
    s.velocities   = { 100 };
    s.roundRobins  = 1;
    s.instrumentName = "Piano";

    const auto sfz = SfzExporter::generateSfzText (s);

    REQUIRE (sfz.contains ("// Sfizioso Autosampler - Piano"));
    REQUIRE (sfz.contains ("<global>"));
    REQUIRE (sfz.contains ("<group>"));
    REQUIRE (sfz.contains ("<region>"));
    REQUIRE_FALSE (sfz.contains ("<control>"));
}

TEST_CASE ("ampeg_release is fixed at 10 s so the envelope doesn't squash the captured tail",
           "[SfzExporter]")
{
    // Fixes a past bug where ampeg_release was hard-coded at 0.5 s and
    // truncated longer captured tails. The first attempt at a fix set
    // ampeg_release = session.releaseMs / 1000, but that tied two unrelated
    // knobs together — the recording window and the envelope release shape —
    // and the linear amp-env fade still attenuated the WAV's natural decay
    // during playback (audition decayed visibly faster than Test capture).
    //
    // Fixed at 10 s, the envelope is essentially transparent during any
    // reasonable capture window (the WAV's natural decay dominates) and the
    // WAV ends naturally with loop_mode=no_loop so the long envelope doesn't
    // extend playback past WAV-end.
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Piano";

    SECTION ("default session emits ampeg_release=10.0")
    {
        const auto sfz = SfzExporter::generateSfzText (s);
        REQUIRE (sfz.contains ("ampeg_release=10.0"));
        REQUIRE_FALSE (sfz.contains ("ampeg_release=0.5"));
        REQUIRE_FALSE (sfz.contains ("ampeg_release=1.5"));
    }

    SECTION ("ampeg_release does not vary with releaseMs")
    {
        s.releaseMs = 5000;
        const auto sfz = SfzExporter::generateSfzText (s);
        REQUIRE (sfz.contains ("ampeg_release=10.0"));
    }
}

// Amp envelope -----------------------------------------------------------------
//
// The visual ADSR editor writes amp-envelope choices into the SFZ
// via SamplingSession::sfzEnvelopeMode + envelopeOverrides. These pin the
// emission contract: the default stays byte-identical to the historical
// output; ReleaseOnly honours an explicit release; FullAdsr adds
// attack/decay/sustain. The double-envelope CAVEAT lives in SfzExporter.cpp.

TEST_CASE ("Default ReleaseOnly emits the historical fixed release and no A/D/S",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Piano";
    // Defaults: sfzEnvelopeMode == ReleaseOnly, no overrides.

    const auto sfz = SfzExporter::generateSfzText (s);
    REQUIRE (sfz.contains ("ampeg_release=10.0"));
    REQUIRE_FALSE (sfz.contains ("ampeg_attack"));
    REQUIRE_FALSE (sfz.contains ("ampeg_decay"));
    REQUIRE_FALSE (sfz.contains ("ampeg_sustain"));
}

TEST_CASE ("ReleaseOnly with an explicit release override replaces the fixed 10 s",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Piano";
    s.envelopeOverrides.releaseMs = 500;  // 0.5 s

    const auto sfz = SfzExporter::generateSfzText (s);
    REQUIRE (sfz.contains ("ampeg_release=0.5000"));
    REQUIRE_FALSE (sfz.contains ("ampeg_release=10.0"));
    // Still ReleaseOnly mode → no attack/decay/sustain emitted.
    REQUIRE_FALSE (sfz.contains ("ampeg_attack"));
    REQUIRE_FALSE (sfz.contains ("ampeg_sustain"));
}

TEST_CASE ("A release override of 0 floors at 0.05 s ",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Piano";
    s.envelopeOverrides.releaseMs = 0;

    const auto sfz = SfzExporter::generateSfzText (s);
    REQUIRE (sfz.contains ("ampeg_release=0.0500"));
}

TEST_CASE ("FullAdsr emits attack/decay/sustain plus the chosen release",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes           = samplemachine::NoteRange::range (60, 60);
    s.velocities      = { 100 };
    s.roundRobins     = 1;
    s.instrumentName  = "Piano";
    s.sfzEnvelopeMode = SamplingSession::SfzEnvelopeMode::FullAdsr;
    s.envelopeOverrides.attackMs       = 5;     // 0.005 s
    s.envelopeOverrides.decayMs        = 200;   // 0.2 s
    s.envelopeOverrides.sustainPercent = 70;
    s.envelopeOverrides.releaseMs      = 1200;  // 1.2 s

    const auto sfz = SfzExporter::generateSfzText (s);
    REQUIRE (sfz.contains ("ampeg_attack=0.0050"));
    REQUIRE (sfz.contains ("ampeg_decay=0.2000"));
    REQUIRE (sfz.contains ("ampeg_sustain=70"));
    REQUIRE (sfz.contains ("ampeg_release=1.2000"));
}

TEST_CASE ("FullAdsr without overrides falls back to neutral 0 / 0 / 100% / 10 s",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes           = samplemachine::NoteRange::range (60, 60);
    s.velocities      = { 100 };
    s.roundRobins     = 1;
    s.instrumentName  = "Piano";
    s.sfzEnvelopeMode = SamplingSession::SfzEnvelopeMode::FullAdsr;

    const auto sfz = SfzExporter::generateSfzText (s);
    REQUIRE (sfz.contains ("ampeg_attack=0.0000"));
    REQUIRE (sfz.contains ("ampeg_decay=0.0000"));
    REQUIRE (sfz.contains ("ampeg_sustain=100"));
    REQUIRE (sfz.contains ("ampeg_release=10.0"));  // unset release stays transparent
}

TEST_CASE ("The audition shares the FullAdsr <global> block ",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes           = samplemachine::NoteRange::range (60, 60);
    s.velocities      = { 100 };
    s.roundRobins     = 1;
    s.instrumentName  = "Piano";
    s.sfzEnvelopeMode = SamplingSession::SfzEnvelopeMode::FullAdsr;
    s.envelopeOverrides.attackMs  = 10;   // 0.01 s
    s.envelopeOverrides.releaseMs = 800;  // 0.8 s

    const auto fakeWav = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("nonexistent_adsr_audition.wav");
    const auto audition = SfzExporter::buildAuditionSfzText (s, fakeWav, 60, 100, std::nullopt);
    const auto fullPack = SfzExporter::generateSfzText (s);

    REQUIRE (audition.contains ("ampeg_attack=0.0100"));
    REQUIRE (audition.contains ("ampeg_release=0.8000"));

    auto extractGlobalBlock = [] (const juce::String& sfz) -> juce::String
    {
        const int begin = sfz.indexOf ("<global>");
        REQUIRE (begin >= 0);
        const int end = sfz.indexOf (begin + 1, "<");
        REQUIRE (end > begin);
        return sfz.substring (begin, end);
    };

    REQUIRE (extractGlobalBlock (audition) == extractGlobalBlock (fullPack));
}

// Audition SFZ -----------------------------------------------------------------
//
// The Test → Play audition must load the SAME `<global>` block as the full
// pack, otherwise an audition can hide a global-block bug like truncated release tails
// (hard-coded 0.5 s release truncating the captured tail). buildAuditionSfzText
// is the new shared entry point — these tests pin its contract.

TEST_CASE ("buildAuditionSfzText shares the <global> block with generateSfzText",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Piano";
    s.releaseMs      = 2500;

    const auto fakeWav = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("nonexistent_audition.wav");

    const auto audition = SfzExporter::buildAuditionSfzText (s, fakeWav, 60, 100, std::nullopt);

    SECTION ("ampeg_release is the fixed 10 s the global block emits, regardless of releaseMs")
    {
        REQUIRE (audition.contains ("ampeg_release=10.0"));
        REQUIRE_FALSE (audition.contains ("ampeg_release=0.5"));
        REQUIRE_FALSE (audition.contains ("ampeg_release=2.5"));
    }

    SECTION ("region-level opcodes describe the just-captured cell")
    {
        REQUIRE (audition.contains ("sample=" + fakeWav.getFullPathName()));
        REQUIRE (audition.contains ("pitch_keycenter=60"));
        REQUIRE (audition.contains ("lokey=0"));
        REQUIRE (audition.contains ("hikey=127"));
        REQUIRE (audition.contains ("lovel=1"));
        REQUIRE (audition.contains ("hivel=127"));
    }

    SECTION ("the <global> block is byte-equivalent to the full pack's")
    {
        const auto fullPack = SfzExporter::generateSfzText (s);

        auto extractGlobalBlock = [] (const juce::String& sfz) -> juce::String
        {
            const int begin = sfz.indexOf ("<global>");
            REQUIRE (begin >= 0);
            const int end = sfz.indexOf (begin + 1, "<");
            REQUIRE (end > begin);
            return sfz.substring (begin, end);
        };

        REQUIRE (extractGlobalBlock (audition) == extractGlobalBlock (fullPack));
    }
}

TEST_CASE ("buildAuditionSfzText skips xfin/xfout opcodes even when the session is layered",
           "[SfzExporter]")
{
    // A single-cell audition can't crossfade with itself — there's only one
    // region. The audition deliberately drops timbre-layer opcodes so the
    // emitted SFZ is well-formed for the one captured WAV.
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Messenger";
    s.layerSource    = SamplingSession::LayerSource::Cc;
    s.layerCcNumber  = 74;
    s.layerValues    = { 0, 64, 127 };

    const auto fakeWav = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("layer_audition.wav");
    const auto audition = SfzExporter::buildAuditionSfzText (s, fakeWav, 60, 100, 64);

    REQUIRE_FALSE (audition.contains ("xfin"));
    REQUIRE_FALSE (audition.contains ("xfout"));
}

TEST_CASE ("buildAuditionSfzText emits one_shot when the session is one-shot",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Drum";
    s.oneShot        = true;

    const auto fakeWav = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("oneshot.wav");
    const auto audition = SfzExporter::buildAuditionSfzText (s, fakeWav, 60, 100, std::nullopt);

    REQUIRE (audition.contains ("loop_mode=one_shot"));
    REQUIRE_FALSE (audition.contains ("loop_mode=loop_continuous"));
}

TEST_CASE ("SFZ single-note single-velocity single-RR maps full key + velocity range", "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Piano";

    const auto sfz = SfzExporter::generateSfzText (s);

    REQUIRE (sfz.contains ("sample=Piano_C3_v100_rr1.wav"));
    REQUIRE (sfz.contains ("pitch_keycenter=60"));
    REQUIRE (sfz.contains ("lokey=0"));
    REQUIRE (sfz.contains ("hikey=127"));
    REQUIRE (sfz.contains ("lovel=1"));
    REQUIRE (sfz.contains ("hivel=127"));

    REQUIRE_FALSE (sfz.contains ("lorand"));
    REQUIRE_FALSE (sfz.contains ("hirand"));
}

TEST_CASE ("SFZ key-range midpoints split contiguously between sampled notes", "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::interval (48, 60, 3);  // 48,51,54,57,60
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "P5";

    const auto sfz = SfzExporter::generateSfzText (s);

    REQUIRE (sfz.contains ("pitch_keycenter=48"));
    REQUIRE (sfz.contains ("pitch_keycenter=51"));
    REQUIRE (sfz.contains ("pitch_keycenter=54"));
    REQUIRE (sfz.contains ("pitch_keycenter=57"));
    REQUIRE (sfz.contains ("pitch_keycenter=60"));

    // First note extends down to 0
    REQUIRE (sfz.contains ("lokey=0\nhikey=49"));
    // Middle notes use midpoints
    REQUIRE (sfz.contains ("lokey=50\nhikey=52"));
    REQUIRE (sfz.contains ("lokey=53\nhikey=55"));
    REQUIRE (sfz.contains ("lokey=56\nhikey=58"));
    // Last note extends up to 127
    REQUIRE (sfz.contains ("lokey=59\nhikey=127"));
}

TEST_CASE ("SFZ velocity layers split between sampled velocities and last extends to 127", "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 50, 100 };
    s.roundRobins    = 1;
    s.instrumentName = "P5";

    const auto sfz = SfzExporter::generateSfzText (s);

    REQUIRE (countOccurrences (sfz, "<group>") == 2);

    REQUIRE (sfz.contains ("lovel=1\nhivel=50"));
    REQUIRE (sfz.contains ("lovel=51\nhivel=127"));

    REQUIRE (sfz.contains ("sample=P5_C3_v50_rr1.wav"));
    REQUIRE (sfz.contains ("sample=P5_C3_v100_rr1.wav"));
}

TEST_CASE ("SFZ round-robins emit one region per RR with lorand/hirand partitioning", "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 3;
    s.instrumentName = "P5";

    const auto sfz = SfzExporter::generateSfzText (s);

    REQUIRE (countOccurrences (sfz, "<region>") == 3);

    REQUIRE (sfz.contains ("sample=P5_C3_v100_rr1.wav"));
    REQUIRE (sfz.contains ("sample=P5_C3_v100_rr2.wav"));
    REQUIRE (sfz.contains ("sample=P5_C3_v100_rr3.wav"));

    REQUIRE (sfz.contains ("lorand=0.0000"));
    REQUIRE (sfz.contains ("hirand=0.3333"));
    REQUIRE (sfz.contains ("lorand=0.3333"));
    REQUIRE (sfz.contains ("hirand=0.6667"));
    REQUIRE (sfz.contains ("lorand=0.6667"));
    REQUIRE (sfz.contains ("hirand=1.0000"));
}

TEST_CASE ("SFZ region count = notes x velocities x roundRobins", "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::interval (48, 60, 3);  // 5 notes
    s.velocities     = { 50, 100, 127 };                                // 3 velocities
    s.roundRobins    = 2;                                               // 2 RR
    s.instrumentName = "P5";

    const auto sfz = SfzExporter::generateSfzText (s);
    REQUIRE (countOccurrences (sfz, "<region>") == 5 * 3 * 2);
    REQUIRE (countOccurrences (sfz, "<group>")  == 3);
}

TEST_CASE ("exportToSfz writes file to outputFolder/instrument/instrument.sfz", "[SfzExporter]")
{
    auto tempRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("SfiziosoAutosamplerTests_SfzExporter");
    tempRoot.deleteRecursively();
    tempRoot.createDirectory();

    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.outputFolder   = tempRoot;
    s.instrumentName = "TestInst";

    const auto result = SfzExporter::exportToSfz (s);

    REQUIRE (result.success);
    REQUIRE (result.sfzFile.existsAsFile());
    REQUIRE (result.sfzFile.getFileName() == "TestInst.sfz");
    REQUIRE (result.sfzFile.getParentDirectory().getFileName() == "TestInst");

    const auto contents = result.sfzFile.loadFileAsString();
    REQUIRE (contents.contains ("sample=TestInst_C3_v100_rr1.wav"));

    tempRoot.deleteRecursively();
}

TEST_CASE ("exportToSfz refuses an invalid session", "[SfzExporter]")
{
    SamplingSession s;  // default is valid
    s.velocities = {};  // make it invalid

    const auto result = SfzExporter::exportToSfz (s);
    REQUIRE_FALSE (result.success);
    REQUIRE (result.errorMessage.isNotEmpty());
}

TEST_CASE ("SFZ generator emits loop opcodes when loopInfo has hasLoop=true", "[SfzExporter]")
{
    SamplingSession s;
    s.notes        = samplemachine::NoteRange::range (60, 60);
    s.velocities   = { 100 };
    s.roundRobins  = 1;
    s.instrumentName = "Pad";

    SfzExporter::LoopInfoByFilename loopInfo;
    samplemachine::LoopPoints lp;
    lp.hasLoop   = true;
    lp.loopStart = 12345;
    lp.loopEnd   = 67890;
    loopInfo["Pad_C3_v100_rr1.wav"] = lp;

    const auto sfz = SfzExporter::generateSfzText (s, loopInfo);

    REQUIRE (sfz.contains ("loop_mode=loop_continuous"));
    REQUIRE (sfz.contains ("loop_start=12345"));
    REQUIRE (sfz.contains ("loop_end=67890"));
}

TEST_CASE ("SearchXFade no longer emits a runtime loop_crossfade (baked into WAV)",
           "[SfzExporter]")
{
    // The crossfade is now baked into the WAV at export (LoopCrossfadeBaker), so
    // the SFZ carries a plain seamless loop with NO loop_crossfade opcode —
    // regardless of the configured crossfade length.
    SamplingSession s;
    s.notes        = samplemachine::NoteRange::range (60, 60);
    s.velocities   = { 100 };
    s.roundRobins  = 1;
    s.instrumentName = "Pad";
    s.loopMode     = SamplingSession::LoopMode::SearchXFade;
    s.loopCrossfadeSeconds = 0.75f;

    SfzExporter::LoopInfoByFilename loopInfo;
    samplemachine::LoopPoints lp;
    lp.hasLoop   = true;
    lp.loopStart = 1000;
    lp.loopEnd   = 2000;
    loopInfo["Pad_C3_v100_rr1.wav"] = lp;

    const auto sfz = SfzExporter::generateSfzText (s, loopInfo);

    REQUIRE (sfz.contains ("loop_mode=loop_continuous"));
    REQUIRE (sfz.contains ("loop_start=1000"));
    REQUIRE (sfz.contains ("loop_end=2000"));
    REQUIRE_FALSE (sfz.contains ("loop_crossfade="));
}

TEST_CASE ("Search (no XFade) omits loop_crossfade", "[SfzExporter]")
{
    SamplingSession s;
    s.notes        = samplemachine::NoteRange::range (60, 60);
    s.velocities   = { 100 };
    s.roundRobins  = 1;
    s.instrumentName = "Pad";
    s.loopMode     = SamplingSession::LoopMode::Search;

    SfzExporter::LoopInfoByFilename loopInfo;
    samplemachine::LoopPoints lp;
    lp.hasLoop   = true;
    lp.loopStart = 1000;
    lp.loopEnd   = 2000;
    loopInfo["Pad_C3_v100_rr1.wav"] = lp;

    const auto sfz = SfzExporter::generateSfzText (s, loopInfo);

    REQUIRE (sfz.contains ("loop_mode=loop_continuous"));
    REQUIRE (sfz.contains ("loop_start=1000"));
    REQUIRE (sfz.contains ("loop_end=2000"));
    REQUIRE_FALSE (sfz.contains ("loop_crossfade="));
}

TEST_CASE ("SFZ generator emits one region per (cell, layer) when timbre layers are configured",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Messenger";
    s.layerSource    = SamplingSession::LayerSource::Cc;
    s.layerCcNumber  = 74;
    s.layerValues    = { 0, 32, 64, 96, 127 };

    const auto sfz = SfzExporter::generateSfzText (s);

    // Five layers means five regions for the single (note, vel, rr) cell.
    REQUIRE (countOccurrences (sfz, "<region>") == 5);

    // Each layer's WAV is referenced with the _t<value> suffix.
    REQUIRE (sfz.contains ("sample=Messenger_C3_v100_rr1_t0.wav"));
    REQUIRE (sfz.contains ("sample=Messenger_C3_v100_rr1_t32.wav"));
    REQUIRE (sfz.contains ("sample=Messenger_C3_v100_rr1_t64.wav"));
    REQUIRE (sfz.contains ("sample=Messenger_C3_v100_rr1_t96.wav"));
    REQUIRE (sfz.contains ("sample=Messenger_C3_v100_rr1_t127.wav"));

    // CC source -> ccN crossfade opcodes.
    REQUIRE (sfz.contains ("xfin_lo_cc74"));
    REQUIRE (sfz.contains ("xfin_hi_cc74"));
    REQUIRE (sfz.contains ("xfout_lo_cc74"));
    REQUIRE (sfz.contains ("xfout_hi_cc74"));
}

TEST_CASE ("SFZ generator emits xfin/xfout_polyaft when layer source is ChannelAftertouch",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Messenger";
    s.layerSource    = SamplingSession::LayerSource::ChannelAftertouch;
    s.layerValues    = { 0, 64, 127 };

    const auto sfz = SfzExporter::generateSfzText (s);

    REQUIRE (sfz.contains ("xfin_lo_polyaft"));
    REQUIRE (sfz.contains ("xfin_hi_polyaft"));
    REQUIRE (sfz.contains ("xfout_lo_polyaft"));
    REQUIRE (sfz.contains ("xfout_hi_polyaft"));
    REQUIRE_FALSE (sfz.contains ("xfin_lo_cc"));
}

TEST_CASE ("SFZ generator emits cc1 crossfade opcodes when layer source is ModWheel",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Synth";
    s.layerSource    = SamplingSession::LayerSource::ModWheel;
    s.layerValues    = { 0, 64, 127 };

    const auto sfz = SfzExporter::generateSfzText (s);

    REQUIRE (sfz.contains ("xfin_lo_cc1"));
    REQUIRE (sfz.contains ("xfin_hi_cc1"));
    REQUIRE (sfz.contains ("xfout_lo_cc1"));
    REQUIRE (sfz.contains ("xfout_hi_cc1"));
}

TEST_CASE ("Timbre response warps the crossfade boundaries; Linear is unchanged",
           "[SfzExporter]")
{
    SamplingSession base;
    base.notes          = samplemachine::NoteRange::range (60, 60);
    base.velocities     = { 100 };
    base.roundRobins    = 1;
    base.instrumentName = "Messenger";
    base.layerSource    = SamplingSession::LayerSource::Cc;
    base.layerCcNumber  = 74;
    base.layerValues    = { 0, 32, 64, 96, 127 };

    auto linear = base; linear.timbreResponse = SamplingSession::VelocityResponse::Linear;
    auto exp3   = base; exp3.timbreResponse   = SamplingSession::VelocityResponse::Exp3;

    const auto sfzLin = SfzExporter::generateSfzText (linear);
    const auto sfzExp = SfzExporter::generateSfzText (exp3);

    // Linear is the identity warp — its output must equal a session that never
    // set timbreResponse at all (default Linear).
    REQUIRE (sfzLin == SfzExporter::generateSfzText (base));

    // The physical layers are untouched (the held capture values still pick the
    // same WAVs) ...
    REQUIRE (sfzExp.contains ("_t0.wav"));
    REQUIRE (sfzExp.contains ("_t127.wav"));

    // ... but a non-Linear curve must move the crossfade boundaries.
    REQUIRE (sfzLin != sfzExp);

    // The warp pins the extremes: first layer fades in from 0, last fades out
    // at 127, so the full modulation range is still covered.
    REQUIRE (sfzExp.contains ("xfin_lo_cc74=0"));
    REQUIRE (sfzExp.contains ("xfout_hi_cc74=127"));
}

TEST_CASE ("SFZ generator without layers emits the legacy single-region-per-cell output",
           "[SfzExporter]")
{
    // Round-trip check: with layerSource == None the generator output must
    // be byte-identical to the version before timbre layers. No xfin/xfout opcodes,
    // no _t<value> filenames.
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Piano";

    const auto sfz = SfzExporter::generateSfzText (s);
    REQUIRE_FALSE (sfz.contains ("xfin"));
    REQUIRE_FALSE (sfz.contains ("xfout"));
    REQUIRE_FALSE (sfz.contains ("_t0.wav"));
    REQUIRE (sfz.contains ("sample=Piano_C3_v100_rr1.wav"));
}

TEST_CASE ("SFZ generator with layers multiplies region count: layers x notes x vel x rr",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::interval (48, 60, 3);  // 5 notes
    s.velocities     = { 50, 100 };                                     // 2 velocities
    s.roundRobins    = 2;                                               // 2 RR
    s.instrumentName = "Hybrid";
    s.layerSource    = SamplingSession::LayerSource::Cc;
    s.layerCcNumber  = 74;
    s.layerValues    = { 0, 64, 127 };                                  // 3 layers

    const auto sfz = SfzExporter::generateSfzText (s);
    REQUIRE (countOccurrences (sfz, "<region>") == 5 * 2 * 2 * 3);
    REQUIRE (countOccurrences (sfz, "<group>")  == 2);  // groups still split by velocity only
}

TEST_CASE ("SFZ generator omits loop opcodes when hasLoop=false", "[SfzExporter]")
{
    SamplingSession s;
    s.notes        = samplemachine::NoteRange::range (60, 60);
    s.velocities   = { 100 };
    s.roundRobins  = 1;
    s.instrumentName = "Pad";

    SfzExporter::LoopInfoByFilename loopInfo;
    samplemachine::LoopPoints lp;
    lp.hasLoop = false;  // decaying / no loop
    loopInfo["Pad_C3_v100_rr1.wav"] = lp;

    const auto sfz = SfzExporter::generateSfzText (s, loopInfo);

    REQUIRE_FALSE (sfz.contains ("loop_mode=loop_continuous"));
    REQUIRE_FALSE (sfz.contains ("loop_start="));
    REQUIRE_FALSE (sfz.contains ("loop_end="));
}

// ---- Velocity response ---------------------------------------------------------

TEST_CASE ("SFZ generator omits amp_velcurve for Linear response", "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Piano";
    s.velocityResponse = SamplingSession::VelocityResponse::Linear;

    const auto sfz = SfzExporter::generateSfzText (s);
    REQUIRE_FALSE (sfz.contains ("amp_velcurve_"));
}

TEST_CASE ("SFZ generator emits amp_velcurve table for non-Linear response", "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "Piano";

    for (auto curve : { SamplingSession::VelocityResponse::Log1,
                        SamplingSession::VelocityResponse::Log2,
                        SamplingSession::VelocityResponse::Log3,
                        SamplingSession::VelocityResponse::Exp1,
                        SamplingSession::VelocityResponse::Exp2,
                        SamplingSession::VelocityResponse::Exp3 })
    {
        s.velocityResponse = curve;
        const auto sfz = SfzExporter::generateSfzText (s);

        // 9 anchor points: 0,16,32,48,64,80,96,112,127.
        REQUIRE (sfz.contains ("amp_velcurve_0="));
        REQUIRE (sfz.contains ("amp_velcurve_64="));
        REQUIRE (sfz.contains ("amp_velcurve_127="));
        REQUIRE (countOccurrences (sfz, "amp_velcurve_") == 9);
    }
}

TEST_CASE ("amp_velcurve depth ordering matches Logic's Log1<Log2<Log3 / Exp1<Exp2<Exp3",
           "[SfzExporter]")
{
    // At v=64 (mid-velocity), all Log curves lift the amplitude above the
    // Linear midpoint (~0.504); Log3 lifts it most. All Exp curves push it
    // below; Exp3 pushes it the most.
    auto extractMidpoint = [] (SamplingSession::VelocityResponse curve) -> float
    {
        SamplingSession s;
        s.notes          = samplemachine::NoteRange::range (60, 60);
        s.velocities     = { 100 };
        s.roundRobins    = 1;
        s.instrumentName = "P";
        s.velocityResponse = curve;
        const auto sfz = SfzExporter::generateSfzText (s);
        const int idx = sfz.indexOf ("amp_velcurve_64=");
        if (idx < 0) return -1.0f;
        return sfz.substring (idx + 16, sfz.indexOf (idx, "\n")).getFloatValue();
    };

    const auto log1 = extractMidpoint (SamplingSession::VelocityResponse::Log1);
    const auto log2 = extractMidpoint (SamplingSession::VelocityResponse::Log2);
    const auto log3 = extractMidpoint (SamplingSession::VelocityResponse::Log3);
    const auto exp1 = extractMidpoint (SamplingSession::VelocityResponse::Exp1);
    const auto exp2 = extractMidpoint (SamplingSession::VelocityResponse::Exp2);
    const auto exp3 = extractMidpoint (SamplingSession::VelocityResponse::Exp3);

    // Log family: above the Linear midpoint, monotonically more concave.
    REQUIRE (log1 > 0.5f);
    REQUIRE (log2 > log1);
    REQUIRE (log3 > log2);

    // Exp family: below the Linear midpoint, monotonically more convex.
    REQUIRE (exp1 < 0.5f);
    REQUIRE (exp2 < exp1);
    REQUIRE (exp3 < exp2);
}

TEST_CASE ("LoopMode::None emits no loop opcodes via exportToSfz", "[SfzExporter]")
{
    auto tempRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("SfiziosoAutosamplerTests_SfzExporter_M2_None");
    tempRoot.deleteRecursively();
    tempRoot.createDirectory();

    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.outputFolder   = tempRoot;
    s.instrumentName = "P";
    s.loopMode       = SamplingSession::LoopMode::None;

    const auto result = SfzExporter::exportToSfz (s);
    REQUIRE (result.success);

    const auto contents = result.sfzFile.loadFileAsString();
    REQUIRE_FALSE (contents.contains ("loop_mode=loop_continuous"));
    REQUIRE_FALSE (contents.contains ("loop_start="));

    tempRoot.deleteRecursively();
}

TEST_CASE ("LoopMode::Search runs the analyzer inside the configured search window",
           "[SfzExporter]")
{
    // Strict-Logic-parity semantics: loopSearchStart/EndPercent constrain
    // SustainLoopFinder's search region — they are NOT literal loop_start /
    // loop_end opcodes. The exporter passes them through to the analyzer via
    // the existing attackEndSamples / sustainEndSec parameters.
    auto tempRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("SfiziosoAutosamplerTests_SfzExporter_Search");
    tempRoot.deleteRecursively();
    tempRoot.createDirectory();

    SamplingSession s;
    s.notes                    = samplemachine::NoteRange::range (60, 60);
    s.velocities               = { 100 };
    s.roundRobins              = 1;
    s.outputFolder             = tempRoot;
    s.instrumentName           = "P";
    s.loopMode                 = SamplingSession::LoopMode::Search;
    s.loopSearchStartPercent   = 25;
    s.loopSearchEndPercent     = 75;

    // Synthesize a 1-second 48 kHz steady-tone mono WAV so SustainLoopFinder
    // can find a loop. Steady amplitude + integer-cycle sine is the easiest
    // analyzable waveform.
    const auto folder = tempRoot.getChildFile ("P");
    folder.createDirectory();
    const auto wav = folder.getChildFile ("P_C3_v100_rr1.wav");

    constexpr int   sampleRate = 48000;
    constexpr int   numFrames  = 48000;
    juce::AudioBuffer<float> buf (1, numFrames);
    auto* w = buf.getWritePointer (0);
    constexpr double freq = 440.0;
    for (int i = 0; i < numFrames; ++i)
        w[i] = 0.5f * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi * freq * i / sampleRate));

    juce::WavAudioFormat fmt;
    {
        std::unique_ptr<juce::FileOutputStream> os (wav.createOutputStream());
        REQUIRE (os != nullptr);
        std::unique_ptr<juce::AudioFormatWriter> writer (
            fmt.createWriterFor (os.get(), sampleRate, 1, 16, {}, 0));
        REQUIRE (writer != nullptr);
        os.release();
        REQUIRE (writer->writeFromAudioSampleBuffer (buf, 0, numFrames));
    }

    const auto result = SfzExporter::exportToSfz (s);
    REQUIRE (result.success);

    const auto contents = result.sfzFile.loadFileAsString();
    REQUIRE (contents.contains ("loop_mode=loop_continuous"));
    REQUIRE_FALSE (contents.contains ("loop_crossfade=")); // plain Search omits crossfade

    // The actual loop_start / loop_end positions depend on the analyzer; we
    // just assert the analyzer found *some* loop and the bounds make sense.
    REQUIRE (contents.contains ("loop_start="));
    REQUIRE (contents.contains ("loop_end="));

    tempRoot.deleteRecursively();
}

TEST_CASE ("SearchXFade exportToSfz emits a baked loop with no loop_crossfade",
           "[SfzExporter]")
{
    auto tempRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("SfiziosoAutosamplerTests_SfzExporter_SearchXFade");
    tempRoot.deleteRecursively();
    tempRoot.createDirectory();

    SamplingSession s;
    s.notes                    = samplemachine::NoteRange::range (60, 60);
    s.velocities               = { 100 };
    s.roundRobins              = 1;
    s.outputFolder             = tempRoot;
    s.instrumentName           = "P";
    s.loopMode                 = SamplingSession::LoopMode::SearchXFade;

    const auto folder = tempRoot.getChildFile ("P");
    folder.createDirectory();
    const auto wav = folder.getChildFile ("P_C3_v100_rr1.wav");

    constexpr int   sampleRate = 48000;
    constexpr int   numFrames  = 48000;
    juce::AudioBuffer<float> buf (1, numFrames);
    auto* w = buf.getWritePointer (0);
    for (int i = 0; i < numFrames; ++i)
        w[i] = 0.5f * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / sampleRate));

    juce::WavAudioFormat fmt;
    {
        std::unique_ptr<juce::FileOutputStream> os (wav.createOutputStream());
        REQUIRE (os != nullptr);
        std::unique_ptr<juce::AudioFormatWriter> writer (
            fmt.createWriterFor (os.get(), sampleRate, 1, 16, {}, 0));
        REQUIRE (writer != nullptr);
        os.release();
        REQUIRE (writer->writeFromAudioSampleBuffer (buf, 0, numFrames));
    }

    const auto result = SfzExporter::exportToSfz (s);
    REQUIRE (result.success);

    const auto contents = result.sfzFile.loadFileAsString();
    REQUIRE (contents.contains ("loop_mode=loop_continuous"));
    // The crossfade is baked into the WAV at export, so the SFZ carries
    // a plain seamless loop — no runtime loop_crossfade opcode.
    REQUIRE_FALSE (contents.contains ("loop_crossfade="));

    tempRoot.deleteRecursively();
}

TEST_CASE ("oneShot=true emits loop_mode=one_shot per region and skips loop opcodes",
           "[SfzExporter]")
{
    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.instrumentName = "P";
    s.oneShot        = true;

    SfzExporter::LoopInfoByFilename loopInfo;
    // Even when a hasLoop entry is supplied, oneShot must override and skip it.
    samplemachine::LoopPoints lp; lp.hasLoop = true; lp.loopStart = 1000; lp.loopEnd = 2000;
    loopInfo[makeSampleFilename ("P", 60, 100, 1, std::nullopt)] = lp;

    const auto sfz = SfzExporter::generateSfzText (s, loopInfo);

    REQUIRE (sfz.contains ("loop_mode=one_shot"));
    REQUIRE_FALSE (sfz.contains ("loop_mode=loop_continuous"));
    REQUIRE_FALSE (sfz.contains ("loop_start="));
    REQUIRE_FALSE (sfz.contains ("loop_end="));
    REQUIRE_FALSE (sfz.contains ("loop_crossfade="));
}

TEST_CASE ("oneShot=true via exportToSfz writes loop_mode=one_shot and skips analysis",
           "[SfzExporter]")
{
    auto tempRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("SfiziosoAutosamplerTests_SfzExporter_M3_OneShot");
    tempRoot.deleteRecursively();
    tempRoot.createDirectory();

    SamplingSession s;
    s.notes          = samplemachine::NoteRange::range (60, 60);
    s.velocities     = { 100 };
    s.roundRobins    = 1;
    s.outputFolder   = tempRoot;
    s.instrumentName = "P";
    s.oneShot        = true;
    // Even with loopMode=SearchXFade, oneShot must win and emit one_shot only.
    s.loopMode                 = SamplingSession::LoopMode::SearchXFade;
    s.loopSearchStartPercent   = 25;
    s.loopSearchEndPercent     = 75;

    const auto result = SfzExporter::exportToSfz (s);
    REQUIRE (result.success);

    const auto contents = result.sfzFile.loadFileAsString();
    REQUIRE (contents.contains ("loop_mode=one_shot"));
    REQUIRE_FALSE (contents.contains ("loop_mode=loop_continuous"));
    REQUIRE_FALSE (contents.contains ("loop_start="));
    REQUIRE_FALSE (contents.contains ("loop_end="));
    REQUIRE_FALSE (contents.contains ("loop_crossfade="));

    tempRoot.deleteRecursively();
}

// Manual loop -----------------------------------------------------------------
//
// The Loop & Release editor lets the operator place the sustain loop by hand.
// SamplingSession::manualLoopStartFrac/EndFrac (0..1 of the WAV length)
// override the search-window analyzer and emit those loop points directly.

TEST_CASE ("Manual loop fracs override the analyzer with exact loop points",
           "[SfzExporter]")
{
    auto tempRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("SfiziosoAutosamplerTests_SfzExporter_ManualLoop");
    tempRoot.deleteRecursively();
    tempRoot.createDirectory();

    const auto wav = tempRoot.getChildFile ("manual_loop.wav");
    constexpr int sampleRate = 48000;
    constexpr int numFrames  = 48000;
    juce::AudioBuffer<float> buf (1, numFrames);
    auto* w = buf.getWritePointer (0);
    for (int i = 0; i < numFrames; ++i)
        w[i] = 0.5f * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / sampleRate));

    juce::WavAudioFormat fmt;
    {
        std::unique_ptr<juce::FileOutputStream> os (wav.createOutputStream());
        REQUIRE (os != nullptr);
        std::unique_ptr<juce::AudioFormatWriter> writer (
            fmt.createWriterFor (os.get(), sampleRate, 1, 16, {}, 0));
        REQUIRE (writer != nullptr);
        os.release();
        REQUIRE (writer->writeFromAudioSampleBuffer (buf, 0, numFrames));
    }

    SamplingSession s;
    s.notes               = samplemachine::NoteRange::range (60, 60);
    s.velocities          = { 100 };
    s.roundRobins         = 1;
    s.instrumentName      = "Loop";
    s.loopMode            = SamplingSession::LoopMode::Search;
    s.manualLoopStartFrac = 0.25;   // 0.25 * 48000 = 12000
    s.manualLoopEndFrac   = 0.75;   // 0.75 * 48000 = 36000

    const auto audition = SfzExporter::buildAuditionSfzText (s, wav, 60, 100, std::nullopt);
    REQUIRE (audition.contains ("loop_mode=loop_continuous"));
    // Loop_start stays exactly on the operator's handle (0.25 * 48000)…
    REQUIRE (audition.contains ("loop_start=12000"));
    // …and loop_end snaps within the ±25 ms radius to the nearest seamless point
    // (here ~36000; the exact sample may shift a hair for phase alignment).
    const int idx = audition.indexOf ("loop_end=");
    REQUIRE (idx >= 0);
    const int loopEnd = audition.substring (idx + 9).getIntValue();
    REQUIRE (std::abs (loopEnd - 36000) <= static_cast<int> (0.025 * sampleRate));

    tempRoot.deleteRecursively();
}
