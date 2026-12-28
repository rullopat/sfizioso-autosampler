import { useEffect, useState } from "react";
import { LevelMeter } from "@shared/components/LevelMeter";
import { callNative, onBackendEvent } from "@shared/juceBridge";
import { HSlider } from "./components/HSlider";
import { ChoiceSelect } from "./components/ChoiceSelect";
import { TextField } from "./components/TextField";
import { Section } from "./components/Section";
import { RangeKeyboard } from "./components/RangeKeyboard";
import { SampleButton } from "./components/SampleButton";
import { ProgressBar } from "./components/ProgressBar";
import { LoopReleasePanel } from "./LoopReleasePanel";
import {
  PARAM_NOTE_STEP,
  PARAM_ROUND_ROBINS,
  PARAM_VELOCITY_LAYERS,
  PARAM_TIMBRE_LAYERS,
  PARAM_TIMBRE_RESPONSE,
  PARAM_SUSTAIN_MS,
  PARAM_LENGTH_MODE,
  PARAM_VELOCITY_RESPONSE,
  PARAM_INPUT_GAIN_DB,
  PARAM_OUTPUT_FORMAT,
  PARAM_BUNDLE_FORMAT,
  PROP_INSTRUMENT_NAME,
  PROP_PATCH_NAME,
  PROP_OUTPUT_FOLDER_PATH,
  PROP_LAYER_SOURCE,
  PROP_LAYER_CC_NUMBER,
  PROP_CAPTURE_BIT_DEPTH,
  FN_GET_STATUS,
  FN_SET_STATE_PROP,
  FN_SET_STANDALONE_MODE,
  FN_SELECT_MIDI_DEVICE,
  FN_SET_SAMPLE_RATE,
  FN_CHOOSE_OUTPUT_FOLDER,
  FN_REVEAL_IN_FINDER,
  FN_START_SAMPLING,
  FN_CANCEL_SAMPLING,
  FN_OPEN_AUDIO_SETTINGS,
  FN_LOAD_HOSTED_PLUGIN,
  FN_START_TEST_CAPTURE,
  FN_PLAY_TEST_CAPTURE,
  FN_RESET_TO_DEFAULTS,
  EVT_RECORDING_STATE,
  EVT_PROGRESS,
  EVT_METER,
} from "./paramIds";
import "./styles/app.css";

type MidiDevice = { name: string; identifier: string };

type Status = {
  standaloneMode: "hardware" | "hostedPlugin";
  instrumentName: string;
  patchName: string;
  outputFolderPath: string;
  layerSource: string;
  layerCcNumber: string;
  layerValues: string;
  midiDevices: MidiDevice[];
  midiOpen: boolean;
  hostedPluginName: string;
  captureBitDepth: string;
  availableSampleRates: number[];
  currentSampleRate: number;
};

const EMPTY: Status = {
  standaloneMode: "hardware",
  instrumentName: "",
  patchName: "",
  outputFolderPath: "",
  layerSource: "none",
  layerCcNumber: "",
  layerValues: "",
  midiDevices: [],
  midiOpen: false,
  hostedPluginName: "",
  captureBitDepth: "24",
  availableSampleRates: [],
  currentSampleRate: 0,
};

type Progress = { cellIdx: number; totalCells: number; statusText: string; remainingMs: number };
const ZERO_PROGRESS: Progress = { cellIdx: 0, totalCells: 0, statusText: "", remainingMs: 0 };

type RecordingState = {
  phase: string;
  isTestRun?: boolean;
  hasTestCapture?: boolean;
  testPlaybackActive?: boolean;
};

