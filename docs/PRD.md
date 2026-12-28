# Sfizioso Autosampler — Product Requirements Document

**Status:** describes v0.1.0 and the ideas that may follow it.

---

## 1. Overview

Sfizioso Autosampler samples hardware synthesizers and virtual instruments automatically. It captures synth audio through a programmed sequence of notes and exports the result as an SFZ instrument.

It is a standalone application with two modes: **Hardware** (drives an external synth over MIDI and records it through the user's interface) and **Hosted plugin** (loads a VST3/AU instrument inside the app and drives it directly, with no DAW).

It builds on two open projects: the `sfizioso` SFZ engine, and the shared libraries from `sfizioso-player`. The finished instruments can be played in Sfizioso Player or another SFZ player.

## 2. Goals

- Reduce a multi-hour manual sampling job to a single-click batch operation.
- Produce SFZ output that loads correctly in Serum 2, Sforzando, sfizz, and Decent Sampler with zero post-editing required.
- Match or beat the workflow ergonomics of existing tools (SampleRobot, Logic Pro's Auto Sampler).
- Be approachable: a new user can record their first instrument in under 5 minutes from app launch.

## 3. Non-goals (initial release)

- Sample editing (trimming, normalization, cross-fading) beyond what's needed to render a playable SFZ.
- Format export beyond SFZ (no Kontakt `.nki`, no EXS24, no Decent Sampler XML in v1).
- Sampling acoustic instruments via microphone (no per-note pitch detection or auto-tuning).
- Recording multiple hardware synths in one run.
- Cloud sync, sample-pack management, or library browsing.

## 4. Users & personas

- **Synth-collecting producer**: owns several hardware synths, wants playable virtual versions for sketching on the go. Cares about speed and SFZ correctness.
- **Sound designer**: builds sample libraries. Cares about velocity layers, round-robins, and consistent recording quality.
- **Hobbyist**: wants to capture their one synth's presets. Cares about the workflow being friendly and the output working in their existing sampler.

## 5. User stories

1. As a producer, I plug my synth into my interface, pick the MIDI port and audio input in the autosampler standalone, choose a note range, and click "Sample" — the standalone cycles through the notes, records each, and writes a folder containing WAVs + an `.sfz` file.
2. As a sound designer, I configure 4 velocity layers (32, 64, 96, 127) over a 3-octave range and have the autosampler render the full matrix overnight.
3. As a hobbyist, I want the recording length per note auto-detected so I don't have to think about it for pads vs. plucks.
4. As a producer who also uses software synths, I sample a virtual instrument by switching the standalone into Hosted-plugin sub-mode, picking the VI's `.component` / `.vst3`, and clicking Sample — the standalone drives the VI internally with no DAW, virtual MIDI driver, or audio routing required.
5. As a producer who's just finished an autosampling run, I load Sfizioso Player on a software-instrument track in my DAW, point it at the SFZ file the autosampler just wrote, and play the sampled instrument inside the project — the SFZ path persists in the project file so reopening the project reattaches the same instrument.

## 6. Functional requirements

### 6.1 MIDI output

- **F-MIDI-1**: Enumerate all available MIDI output destinations (USB MIDI, DIN MIDI via interfaces) in the autosampler standalone Hardware sub-mode. Hosted-plugin sub-mode bypasses external MIDI entirely.
- **F-MIDI-2**: Send Note On / Note Off messages with configurable velocity (1–127).
- **F-MIDI-3**: Configurable note set:
  - "All keys" (default range matches Logic Pro Auto Sampler).
  - Custom start / end note.
  - Interval / step (every Nth semitone — e.g., every 3 → minor thirds).
  - Explicit list of notes (advanced).
- **F-MIDI-4** *(not implemented yet)*: Configurable MIDI channel (1–16). Capture currently always uses channel 1.
- **F-MIDI-5**: Configurable sustain duration (note-on hold) and release tail (post-note-off recording duration), independent.
- **F-MIDI-8** *(future)*: Send Pitch Bend / RPN as part of the per-note program.

### 6.2 Audio input & recording

- **F-AUDIO-1**: Enumerate available audio input devices and channel pairs — *standalone only*.
- **F-AUDIO-2**: Mono or stereo capture, with explicit channel selection (e.g., inputs 3+4 of a Scarlett 18i20).
- **F-AUDIO-3**: Configurable sample rate (44.1, 48, 88.2, 96, 192 kHz) and bit depth (16, 24, 32-float WAV).
- **F-AUDIO-4**: Per-note WAV file written to a user-chosen output folder.
- **F-AUDIO-5**: File naming convention: `{Instrument}_{NoteName}{Octave}_v{Velocity}_rr{RR}.wav` (e.g., `Juno60_C3_v100_rr1.wav`).
- **F-AUDIO-6**: Live input level meter visible during sampling; clip indicator latches until reset.

### 6.3 Sampling controller

- **F-SAMP-1**: Iterate the configured note set × velocity layers × round-robins (RR ≥ 1, user-configurable).
- **F-SAMP-2**: For each cell, run this sequence:
  1. Optional pre-roll silence (interface settle time).
  2. Start audio recording.
  3. Send Note On (timestamped).
  4. Hold for `sustainSeconds`.
  5. Send Note Off (timestamped).
  6. Continue recording for `releaseSeconds` *or* until auto-detected silence.
  7. Stop recording, finalize WAV.
- **F-SAMP-3**: Per-cell recording length is user-selectable per session, with two modes:
  - **Fixed time**: continue recording for `releaseSeconds` after Note Off.
  - **dB threshold**: continue recording until peak amplitude over a 100 ms window stays below `silenceThresholdDb` (default −60 dBFS) for at least `minTailSeconds` (default 1.0 s).
- **F-SAMP-4**: Pause / resume / cancel during a batch. Cancellation must leave already-written files intact and emit a partial SFZ if requested.
- **F-SAMP-5**: On audio dropout or device disconnection, abort the batch with a clear error and a list of completed cells.
- **F-SAMP-6**: Configurable inter-cell gap to allow the synth's voice to fully decay before the next note (prevents bleed for legato/long-release patches).

### 6.4 SFZ export

- **F-SFZ-1**: After a successful (or partial) batch, write a `.sfz` file in the output folder, referencing all WAVs by relative path.
- **F-SFZ-2**: Generate `<region>` blocks with `lokey`, `hikey`, `pitch_keycenter`, `lovel`, `hivel`, `sample`, `tune` (default 0).
- **F-SFZ-3**: Group regions into `<group>` blocks per velocity layer.
- **F-SFZ-4**: For sparse coverage (e.g., sampled every 3rd note), the SFZ pitch-shifts between recorded keys (set `lokey`/`hikey` to span midpoints between recorded `pitch_keycenter` values).
- **F-SFZ-5**: Output verified loadable in Sforzando, sfizz, Serum 2, Decent Sampler.
- **F-SFZ-6**: Optional preamble comments listing source synth, preset name, sample rate, capture date.
- **F-SFZ-7**: For sustained samples, auto-detect a clean sustain loop (zero-crossing-snapped, amplitude-matched) and emit `loop_mode=loop_continuous`, `loop_start` and `loop_end`, with any crossfade baked into the sample. Skip when the captured sustain is decaying. Per-batch toggle (default ON).

### 6.5 UI

- **F-UI-1**: Single fixed-size page (no tabs, no scroll), modeled on Logic Auto Sampler. Top: title + identity (Instrument / Patch). Middle: full-width range keyboard above three columns — SOURCE + TEST | matrix dimensions + TIMBRE LAYERS | timing + voicing. Bottom: OUTPUT FOLDER + level meter + Sample button + progress.
- **F-UI-2**: Visual note-range picker (mini piano keyboard with selectable extents and step interval).
- **F-UI-3**: Velocity layer editor (add/remove layers; each layer is a velocity value).
- **F-UI-4**: Numeric inputs for sustain / release / auto-detect threshold / inter-cell gap.
- **F-UI-5**: Output folder picker + instrument name field.
- **F-UI-6**: Big "Sample" button; while running, show progress (current note, time elapsed, ETA) and a thumbnail of the most recently captured waveform.
- **F-UI-7**: Settings persist between sessions.

### 6.6 Autosampler standalone behavior

- **F-AS-1**: Standalone owns MIDI output and audio input device selection. It supports two sub-modes: **Hardware** (talks to a connected MIDI device + audio interface input) and **Hosted plugin** (loads an AU/VST3 instrument inside the standalone via `juce::AudioPluginFormatManager` and drives it directly, removing the DAW from the loop for VI sampling).
- **F-AS-2**: Settings persist between sessions via a user-level `juce::PropertiesFile`.

## 7. Possible future features

- Configurable MIDI capture channel.
- Tuning correction per sample, for synths that drift.
- Per-sample loop and release editing after a batch.
- Trim and fade after recording.
- Flat-sustain capture for sounds that decay while held.
- A choice between the recorded release tail and an envelope release.
- Pitch Bend, NRPN and SysEx sequences.
- More export formats, such as Decent Sampler.
- Recommended settings for well-known synths.
- Signed installers, and Windows and Linux support.

## 8. Non-functional requirements

- **Platform**: macOS 12+. Windows and Linux are goals, not supported platforms.
- **Latency**: MIDI-to-recording timing accuracy < 5 ms relative to expected note start (after compensating for measured interface round-trip latency).
- **Reliability**: a 12-hour overnight sampling run must complete without crash or memory leak.
- **Performance**: idle CPU < 5%; during sampling < 20% on a modern Mac.
- **Footprint**: install size < 50 MB; per-instrument output is dominated by user's WAVs.
- **Accessibility** *(post-v1)*: full keyboard navigation; high-contrast mode.

## 9. Success criteria

- Time from launch to first usable SFZ for a new user with synth wired up: **< 5 min**.
- Generated SFZ loads cleanly in **Serum 2 and Sforzando** with zero edits.
- A 60-note × 4-velocity-layer batch (240 samples) completes unattended.

## 10. Decisions

- **License**: the source code is MIT. JUCE is used under the AGPLv3, which applies to distributed builds.
- **Standalone only**: the autosampler is not a DAW plugin. Host MIDI and audio routing proved too inconsistent.
- **Recording length**: user-selectable, fixed time or dB threshold (F-SAMP-3).
- **Default note range**: matches Logic Pro Auto Sampler (F-MIDI-3).
- **No CC or Program Change automation**: both were built and removed, because they saw little use for the complexity they added.
