# Sfizioso Autosampler

Sfizioso Autosampler turns a hardware synth or a plugin instrument into a
playable sampled instrument. It plays the synth through a grid of notes and
velocities, records each one, and writes a ready-to-play
[SFZ](https://sfzformat.com/) instrument.

![The Sfizioso Autosampler window: note range at the top, then source, sampling and output settings, and the loop editor](docs/images/sfizioso-autosampler.png)

**Status:** early release, macOS only. There are no prebuilt downloads yet, so
you build it from source.

## Features

- **Hardware mode:** sends MIDI to an external synth and records it through your
  audio interface.
- **Hosted plugin mode:** loads an AU or VST3 instrument inside the app and
  samples it directly, with no DAW or audio routing.
- Note range and step, velocity layers, round robins, and timbre layers driven
  by a CC, the mod wheel or channel aftertouch.
- Fixed-length recording, or stop when the sound falls below a level.
- Automatic sustain-loop detection with a baked crossfade, plus a visual editor
  for loop and release.
- A test capture you can record and play back before a full run.
- WAV or FLAC samples, exported as a folder or a single `.sfzbundle` file.

To play the result, open it in
[Sfizioso Player](https://github.com/rullopat/sfizioso-player). Folder exports
use the standard SFZ format, so they can also be opened in other SFZ players.

## Build

You need macOS 12 or later, Xcode command line tools, CMake 3.22 or later, Ninja
and Node.js 20 or later.

```sh
brew install cmake ninja node
git clone --recurse-submodules https://github.com/rullopat/sfizioso-autosampler.git
cd sfizioso-autosampler
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

The app is written to
`build/SfiziosoAutosampler_artefacts/Release/Standalone/Sfizioso Autosampler.app`.

## Documentation

- [First sampling run](docs/FIRST_SAMPLING_RUN.md): a short checklist for a new synth
- [Playing your instrument in a DAW](docs/ROUTING.md)
- [Product requirements](docs/PRD.md)
- [Architecture](docs/PLAN.md)
- [Notes for contributors and coding agents](AGENTS.md)

## License

Sfizioso Autosampler's source code is under the [MIT License](LICENSE).

It depends on [JUCE](https://juce.com), which this project uses under the AGPLv3.
If you distribute a built app, the AGPLv3 applies to that app as a whole unless
you hold a suitable JUCE licence. See [NOTICE](NOTICE) for all dependencies.