export default function App() {
  const [status, setStatus] = useState<Status>(EMPTY);
  const [phase, setPhase] = useState("idle");
  const [progress, setProgress] = useState<Progress>(ZERO_PROGRESS);
  const [sampleError, setSampleError] = useState<string>("");
  const [testNote, setTestNote] = useState(60);
  const [testVel, setTestVel]   = useState(100);
  const [testActive, setTestActive] = useState(false);
  const [hasTestCapture, setHasTestCapture] = useState(false);
  const [playbackActive, setPlaybackActive] = useState(false);
  const [confirmReset, setConfirmReset] = useState(false);

  useEffect(() => {
    callNative<Status>(FN_GET_STATUS).then((s) => { if (s) setStatus(s); });
    const u1 = onBackendEvent<RecordingState>(EVT_RECORDING_STATE, (e) => {
      setPhase(e.phase);
      setTestActive(Boolean(e.isTestRun));
      setHasTestCapture(Boolean(e.hasTestCapture));
      setPlaybackActive(Boolean(e.testPlaybackActive));
    });
    const u2 = onBackendEvent<Progress>(EVT_PROGRESS, (p) => setProgress(p));
    return () => { u1(); u2(); };
  }, []);

  const refresh = async () => {
    const s = await callNative<Status>(FN_GET_STATUS);
    if (s) setStatus(s);
  };

  const setProp = async (key: string, value: string) => {
    await callNative(FN_SET_STATE_PROP, key, value);
    await refresh();
  };

  const onChooseFolder = async () => {
    const next = await callNative<Status>(FN_CHOOSE_OUTPUT_FOLDER);
    if (next) setStatus(next);
  };

  const onReveal = () => callNative(FN_REVEAL_IN_FINDER);

  const onModeChange = async (next: "hardware" | "hostedPlugin") => {
    const s = await callNative<Status>(FN_SET_STANDALONE_MODE, next);
    if (s) setStatus(s);
  };

  const onStart = async () => {
    setSampleError("");
    const r = await callNative<{ ok: boolean; error?: string }>(FN_START_SAMPLING);
    if (r && !r.ok && r.error) setSampleError(r.error);
  };

  const onCancel = () => callNative(FN_CANCEL_SAMPLING);

  const folderDisplay = status.outputFolderPath
    ? status.outputFolderPath.split("/").filter(Boolean).slice(-2).join(" / ")
    : "No folder selected";

  return (
    <div className="app noise">
      {/* Title row */}
      <header className="app-header">
        <div className="logo-mark">
          <svg width="20" height="20" viewBox="0 0 24 24" fill="none">
            <path
              d="M3 12 L8 6 L8 18 L13 8 L13 16 L18 4 L18 20 L21 12"
              stroke="currentColor"
              strokeWidth="1.5"
              strokeLinecap="round"
              strokeLinejoin="round"
            />
          </svg>
        </div>
        <div className="title-block">
          <span className="title-text">SFIZIOSO</span>
          <span className="title-tagline">AUTOSAMPLER</span>
        </div>
        <button
          className={`reset-btn${confirmReset ? " is-armed" : ""}`}
          title="Reset all SAMPLING parameters to their defaults"
          onClick={async () => {
            // Two-click confirm so a stray click can't wipe a configured session.
            if (!confirmReset) {
              setConfirmReset(true);
              window.setTimeout(() => setConfirmReset(false), 3000);
              return;
            }
            setConfirmReset(false);
            const s = await callNative<Status>(FN_RESET_TO_DEFAULTS);
            if (s) setStatus(s);
          }}
        >
          {confirmReset ? "Confirm reset" : "Reset defaults"}
        </button>
      </header>

      {/* Range keyboard strip */}
      <div className="keyboard-strip">
        <RangeKeyboard height={100} />
        <div className="keyboard-row">
          <HSlider id="lowNote"   label="LOW NOTE"   format={(v) => midiName(v)} />
          <HSlider id="highNote"  label="HIGH NOTE"  format={(v) => midiName(v)} />
          <HSlider id={PARAM_NOTE_STEP} label="SAMPLE EVERY" format={(v) => `${Math.round(v)} st`} />
        </div>
      </div>

      {/* Three columns */}
      <main className="columns">
        {/* SOURCE column */}
        <div className="column">
          <Section title="SOURCE">
            <div className="mode-toggle">
              <button
                className={`mode-pill ${status.standaloneMode === "hardware" ? "is-on" : ""}`}
                onClick={() => onModeChange("hardware")}
              >
                HARDWARE
              </button>
              <button
                className={`mode-pill ${status.standaloneMode === "hostedPlugin" ? "is-on" : ""}`}
                onClick={() => onModeChange("hostedPlugin")}
              >
                HOSTED PLUGIN
              </button>
            </div>
            {status.standaloneMode === "hardware" ? (
              <>
                <div className="choice-row">
                  <span className="choice-label">MIDI OUT</span>
                  <select
                    className="choice-select"
                    value=""
                    onChange={async (e) => {
                      const s = await callNative<Status>(FN_SELECT_MIDI_DEVICE, e.target.value);
                      if (s) setStatus(s);
                    }}
                  >
                    <option value="">{status.midiOpen ? "(connected)" : "(none)"}</option>
                    {status.midiDevices.map((d) => (
                      <option key={d.identifier} value={d.identifier}>
                        {d.name}
                      </option>
                    ))}
                  </select>
                </div>
              </>
            ) : (
              <>
                <button
                  className="action-btn"
                  onClick={async () => {
                    const s = await callNative<Status & { ok?: boolean; error?: string }>(FN_LOAD_HOSTED_PLUGIN);
                    if (s) {
                      setStatus(s);
                      if (s.ok === false && s.error) setSampleError(s.error);
                    }
                  }}
                >
                  {status.hostedPluginName ? "Replace plugin…" : "Browse plugins…"}
                </button>
                {status.hostedPluginName && (
                  <>
                    <button
                      className="action-btn"
                      onClick={async () => {
                        setSampleError("");
                        const r = await callNative<{ ok: boolean; error?: string }>("openPluginWindow");
                        if (r && !r.ok && r.error) setSampleError(r.error);
                      }}
                    >
                      Open plugin editor
                    </button>
                    <div
                      className="muted-note"
                      style={{ fontStyle: "normal", color: "var(--text-1)" }}
                    >
                      Loaded: {status.hostedPluginName}
                    </div>
                  </>
                )}
              </>
            )}
          </Section>

          <Section title="AUDIO">
            <button className="action-btn" onClick={() => callNative(FN_OPEN_AUDIO_SETTINGS)}>
              Audio settings…
            </button>
            <div className="choice-row">
              <span className="choice-label">RATE</span>
              <select
                className="choice-select"
                value={status.currentSampleRate || ""}
                disabled={status.availableSampleRates.length === 0}
                onChange={async (e) => {
                  const s = await callNative<Status>(FN_SET_SAMPLE_RATE, Number(e.target.value));
                  if (s) setStatus(s);
                }}
              >
                {status.availableSampleRates.length === 0 && <option value="">(no device)</option>}
                {status.availableSampleRates.map((sr) => (
                  <option key={sr} value={sr}>{(sr / 1000).toFixed(1)} kHz</option>
                ))}
              </select>
            </div>
            <div className="choice-row">
              <span className="choice-label">BITS</span>
              <select
                className="choice-select"
                value={status.captureBitDepth || "24"}
                onChange={(e) => setProp(PROP_CAPTURE_BIT_DEPTH, e.target.value)}
              >
                <option value="16">16-bit</option>
                <option value="24">24-bit</option>
                <option value="32">32-bit float</option>
              </select>
            </div>
            <HSlider id={PARAM_INPUT_GAIN_DB} label="INPUT GAIN" bipolar format={(v) => `${v.toFixed(1)} dB`} />
          </Section>
        </div>

        {/* Capture matrix column, in formula order: velocities → round robins
            → timbre layers. Sustain / Length head the SAMPLING section (where
            Instrument / Patch used to live — those moved to OUTPUT). */}
        <div className="column">
          <Section title="SAMPLING">
            <HSlider id={PARAM_SUSTAIN_MS} label="SUSTAIN" format={(v) => `${Math.round(v)} ms`} />
            <ChoiceSelect id={PARAM_LENGTH_MODE} label="LENGTH" />
          </Section>

          <Section title="VELOCITY">
            <HSlider id={PARAM_VELOCITY_LAYERS} label="LAYERS" />
            {/* Response is the curve applied to the velocity layers. Underlying
                StringArray order is Linear/Log1-3/Exp1-3 — reorder only the
                display. */}
            <ChoiceSelect
              id={PARAM_VELOCITY_RESPONSE}
              label="RESPONSE"
              displayOrder={[6, 5, 4, 0, 1, 2, 3]}
            />
          </Section>

          <Section title="ROUND ROBINS">
            <HSlider id={PARAM_ROUND_ROBINS} label="AMOUNT" />
          </Section>

          <Section title="TIMBRE LAYERS">
            <div className="choice-row">
              <span className="choice-label">SOURCE</span>
              <select
                className="choice-select"
                value={status.layerSource || "none"}
                onChange={async (e) => {
                  await callNative(FN_SET_STATE_PROP, PROP_LAYER_SOURCE, e.target.value);
                  await refresh();
                }}
              >
                <option value="none">None</option>
                <option value="cc">CC</option>
                <option value="channelAftertouch">Channel Aftertouch</option>
                <option value="modWheel">Mod Wheel (CC1)</option>
              </select>
            </div>
            {status.layerSource === "cc" && (
              <TextField
                label="CC NUMBER"
                value={status.layerCcNumber}
                placeholder="0-127"
                onCommit={(v) => setProp(PROP_LAYER_CC_NUMBER, v)}
              />
            )}
            {status.layerSource && status.layerSource !== "none" && (
              <>
                <HSlider id={PARAM_TIMBRE_LAYERS} label="LAYERS" />
                {/* Crossfade response across the modulation domain — same curve
                    set / default as Velocity Response. */}
                <ChoiceSelect
                  id={PARAM_TIMBRE_RESPONSE}
                  label="RESPONSE"
                  displayOrder={[6, 5, 4, 0, 1, 2, 3]}
                />
              </>
            )}
          </Section>
        </div>

        {/* TEST + OUTPUT column. TEST (single-note pre-flight capture / audition)
            leads; OUTPUT (destination + the batch sample button) sits beneath it.
            Instrument + Patch head OUTPUT — they name the output folder
            (outputFolder/<instrument>/<patch>/). */}
        <div className="column">
          <Section title="TEST">
            <div className="test-slider-row">
              <span className="test-slider-label">NOTE</span>
              <input
                className="test-slider"
                type="range"
                min={0}
                max={127}
                value={testNote}
                onChange={(e) => setTestNote(Number(e.target.value))}
              />
              <span className="test-slider-value">{midiName(testNote)}</span>
            </div>
            <div className="test-slider-row">
              <span className="test-slider-label">VEL</span>
              <input
                className="test-slider"
                type="range"
                min={1}
                max={127}
                value={testVel}
                onChange={(e) => setTestVel(Number(e.target.value))}
              />
              <span className="test-slider-value">{testVel}</span>
            </div>
            <div className="test-button-row">
              <button
                className="action-btn"
                onClick={async () => {
                  setSampleError("");
                  const r = await callNative<{ ok: boolean; error?: string }>(
                    FN_START_TEST_CAPTURE, testNote, testVel);
                  if (r && !r.ok && r.error) setSampleError(r.error);
                }}
                disabled={phase === "running" && !testActive}
              >
                {testActive ? "Cancel" : "Test capture"}
              </button>
              <button
                className="action-btn"
                onClick={async () => {
                  setSampleError("");
                  const r = await callNative<{ ok: boolean; error?: string }>(
                    FN_PLAY_TEST_CAPTURE, testNote, testVel);
                  if (r && !r.ok && r.error) setSampleError(r.error);
                }}
                disabled={!hasTestCapture || testActive}
              >
                {playbackActive ? "Stop" : "Play"}
              </button>
            </div>
          </Section>

          <Section title="OUTPUT">
            <TextField
              label="INSTRUMENT"
              value={status.instrumentName}
              placeholder="e.g. Prophet 6"
              onCommit={(v) => setProp(PROP_INSTRUMENT_NAME, v)}
            />
            <TextField
              label="PATCH"
              value={status.patchName}
              placeholder="e.g. Brass Stack"
              onCommit={(v) => setProp(PROP_PATCH_NAME, v)}
            />
            <div className="output-folder-row">
              <button className="output-btn" onClick={onChooseFolder}>Folder…</button>
              <span className="output-path">{folderDisplay}</span>
            </div>
            <div className="output-controls-row">
              <ChoiceSelect id={PARAM_OUTPUT_FORMAT} label="FORMAT" />
              <ChoiceSelect id={PARAM_BUNDLE_FORMAT} label="PACK" />
              <button className="reveal-btn" onClick={onReveal}>Reveal</button>
            </div>
            <div className="output-sample-row">
              <LevelMeter eventId={EVT_METER} orientation="vertical" />
              <SampleButton phase={phase} onStart={onStart} onCancel={onCancel} />
            </div>
            <ProgressBar cellIdx={progress.cellIdx} totalCells={progress.totalCells} />
          </Section>
        </div>
      </main>

      {/* Full-width LOOP & RELEASE strip — the single home for every loop +
          release control (search window, loop markers, release, AUTO-LOOP,
          XFADE, ONE-SHOT). TIMING & VOICING above keeps only capture timing. */}
      <div className="bottom-row">
        <div className="column">
          <Section title="LOOP & RELEASE">
            <LoopReleasePanel hasTestCapture={hasTestCapture} />
          </Section>
        </div>
      </div>

      {/* Status bar — the single transient-text line: errors take priority,
          otherwise the live sampling status (cell label + count). Fixed height,
          never reflows. */}
      <div className="status-bar">
        {sampleError ? (
          <span className="status-bar-error">{sampleError}</span>
        ) : progress.totalCells > 0 ? (
          <span className="status-bar-status">
            {progress.statusText || "Sampling…"} · {progress.cellIdx}/{progress.totalCells}
          </span>
        ) : null}
      </div>
    </div>
  );
}

function midiName(midi: number): string {
  // Match the legacy SampleRangeKeyboard / SampleFilename convention used
  // everywhere else in this app: middle C (MIDI 60) = C3.
  const names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
  const m = Math.round(midi);
  const octave = Math.floor(m / 12) - 2;
  return names[m % 12] + octave;
}
