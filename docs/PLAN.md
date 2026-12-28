# Sfizioso Autosampler: architecture

## 1. Tech stack

| Layer | Choice |
|-------|--------|
| Language | C++17 |
| Application framework | JUCE 9.0.7 |
| Build system | CMake, with Ninja in CI |
| Interface | JUCE `WebBrowserComponent` hosting a React 18 + TypeScript app, bundled by Vite into one embedded HTML file |
| Audio files | JUCE audio formats (WAV and FLAC) |
| MIDI | `juce::MidiOutput` in Hardware mode, in-process in Hosted plugin mode |
| SFZ playback | `sfizioso`, for test captures |
| SFZ export | Plain text generation in `SfzExporter` |
| Tests | Catch2 through CTest |
| CI | GitHub Actions on macOS |

JUCE, sfizioso and sfizioso-player are git submodules. The JUCE and sfizioso pins match the ones sfizioso-player uses, so the shared code is built against the versions it was released with. Licensing is covered in [NOTICE](../NOTICE).

## 2. Overview

```
React UI  <-- WebView bridge -->  PluginEditor / PluginProcessor
                                        |
                                  SamplingSession   (configuration)
                                        |
                                  SamplingController
                                   |            |
                               MidiSink    AudioRecorder
                                   |            |
                    Hardware:      MIDI port    audio interface
                    Hosted plugin: HostedPluginEngine (AU/VST3)
                                        |
                              one WAV/FLAC per cell
                                        |
                          loop analysis and SfzExporter
                                        |
                        SFZ folder  or  .sfzbundle file
```

`MidiSink` and `AudioRecorder` are interfaces with one implementation per mode. `SamplingController` does not know which mode is active.

### State machine for one cell

```
Idle
  └─→ ArmRecording        (open WAV writer, start capturing)
        └─→ SendNoteOn    (timestamped to next process block)
              └─→ Sustain (wait sustainSeconds)
                    └─→ SendNoteOff
                          └─→ Release (wait releaseSeconds OR auto-detect silence)
                                └─→ FinalizeWav
                                      └─→ NextCell
```

Timing is sample-accurate where possible: in Hosted plugin mode, MIDI events carry per-sample offsets within the buffer. In Hardware mode, JUCE's `MidiOutput::sendBlockOfMessagesNow` with timestamps drives output.

## 3. Repository layout

```
sfizioso-autosampler/
├── src/
│   ├── autosampler/
│   │   ├── PluginProcessor.*, PluginEditor.*
│   │   ├── core/      # session, controller, analysis, SFZ export
│   │   ├── io/        # MIDI, recording, plugin hosting, test playback
│   │   └── ui/        # React app
│   └── core_shared/   # BundleWriter (.sfzbundle output)
├── tests/
│   ├── core/          # autosampler tests
│   └── player_core/   # tests of the shared player_core library
├── docs/
└── external/          # JUCE, sfizioso, sfizioso-player
```

## 4. Testing

- Unit tests cover note ranges, silence detection, loop and envelope analysis, SFZ output and bundle writing.
- Sampling a real synth, hosting plugins, and loading the output in SFZ players need manual testing before a release.

## 5. Known risks

| Risk | Mitigation |
|------|------------|
| Silence detection misfires on noisy patches | Fixed-length mode is always available, and the threshold is adjustable |
| SFZ players differ in what they accept | Test output in several players before a release |
| Another app holds the audio device | See the troubleshooting notes in [AGENTS.md](../AGENTS.md) |
