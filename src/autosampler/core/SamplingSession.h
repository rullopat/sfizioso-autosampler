#pragma once

#include "core/NoteRange.h"
#include <juce_core/juce_core.h>

#include <optional>
#include <vector>

namespace samplemachine
{

struct SamplingSession
{
    enum class LengthMode
    {
        FixedTime,
        DbThreshold
    };

    // Per-batch capture file format. WAV (default) preserves
    // existing behaviour; FLAC writes ~50% smaller files using the same
    // RT-safe ThreadedWriter path. The choice flows from the SAMPLING
    // form's combobox into here once at batch start, then drives the
    // recorder's writer instantiation, the sample filename extension
    // emitted by makeSampleFilename, and the SFZ `sample=` references.
    enum class OutputFormat
    {
        Wav,
        Flac
    };

    OutputFormat outputFormat = OutputFormat::Wav;

    enum class BundleFormat
    {
        Folder,
        SfzBundle
    };

    BundleFormat bundleFormat = BundleFormat::Folder;

    // Per-batch capture bit depth. 24 is the legacy default. 16/24
    // map directly to the WAV/FLAC writer's bitsPerSample; 32 means 32-bit
    // float WAV (FLAC always rounds to 24).
    int captureBitDepth = 24;

    NoteRange notes { NoteRange::range (60, 72) };
    std::vector<int> velocities { 100 };
    int roundRobins = 1;
    int channel = 1;

    int sustainMs = 1000;

    // Post-Note-Off recording window. Logic Pro Auto Sampler doesn't expose
    // this — it just uses a fixed tail. An earlier cleanup dropped the operator-facing
    // slider for parity with Logic; the field remains as an internal default
    // that drives SamplingController's timing and CaptureAnalyzer's release
    // phase.
    int releaseMs = 1500;

    // Amp-envelope (ampeg_*) opcodes written into the SFZ <global>
    // block. The visual envelope editor is the operator-facing UI
    // that populates these; the fields exist here so the exporter and unit
    // tests have a model to drive without the WebView.
    //
    // CAVEAT (the reason FullAdsr is opt-in): captured WAVs already bake in the
    // source synth's natural amp envelope. ReleaseOnly only shapes the tail
    // after note-off and is safe on any capture. FullAdsr additionally emits
    // attack/decay/sustain, which MULTIPLY a second envelope on top of the
    // recording (the double-envelope problem) and are only correct when the
    // source was sampled flat. Default is ReleaseOnly so this never happens
    // unasked.
    enum class SfzEnvelopeMode
    {
        ReleaseOnly,   // emit only ampeg_release (default; historical behaviour when unset)
        FullAdsr       // additionally emit ampeg_attack / ampeg_decay / ampeg_sustain
    };

    // Per-phase overrides. nullopt == "unset": ReleaseOnly keeps the historical
    // fixed ampeg_release=10.0 when releaseMs is unset; FullAdsr falls back to
    // neutral defaults (attack 0, decay 0, sustain 100%). sustainPercent is an
    // SFZ ampeg_sustain percentage (0..100), matching the opcode's units.
    struct EnvelopeOverrides
    {
        std::optional<int> attackMs;        // ampeg_attack  (ms);     FullAdsr only
        std::optional<int> decayMs;         // ampeg_decay   (ms);     FullAdsr only
        std::optional<int> sustainPercent;  // ampeg_sustain (0..100); FullAdsr only
        std::optional<int> releaseMs;       // ampeg_release (ms);     both modes when set
    };

    SfzEnvelopeMode   sfzEnvelopeMode = SfzEnvelopeMode::ReleaseOnly;
    EnvelopeOverrides envelopeOverrides;

    LengthMode lengthMode = LengthMode::FixedTime;

    float silenceThresholdLinear = 0.001f;  // -60 dBFS
    int   minTailMs              = 1000;
    int   silenceTimeoutMs       = 30000;

    int interCellGapMs = 200;

    // Velocity-to-amplitude curve baked into the SFZ at export time. Matches
    // Logic Pro Auto Sampler's seven curves. Linear is the SFZ
    // default and emits no extra opcodes; the others emit a sparse
    // `amp_velcurve_NNN` table at coarse velocity points so the player
    // applies the requested response shape. Log1..Log3 progressively flatten
    // low velocities; Exp1..Exp3 progressively flatten high velocities.
    enum class VelocityResponse
    {
        Linear,    // SFZ default: amp = vel/127
        Log1,      // gentle log: more headroom at low velocities
        Log2,      // medium log
        Log3,      // aggressive log: the most low-velocity expansion
        Exp1,      // gentle exp: more headroom at high velocities
        Exp2,      // medium exp
        Exp3       // aggressive exp: the most high-velocity expansion
    };

    VelocityResponse velocityResponse = VelocityResponse::Linear;

    // Timbre-layer crossfade response. Reuses the VelocityResponse
    // curve families (Linear / Log1-3 / Exp1-3) to redistribute the layer
    // crossfade points across the 0..127 modulation domain. Linear keeps the
    // even (linear) crossfade placement — byte-identical to pre-feature output.
    // Log shifts the blend toward higher modulation values (lower layers persist
    // longer); Exp shifts it toward lower values (upper layers take over sooner).
    VelocityResponse timbreResponse = VelocityResponse::Linear;

