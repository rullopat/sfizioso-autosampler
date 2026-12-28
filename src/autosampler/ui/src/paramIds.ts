// Mirrors src/autosampler/PluginProcessor.h ParamIds + StateProps namespaces.
// Keep these strings byte-identical to the C++ side — the editor relays
// register on the same IDs and any mismatch silently breaks the binding.

// --- APVTS parameters (numeric / choice / bool) ---
export const PARAM_LOW_NOTE          = "lowNote";
export const PARAM_HIGH_NOTE         = "highNote";
export const PARAM_NOTE_STEP         = "noteStep";
export const PARAM_ROUND_ROBINS      = "roundRobins";
export const PARAM_VELOCITY_LAYERS   = "velocityLayers";
export const PARAM_TIMBRE_LAYERS     = "timbreLayers";
export const PARAM_TIMBRE_RESPONSE   = "timbreResponse";
export const PARAM_SUSTAIN_MS        = "sustainMs";
export const PARAM_RELEASE_MS        = "releaseMs";
export const PARAM_LENGTH_MODE       = "lengthMode";
export const PARAM_VELOCITY_RESPONSE = "velocityResponse";
export const PARAM_LOOP_MODE         = "loopMode";
export const PARAM_LOOP_START_PCT    = "loopStartPct";
export const PARAM_LOOP_END_PCT      = "loopEndPct";
export const PARAM_LOOP_CROSSFADE    = "loopCrossfade";
export const PARAM_ONE_SHOT          = "oneShot";
export const PARAM_INPUT_GAIN_DB     = "inputGainDb";
export const PARAM_OUTPUT_FORMAT     = "outputFormat";
export const PARAM_BUNDLE_FORMAT     = "bundleFormat";
// Loop & Release editor: release-length gate (byte-identical to ParamIds)
export const PARAM_ENV_RELEASE_AUTO  = "envReleaseAuto";
// Loop & Release editor — manual loop placement (fractions 0..1) + gate
export const PARAM_LOOP_START_FRAC   = "loopStartFrac";
export const PARAM_LOOP_END_FRAC     = "loopEndFrac";
export const PARAM_LOOP_MANUAL       = "loopManual";

// --- Free-form state props on apvts.state (round-trip through native fns) ---
export const PROP_INSTRUMENT_NAME    = "instrumentName";
export const PROP_PATCH_NAME         = "patchName";
export const PROP_OUTPUT_FOLDER_PATH = "outputFolderPath";
export const PROP_LAYER_SOURCE       = "layerSource";
export const PROP_LAYER_CC_NUMBER    = "layerCcNumber";
export const PROP_LAYER_VALUES       = "layerValues";
export const PROP_CAPTURE_BIT_DEPTH  = "captureBitDepth";

// --- Native functions registered by PluginEditor ---
// State / lifecycle
export const FN_GET_STATUS          = "getStatus";
export const FN_SET_STATE_PROP      = "setStateProp";       // (key, value) → void
// Mode & I/O routing
export const FN_SET_STANDALONE_MODE = "setStandaloneMode";  // (mode: "hardware" | "hostedPlugin")
export const FN_SELECT_MIDI_DEVICE  = "selectMidiDevice";   // (identifier: string) → status
export const FN_OPEN_AUDIO_SETTINGS = "openAudioSettings";  // → opens AudioDeviceSelectorComponent dialog
export const FN_LOAD_HOSTED_PLUGIN  = "loadHostedPlugin";   // → hosted-plugin chooser
// Output folder
export const FN_CHOOSE_OUTPUT_FOLDER = "chooseOutputFolder";
export const FN_REVEAL_IN_FINDER    = "revealInFinder";
export const FN_SET_SAMPLE_RATE     = "setSampleRate";      // (rateHz: number) → status
// Sampling control
export const FN_START_SAMPLING      = "startSampling";
export const FN_CANCEL_SAMPLING     = "cancelSampling";
// Test capture / playback
export const FN_START_TEST_CAPTURE  = "startTestCapture";   // (note, vel) — cancels if already running
export const FN_PLAY_TEST_CAPTURE   = "playTestCapture";    // (note, vel) — toggles play/stop
export const FN_STOP_TEST_PLAYBACK  = "stopTestPlayback";
// Analyze the last test capture → downsampled envelope + ADSR landmarks
export const FN_ANALYZE_TEST_ENVELOPE = "analyzeTestEnvelope";
// Reset the whole SAMPLING form to defaults; returns a fresh status object.
export const FN_RESET_TO_DEFAULTS   = "resetToDefaults";

// --- Events emitted from PluginEditor::timerCallback ---
// Recording state machine — `phase` is one of:
//   "idle" | "arming" | "sustaining" | "releasing" | "interCellGap" | "finalizing"
export const EVT_RECORDING_STATE = "recordingState";
// Capture progress: { cellIdx, totalCells, currentNote, currentVelocity, statusText }
export const EVT_PROGRESS        = "progress";
// Level meter: { peakL, peakR } (linear 0..1)
export const EVT_METER           = "meter";
// Mode / device status: { standaloneMode, midiDevice, audioDeviceIn, audioDeviceOut, hostedPluginName }
export const EVT_STATUS          = "status";
