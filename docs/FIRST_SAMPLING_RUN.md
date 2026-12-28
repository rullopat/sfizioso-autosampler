# First Sampling Run

A minimal end-to-end checklist for the **first time you sample a new synth** (hardware or VI). The goal is to prove the routing + recording + playback pipeline with the smallest possible session — *not* to produce a finished sample pack.

Once the pipeline is proven for one note, scale up to multi-velocity, multi-RR, full note-range, looping, and per-category presets (Lead / Pad / Bass / Keys / etc.) in follow-up sessions.

**Time budget:** ~45 min. If it stretches past 90 min, stop and write down what blocked you.

**Applies to:** any synth you want to sample — analog mono, hardware polysynth, modular voice, AU/VST3 virtual instrument. The same flow works for all of them; pick **Hardware** or **HostedPlugin** sub-mode below.

---

## Pre-flight

- [ ] **Quit every other DAW and audio app.** Logic, Ableton, Bitwig, Reaper — anything holding CoreAudio. Contention silently breaks the recording (the autosampler runs its own `AudioDeviceManager`, and macOS will not arbitrate cleanly with another DAW). On macOS, confirm via Activity Monitor.
- [ ] Headphones on. You want to *hear* the driven notes during the run so failures are obvious immediately.
- [ ] Empty scratch folder ready, e.g. `~/Desktop/<synth>-first-run/`. Do **not** sample directly into a final destination (a library folder, for example) — sample to scratch first, audition, then integrate.
- [ ] On the synth: select a patch with **no built-in modulation** — no LFO sweep, no arpeggiator, no per-note random pitch. Modulation makes loop-point analysis worse and adds variables you don't want on a first run.
- [ ] Decide your sub-mode:
  - **Hardware** — synth is an external box (analog mono, hardware polysynth, Eurorack voice, etc.). MIDI out from interface, audio in from interface.
  - **HostedPlugin** — synth is an AU/VST3. The autosampler loads it directly and mirrors audio to the device output. Strongly preferred over DAW-MIDI-routing tricks for VIs.

### Hardware-specific pre-flight

- [ ] Synth powered on, audio out → interface inputs, MIDI in → interface MIDI port.
- [ ] Confirm the synth is on the MIDI channel you'll have the autosampler send on (currently always channel 1).
- [ ] Set sensible monitoring gain so the loudest note doesn't clip.

### HostedPlugin-specific pre-flight

- [ ] AU/VST3 installed and validates on its own (e.g. `auval -v aumu <code> <mfr>` for AU instruments). The autosampler can't host a plugin that won't load standalone.
- [ ] You know the plugin's preset/patch name, and the patch is selectable inside the plugin's own UI once loaded.
- [ ] For strict hosts (Serum 2 et al.): see AGENTS.md → "Why HostedPlugin sub-mode exists". If the plugin shows "DAW suspended processing" or refuses to render, that's a known interaction with other running DAWs — close them. Do not start chasing the bug in the autosampler source.

## The smallest possible session

Open the autosampler standalone:
`build/SfiziosoAutosampler_artefacts/Debug/Standalone/Sfizioso Autosampler.app`
(or your release build path).

- [ ] **Sub-mode:** Hardware or HostedPlugin (from pre-flight).
- [ ] **MIDI / audio routing** (Hardware) — MIDI out to synth, audio in from synth.
  **Plugin load** (HostedPlugin) — load the AU/VST3, select the patch you want to sample.
- [ ] **Note range:** spread across the keyboard, low coverage. A 4-note grid is plenty for a first run:
  - Range C2 to C5, **step = 12 semitones** → samples C2, C3, C4, C5.
  - Or pick any 3–5 notes that span the synth's musical range.
