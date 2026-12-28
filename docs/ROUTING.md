# Playing your instrument in a DAW

Sfizioso Autosampler runs outside the DAW. To sample a plugin instrument, use **Hosted
plugin** mode, which loads the AU or VST3 inside the app. To sample hardware, use
**Hardware** mode, which talks to your audio interface and MIDI ports directly.

To play the result in a DAW, use an SFZ player such as
[Sfizioso Player](https://github.com/rullopat/sfizioso-player).

## Basic usage

1. Run a sampling session. The output folder looks like
   `<outputFolder>/<instrumentName>/{...samples..., <instrumentName>.sfz}`, or
   `<outputFolder>/<instrumentName>/<patchName>/<patchName>.sfz` when Patch is set.
2. In your DAW, create a software-instrument track and load Sfizioso Player in
   the instrument slot.
3. Open the `.sfz` (or `.sfzbundle`) file in the player.
4. Play the track from a MIDI keyboard.

## Troubleshooting

- **No sound, no error:** check that the player is on an instrument track, that
  MIDI is reaching it, and that you opened the `.sfz` file.
- **The file fails to load:** the SFZ refers to its samples by relative path.
  Keep the samples next to the `.sfz`.
- **Some notes are silent:** the SFZ only covers the range you sampled. Widen the
  note range and run again.
- **Logic doesn't show the player:** rescan it in Logic Pro → Settings →
  Plug-ins Manager.
