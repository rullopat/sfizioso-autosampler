# AGENTS.md

This file provides guidance to coding agents working with code in this repository. Codex reads `AGENTS.md` automatically; other assistants should treat it as the repo's maintainer notes and development contract.

## Project

Sfizioso Autosampler is a standalone app (`SfiziosoAutosampler` target). It drives a hardware synth or a hosted plugin through a programmed note matrix and writes SFZ instruments to disk. It is macOS only today. The source is MIT-licensed.

Git submodules:

- **`external/JUCE`**: JUCE 9.0.7, used under the AGPLv3.
- **`external/sfizioso`**: the SFZ engine, an independent BSD-2-Clause fork of sfizz. Include `<sfizioso.hpp>` and link `sfizioso::sfizioso`. Its internals stay in the `sfz` namespace, and its underlying CMake target is still named `sfizz_static`.
- **`external/sfizioso-player`**: `sfzbundle` (bundle format), `ui-shared` (React UI kit and bridge), `player_core` and `core_prefs`, all BSD-2-Clause. The Sfizioso Player app in that repo is AGPLv3 and is **not** built here. Don't compile or copy files from its `src/player/` directory.

Keep the JUCE and sfizioso pins the same as those of the pinned sfizioso-player release.

Read these before changing behavior:
- [docs/PRD.md](docs/PRD.md): product requirements
- [docs/PLAN.md](docs/PLAN.md): architecture
- [docs/ROUTING.md](docs/ROUTING.md): playing the output in a DAW

Propose changes to these docs before implementing scope changes.

## Build & test

Fetch the submodules first:

```sh
git submodule update --init --recursive
```

Build prerequisites (macOS): `brew install cmake ninja node` (Node 20 or later). Node and npm bundle the React app into the binary.