    // Sustain-loop mode (strict Logic parity, partial revert). Mirrors
    // Logic Pro Auto Sampler's Auto Loop dropdown:
    //   None         — emit no loop opcodes (player runs to the WAV's end)
    //   Search       — run the loop analyzer; emit loop_continuous + bounds, no crossfade
    //   SearchXFade  — same as Search, plus loop_crossfade=loopCrossfadeSeconds
    // Logic also exposes "Search w/ Rev XFade" and "Penrose Machine"; we
    // don't implement those yet.
    enum class LoopMode
    {
        None,
        Search,
        SearchXFade
    };

    LoopMode loopMode = LoopMode::Search;

    // Search-window bounds expressed as a percentage of each WAV's length
    // (0..100). Passed to SustainLoopFinder so the analyzer only considers
    // the operator-chosen region of the sample. Mirrors Logic's Auto Loop
    // Start (%) / Auto Loop End (%) — these are bounds for the search, not
    // literal loop_start / loop_end opcodes.
    int loopSearchStartPercent = 40;
    int loopSearchEndPercent   = 90;

    // Manual sustain-loop override placed in the Loop & Release editor.
    // When BOTH are set, the exporter emits these loop points directly (each as
    // a fraction 0..1 of that WAV's length) instead of running the search-window
    // analyzer — the operator has positioned the loop by hand; loop_crossfade
    // masks any non-zero-crossing seam. nullopt == Auto (analyzer within the
    // search window). loopMode=None / oneShot still suppress loops entirely.
    std::optional<double> manualLoopStartFrac;
    std::optional<double> manualLoopEndFrac;

    // SFZ `loop_crossfade` opcode value (seconds). Sfizioso Autosampler extra over
    // strict Logic parity: Logic only offers binary with/without via the
    // algorithm dropdown. Hardware-synth tails (long pads, complex decays)
    // benefit from a tunable crossfade, so we keep the seconds-level slider
    // while the LoopMode dropdown still gates whether the opcode is emitted
    // at all (only LoopMode::SearchXFade emits it).
    float loopCrossfadeSeconds = 0.02f;

    // One-shot mode. When true, the SFZ writer emits
    // `loop_mode=one_shot` per region and skips all loop opcodes — the player
    // plays each sample to its end and ignores Note Off. Editor forces
    // loopMode to None and disables the loop controls when this is on.
    bool oneShot = false;

    // Timbre layering: when enabled, the entire matrix is captured
    // multiple times with the chosen modulation source held at a different
    // static value during each pass. The SFZ writer then emits crossfade
    // opcodes between the layers so the player can blend between them under
    // live modulation. Used for synths whose character lives in CC- or
    // pressure-modulated parameters (Moog Messenger filter under aftertouch,
    // for example) — a digital filter on a single static sample can't
    // recreate that quality, but multi-layer crossfades can.
    enum class LayerSource
    {
        None,                 // single capture per cell, no crossfade output (default)
        Cc,                   // hold a CC at each layerValues[i] (CC number = layerCcNumber)
        ChannelAftertouch,    // hold channel aftertouch at each layerValues[i]
        ModWheel              // hold mod wheel (CC1) at each layerValues[i]
    };

    LayerSource layerSource = LayerSource::None;
    int         layerCcNumber = 74;  // only meaningful when layerSource == LayerSource::Cc
    std::vector<int> layerValues;    // 0..127 each, ascending; ignored when layerSource == None

    juce::File   outputFolder;
    juce::String instrumentName { "Instrument" };

    // Patch label for the captured pack. When non-empty, the controller nests
    // output as outputFolder/<instrumentName>/<patchName>/ with WAVs prefixed
    // `<patchName>_…` and the SFZ named `<patchName>.sfz`. When empty, falls
    // back to outputFolder/<instrumentName>/ with WAVs / SFZ named after the
    // instrument (legacy single-batch layout).
    juce::String patchName;

    [[nodiscard]] int layerCount() const noexcept
    {
        return layerSource == LayerSource::None
            ? 1
            : juce::jmax (1, static_cast<int> (layerValues.size()));
    }

    [[nodiscard]] int totalCells() const noexcept
    {
        return static_cast<int> (notes.size() * velocities.size()) * roundRobins * layerCount();
    }

    [[nodiscard]] bool isValid() const noexcept
    {
        if (notes.isEmpty())          return false;
        if (velocities.empty())       return false;
        if (roundRobins < 1)          return false;
        if (sustainMs <= 0)           return false;
        if (lengthMode == LengthMode::FixedTime && releaseMs < 0) return false;
        if (instrumentName.trim().isEmpty()) return false;

        if (layerSource != LayerSource::None)
        {
            if (layerValues.empty()) return false;
            for (int v : layerValues)
                if (v < 0 || v > 127) return false;
            if (layerSource == LayerSource::Cc
                && (layerCcNumber < 0 || layerCcNumber > 127))
                return false;
        }

        // Amp-envelope overrides, when present, must be in range.
        if (envelopeOverrides.attackMs.value_or (0)  < 0) return false;
        if (envelopeOverrides.decayMs.value_or (0)   < 0) return false;
        if (envelopeOverrides.releaseMs.value_or (0) < 0) return false;
        if (const auto sp = envelopeOverrides.sustainPercent; sp && (*sp < 0 || *sp > 100))
            return false;

        return true;
    }
};

} // namespace samplemachine