- [ ] **Velocities:** **one** layer at `100`. Do not multi-velocity on the first run.
- [ ] **Round-robins:** `1`.
- [ ] **Sustain length:** 2.0 s (enough to capture attack + steady state, short enough to keep the session tiny).
- [ ] **Release tail:** 1.5 s (captures the synth's natural release after note-off).
- [ ] **Inter-cell gap:** 0.5 s (let the synth fully settle between notes).
- [ ] **Length mode:** **FixedTime**. Skip DbThreshold on the first run — fewer variables.
- [ ] **Instrument name:** `<Synth>_<Category>_v1`, e.g. `Juno6_Lead_v1`, `Surge_Pad_v1`.
- [ ] **Output folder:** the scratch folder from pre-flight.
- [ ] **Press Start.**
- [ ] **Watch the first cell.** You should hear the first note play, then a release tail, then the next note. If the first note is silent → **stop immediately and fix routing**. Do not let the session run to completion on bad input.

Total recording time for a 4-note × 1-vel × 1-RR session with 2.0 s sustain + 1.5 s release + 0.5 s gap is roughly 16 s of audio plus a few seconds of autosampler overhead.

## Audition the output

- [ ] Inspect the scratch folder. Expect: N × WAV files (one per cell, named `{Instrument}_{NoteName}{Octave}_v{Velocity}_rr{RR}.wav`) + 1 × SFZ file.
- [ ] QuickLook / open each WAV. Listen. Confirm:
  - It is the synth, not silence.
  - It is the **right note** (no MIDI-channel mismatch, no octave-transpose surprise).
  - It is not clipped.
  - The release tail is present and clean (no premature truncation).
- [ ] Open the generated SFZ in a text editor. Skim it — one region per cell, `sample=` pointing at the WAV filenames, `pitch_keycenter` / `lokey` / `hikey` set sensibly.

## Play it back

- [ ] Open a DAW (now safe — the autosampler is done capturing).
- [ ] Load the **Sfizioso Player** AU or VST3 on an instrument track.
- [ ] Open the generated SFZ from the scratch folder in the player.
- [ ] Verify the metadata strip shows non-zero region count + preloaded sample count.
- [ ] Play the sampled notes from a MIDI keyboard → should sound like the synth.
- [ ] Play in-between notes (a third up from each sampled root) → still sounds like the synth, pitched. Confirms `pitch_keycenter` and key-range mapping are correct.

## Stop condition

✅ A real sample of the synth audibly plays back through the Sfizioso Player in a DAW. The SFZ is well-formed, the WAVs are clean, and unsampled notes interpolate sensibly.

**Stop here.** Do not in the same session:
- expand to multi-velocity
- expand to full chromatic / semitone-step note range
- enable round-robins
- start tuning loop points or envelopes
- begin sampling a different category (Lead → Pad → Bass)

Each of those is its own session. Pipeline-prove first, then iterate.

## Failure modes

- **No audio on first note (Hardware).** Audio input routing — wrong interface input selected, gain too low, cable issue. Stop the session and fix before retrying.
- **No audio on first note (HostedPlugin).** Plugin didn't initialise — wrong patch loaded, plugin requires a license that isn't active, plugin's own audio output disabled. Open the hosted plugin's UI from the autosampler and verify it makes sound when you click its on-screen keyboard.
- **All WAVs silent.** MIDI not reaching the synth (Hardware: MIDI cable / channel mismatch; HostedPlugin: plugin not actually receiving the note events — verify the autosampler's MIDI activity indicator).
- **Audio garbled / dropouts.** CoreAudio contention. Confirm no other DAW is running. Try changing the sample rate (48 k ↔ 44.1 k) in the autosampler's audio settings.
- **Wrong note pitch on playback.** `pitch_keycenter` in the generated SFZ doesn't match what the synth actually played. Most often: synth was transposed at the patch level (octave up/down switch on hardware, master tuning in a VI). Reset the synth's transpose to zero and re-sample.
- **HostedPlugin "DAW suspended" or won't render.** Another DAW is competing for CoreAudio priority. Close it. Do not start debugging the autosampler — this is a documented OS-level interaction.