Configure and build:

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug    # first time / after CMakeLists changes
cmake --build build                                  # incremental build — DO NOT pass --target SfiziosoAutosampler
```

**Build the whole project, not just `--target SfiziosoAutosampler`.** The autosampler's executable (the actual `Sfizioso Autosampler` binary inside the `.app`) is downstream of an intermediate static library target. Building only `--target SfiziosoAutosampler` will rebuild the .o files and relink the static library but **not** relink the .app executable — so source edits silently fail to reach the running app, and the user will keep testing a stale binary. Always run `cmake --build build` (no target) and verify the executable timestamp at `build/SfiziosoAutosampler_artefacts/<config>/Standalone/Sfizioso Autosampler.app/Contents/MacOS/Sfizioso Autosampler` updated **before** asking the user to re-test a fix.

The app is built at `build/SfiziosoAutosampler_artefacts/<config>/Standalone/Sfizioso Autosampler.app`.

Run unit tests (Catch2 via CTest, registered via `catch_discover_tests`). Tests cover the autosampler core and `player_core`. sfizioso has its own test suite, which is not run here:

```sh
ctest --test-dir build --output-on-failure          # all tests
ctest --test-dir build -R NoteRange                 # filter by name regex
build/tests/SfiziosoAutosamplerTests "[some-tag]"         # run the test binary directly with Catch2 args
build/tests/SfiziosoAutosamplerTests --list-tests
```

Tests are gated by `-DSFIZIOSO_AUTOSAMPLER_BUILD_TESTS=ON` (default ON). Test sources are in `tests/core/`; they re-compile the relevant `src/autosampler/core/` and `src/autosampler/io/` files standalone (no JUCE plugin runtime), so adding a new autosampler core file means adding it to **both** the main `CMakeLists.txt` (autosampler target sources) **and** `tests/CMakeLists.txt`.

CI: `.github/workflows/build.yml` builds the full Release project on macOS and runs the tests on every push to `main` and on pull requests.

## Architecture

### Overview

The autosampler is organized around one abstraction: the `SamplingController` is mode-agnostic and drives a `MidiSink` and an `AudioRecorder` ([src/autosampler/io/MidiSink.h](src/autosampler/io/MidiSink.h), [src/autosampler/io/AudioRecorder.h](src/autosampler/io/AudioRecorder.h)). Each interface has multiple implementations and the **active pair is swapped at runtime** depending on which sub-mode the user is in:

| Sub-mode | MidiSink | AudioRecorder |
|----------|----------|---------------|
| Hardware | `StandaloneMidiSink` (juce::MidiOutput) | `StandaloneAudioRecorder` (AudioDeviceManager callback) |
| HostedPlugin | `HostedPluginMidiSink` | `HostedPluginAudioRecorder` (driven by `HostedPluginEngine`) |

`SfiziosoAutosamplerProcessor` ([src/autosampler/PluginProcessor.h](src/autosampler/PluginProcessor.h)) owns both pairs and exposes `getActiveMidiSink()` / `getActiveAudioRecorder()`. The sub-mode toggle lives in the `StandaloneMode` enum and is driven through `setStandaloneMode()` → `ensureActiveCallbackRegistered()`, which registers/unregisters either the StandaloneAudioRecorder or the HostedPluginEngine on the **single shared `juce::AudioDeviceManager`** owned by the processor (do not introduce a second one).

`SfiziosoAutosamplerProcessor` still inherits `juce::AudioProcessor` because it ships under JUCE's Standalone wrapper, but `processBlock` is intentionally an empty no-op — sampling I/O flows through the `standaloneDeviceManager`, not the wrapper's audio callback chain. The Standalone wrapper's audio output is unused (HostedPlugin mode mirrors monitoring through `standaloneDeviceManager`'s output device instead).

### Why HostedPlugin sub-mode exists

DAW plugin-MIDI-output → external-MIDI / VI routing is a mess (Logic in particular requires Environment / IAC bridges). For VI sampling, **standalone Hosted-plugin mode** is the recommended path: it loads the AU/VST3 instrument *inside* Sfizioso Autosampler via `juce::AudioPluginFormatManager`, drives it directly, and mirrors the audio to the device output for monitoring. This sidesteps the entire two-track DAW loop problem.

When working on `HostedPluginEngine`: strict hosts (Serum 2 in particular) refuse to render unless the embedded `AlwaysPlayingHead` returns a comprehensive `PositionInfo` — `isPlaying`, `bpm`, `ppqPosition`, `ppqPositionOfLastBarStart`, `timeSignature`, `frameRate`, `timeInSamples`, `timeInSeconds`, AND `hostTimeNs` (from `juce::Time::getHighResolutionTicks`). Also call `enableAllBuses()` before `prepareToPlay`.

**Gotcha — Serum 2 "DAW suspended processing":** if Serum 2 displays a sticky "DAW suspended processing" warning in its top-left header *and* fails to play notes (its UI even gates clicks), the device's IO proc is not firing: it opens and reports `playing=1` but delivers **zero** audio callbacks, so the autosampler (and thus the hosted Serum) renders nothing and Serum's watchdog flags itself suspended. Diagnostic that settles it fast: count device IO callbacks — `0/s` while a device says it's playing means the IO proc never started. There are two distinct causes, and the **first is the common one — it's our own device setup, not an external app:**

1. **A phantom/virtual INPUT device selected as the autosampler's input (root cause, code-fixed).** HostedPlugin mode renders the synth internally and uses no audio input, but the shared `AudioDeviceManager` was still opening output+input as one duplex device. If the input half is a virtual driver that isn't being serviced (e.g. **"Microsoft Teams Audio"** left selected as input after Teams quit, an idle aggregate), the duplex IO proc never starts → zero callbacks. This was misdiagnosed twice as "a Teams *call* holding the HAL" — the real invariant was simply *the Teams virtual device was the configured input*; quitting the call only changed that device's state enough to let the duplex start. **Fixed in `SfiziosoAutosamplerProcessor::applyDeviceInputForMode()`:** HostedPlugin mode now opens the device OUTPUT-ONLY (input device cleared, `inputChannels` zeroed); Hardware mode restores a real input (it records an external instrument). Called from `setStandaloneMode`. If a user still hits this, check `~/Library/Application Support/Sfizioso Autosampler.settings` → `<DEVICESETUP audioInputDeviceName=...>` and clear it, or pick Input = None in the app's Audio settings.
2. **Another app holding the macOS CoreAudio engine in real time (genuine external contention).** A second RT client — **a DAW (Logic Pro), or a video-call app (Teams/Zoom) during an active call** — can stop CoreAudio serving our device. Fix is workflow-side: close the contending app; if the HAL stays wedged after, `sudo killall coreaudiod` resets it. NB: an *installed-but-idle* virtual audio driver (Rogue Amoeba ACE, Loopback, BlackHole) with no app using it does **not** cause this on its own — but selecting one as our *input* device triggers case 1 above.

### Sampling state machine

`SamplingController` ([src/autosampler/core/SamplingController.h](src/autosampler/core/SamplingController.h)) is a `juce::Timer`-driven state machine over `(noteIdx × velIdx × rrIdx)` cells. Per cell: `Sustain → Release → InterCellGap`. The `SamplingSession` struct ([src/autosampler/core/SamplingSession.h](src/autosampler/core/SamplingSession.h)) is the full session config — note range, velocities, RR count, timing, length mode (FixedTime vs DbThreshold), CC entries, envelope overrides, output folder, instrument name.

### Post-recording analysis

After a batch, finalized WAVs go through:
- `SustainLoopAnalyzer` picks zero-crossing-snapped, amplitude-matched loop points and flags decaying samples so they are not looped. `LoopCrossfadeBaker` bakes the crossfade into the sample, so the SFZ has no `loop_crossfade` opcode.
- `EnvelopeAnalyzer` extracts attack/decay/sustain/release landmarks for the Loop & Release editor.

`SfzExporter::writeAmpEnvelope` writes the amp envelope into the `<global>` block, controlled by `SamplingSession::sfzEnvelopeMode` and `EnvelopeOverrides`. The default, `ReleaseOnly`, writes `ampeg_release=10.0` unless a release is set. `FullAdsr` also writes attack, decay and sustain, but those stack on the envelope already in the recording, so it is only correct for a flat-sampled source. It has no UI.

### State persistence

`SfiziosoAutosamplerProcessor` keeps an APVTS for the SAMPLING form's numeric/choice/bool fields plus a few free-form text properties (instrument name, patch name, output folder, plus the timbre-layer fields) on `apvts.state`. **All ID constants live in the `ParamIds` / `StateProps` namespaces in [src/autosampler/PluginProcessor.h](src/autosampler/PluginProcessor.h)** — keep editor + processor referencing those constants.

## UI: WebView + React

The editor is a **JUCE 9 `WebBrowserComponent` hosting a React + TypeScript app**. DSP stays in C++.

### Architecture

- **The frontend lives at `src/autosampler/ui/`.** Shared components, hooks, the `juceBridge` and the design-token CSS live at `external/sfizioso-player/src/ui-shared/src/` and are imported through the `@shared/*` alias set in `vite.config.ts` and `tsconfig.json`. The shared tree has no `node_modules`, so both files also map `react` and `react-dom` to the local install.
- **Build pipeline**: `npm install && npm run build` runs at CMake build time as a `add_custom_command`; Vite (with `vite-plugin-singlefile`) emits a single bundled `index.html` into `dist/`; CMake zips `dist/` (entries flat — no `dist/` prefix) into a `ui_<target>.zip`; `juce_add_binary_data` embeds the zip; the editor opens it with `juce::ZipFile` and serves files through `WebBrowserComponent::Options::withResourceProvider`.
- **Param relay bridge**: C++ exposes each parameter via a `juce::WebSliderRelay` (or `WebComboBoxRelay`) wired to the WebView via `Options{}.withOptionsFrom(relay)`; a `juce::WebSliderParameterAttachment` binds the relay to APVTS. React reads/writes via the typed `useParam("PARAM_ID")` hook from `ui-shared`, which wraps `window.__JUCE__` event listeners.
- **The parameter ID string must be byte-identical in C++ and TypeScript.** Keep the canonical IDs in the `ParamIds` namespace and import them into the TS side as exported string constants in a single `paramIds.ts` next to the bridge — never re-type literals at call sites.
- **One-shot UI → C++ calls** (choose output folder, start a test capture) use `Options{}.withNativeFunction("name", lambda)` and return a `juce::var` via `NativeFunctionCompletion`. JS side calls them through `callNative<T>("name", ...args)` which returns a `Promise<T>`.
- **Periodic C++ → UI updates** (level meter, capture progress) use a `juce::Timer` on the editor at 15–60 Hz that calls `webView->emitEventIfBrowserIsVisible("eventId", value)`; React subscribes via `window.__JUCE__.backend.addEventListener`. **Never push from the audio thread** — batch on the message-thread timer.

### Critical rules

- **PluginEditor member declaration order: relays → webview → attachments.** C++ destroys in reverse, the WebView holds references to relays via lambdas in `withOptionsFrom`, and attachments reference the WebView. Wrong order = crash on window close. The destruction-order comment in the editor header is non-negotiable.
- **Audio-thread sanctity is unchanged.** WebView traffic happens on the message thread; relays marshal across threads themselves. The audio thread still must not allocate, lock, or block.

### Aesthetic system

The palette comes from the CSS variables in `external/sfizioso-player/src/ui-shared/src/styles/global.css`.

- One accent colour: signal orange (`#ff4d2e`).
- Hairline 1 px strokes for separators.
- Uppercase, widely spaced labels at 9–11 px.

Changes under `external/sfizioso-player/src/ui-shared/src/` trigger a UI rebuild, because the build lists those files as dependencies.

### Dev workflow

Hot-reload UI iteration without rebuilding the app:

```sh
cd src/autosampler/ui && npm run dev   # Vite dev server on http://localhost:5173
```

Then temporarily flip `webView->goToURL(WebBrowserComponent::getResourceProviderRoot())` to `webView->goToURL("http://localhost:5173")` in the editor constructor, rebuild once, open the app. Vite hot-reload now drives the editor. Switch back to the resource provider before committing — the dev-server URL must never ship.

Right-click in the window → "Inspect" opens devtools (Safari devtools on macOS via WKWebView; you have to enable "Show Develop menu" in Safari preferences first, then "Develop → <your-mac> → JUCE WebBrowserComponent").

### Things NOT to do

- Don't move DSP into JS. Audio thread = C++, period. No `Web Audio API`, no AudioWorklets, no JS-side filtering.
- Don't poll APVTS from React via `setInterval`. Use `useParam` / the relay subscription so the value stays in sync.
- Don't put sample audio (waveform peaks, captured WAV bytes) in APVTS. APVTS is for floats/ints/enums. Bulk data crosses the bridge via native functions or batched events.
- Don't embed `<form>` or any default browser submit behaviour — there's no navigation context inside the WebView.
- Don't add a second `juce::AudioDeviceManager` to render previews inside the WebView. Audio playback goes through the existing engine.
- Don't add native JUCE dialogs or `LookAndFeel` styling. Use HTML modals.

## Conventions

- C++17, `JUCE_STANDARD` warning flags + recommended LTO. The `samplemachine::` namespace wraps everything in `src/`. It is the project's former name, kept because `player_core` and the other sfizioso-player libraries share it.
- The `SfiziosoAutosampler` include path is `src/autosampler`, so use `#include "io/MidiSink.h"` rather than `src/...` paths.
- New autosampler core file → add to **both** `CMakeLists.txt` (autosampler target sources) **and** `tests/CMakeLists.txt` (test target sources) if it's reachable from a unit test.
- Changes to `sfzbundle` / `player_core` / `core_prefs` / `ui-shared` happen in the `sfizioso-player` repo (the `external/sfizioso-player` submodule), not here — edit there, then bump the submodule pin in this repo.
- New React component or style file → no CMake change needed. Vite picks it up automatically and the build pipeline re-zips `dist/` whenever `ui/package.json`, anything under `ui/src/`, `ui/index.html`, or `ui/vite.config.ts` changes (the `add_custom_command DEPENDS` clause lists those globs explicitly). When adding a new top-level `ui/` file outside `src/`, update the `DEPENDS` list for the affected target so CMake re-runs npm.
- Round-robin output: emit one SFZ region per RR sample sharing the same key/velocity range — SFZ players randomize between matching regions by default. (Sequential mode via `seq_length`/`seq_position` is deliberately not used.)
- File naming: `{Instrument}_{NoteName}{Octave}_v{Velocity}_rr{RR}.wav`.
- **Non-ASCII string literals destined for JUCE rendering MUST be wrapped in `juce::String::fromUTF8(...)`.** JUCE's `juce::String(const char*)` constructor doesn't always interpret bytes as UTF-8 on macOS — characters like `—` (U+2014, em-dash, bytes `E2 80 94`), `…` (U+2026, ellipsis, bytes `E2 80 A6`), `·` (middle dot), `✓`, `⚠`, etc. show up as mojibake `â€¦` / `â€"` on labels, buttons, and dialog text. Three real bugs caused by this so far (idle progress label, validation message, "Load SFZ…" button). Two safe forms: `juce::String::fromUTF8("Load SFZ…")` for any displayed text, or stick to ASCII fallbacks (`"Load SFZ..."`, `"  --  "` for separators) when the typography doesn't matter. Comments are exempt — they don't reach the renderer. When adding any user-visible text in `setText` / `setButtonText` / `setName` / `withMessage` / `withTitle` / `<<` into a `juce::String`, default to `fromUTF8` whenever the literal contains anything outside `[\x00-\x7F]`.
