import { useEffect, useRef, useState } from "react";
import { LoopReleaseEditor, type WaveformRef } from "./LoopReleaseEditor";
import { useSliderParam, useToggleParam } from "@shared/hooks/useParam";
import { callNative } from "@shared/juceBridge";
import { ChoiceSelect } from "./components/ChoiceSelect";
import { HSlider } from "./components/HSlider";
import { Toggle } from "./components/Toggle";
import {
  PARAM_LOOP_START_PCT,
  PARAM_LOOP_END_PCT,
  PARAM_LOOP_START_FRAC,
  PARAM_LOOP_END_FRAC,
  PARAM_LOOP_MANUAL,
  PARAM_LOOP_MODE,
  PARAM_LOOP_CROSSFADE,
  PARAM_ONE_SHOT,
  PARAM_RELEASE_MS,
  PARAM_ENV_RELEASE_AUTO,
  FN_ANALYZE_TEST_ENVELOPE,
} from "./paramIds";

const RELEASE_MAX = 30000; // matches releaseMs param range in PluginProcessor.cpp
const clamp01 = (v: number) => Math.min(1, Math.max(0, v));

// Side layout: the SVG fills ~2/3 of the strip and takes its aspect ratio from
// the viewBox, so these set the shape (the controls stack in the right third).
const VIEW_W = 720;
const VIEW_H = 160;

type AnalyzeResult = {
  ok: boolean;
  error?: string;
  sampleRate: number;
  numSamples: number;
  noteOffSamples: number;
  foundLoop: boolean;
  foundLoopStart: number;
  foundLoopEnd: number;
  bodyStart: number;
  bodyEnd: number;
  samples: number[];
};

// Single home for everything that shapes the produced SFZ's loop + release:
// the visual editor (search window + loop markers + release marker) plus the
// AUTO-LOOP mode, crossfade, and One-Shot. These used to be split between
// TIMING & VOICING and this panel over the *same* params — consolidated here so
// there's one control per value.
export function LoopReleasePanel({ hasTestCapture }: { hasTestCapture: boolean }) {
  // Search window (analyzer bounds, 0..100) shown as the dim band.
  const loopStartPct = useSliderParam(PARAM_LOOP_START_PCT, 40);
  const loopEndPct = useSliderParam(PARAM_LOOP_END_PCT, 90);
  // Manual loop placement (0..1) + the Auto/Manual gate.
  const loopStartFrac = useSliderParam(PARAM_LOOP_START_FRAC, 0.4);
  const loopEndFrac = useSliderParam(PARAM_LOOP_END_FRAC, 0.9);
  const loopManual = useToggleParam(PARAM_LOOP_MANUAL, false);
  // Release length → ampeg_release (Manual gate so it actually emits).
  const releaseMs = useSliderParam(PARAM_RELEASE_MS, 1500);
  const releaseAuto = useToggleParam(PARAM_ENV_RELEASE_AUTO, true);
  // One-Shot suppresses every loop + release opcode in the writer, so it gates
  // the editor + the loop knobs here (but never itself).
  const oneShot = useToggleParam(PARAM_ONE_SHOT, false);

  const [reference, setReference] = useState<WaveformRef | null>(null);
  const [found, setFound] = useState<{ start: number; end: number } | null>(null);
  // Detected musical body as file fractions 0..1 (onset → last audible sample);
  // the search window % maps onto this span. Whole file until a capture lands.
  const [body, setBody] = useState<{ start: number; end: number }>({ start: 0, end: 1 });
  // Session-local: has the operator dragged the release handle this session? We
  // can't gate the "default release to the file end" on releaseAuto — that param
  // persists false across launches once release is ever touched, which would
  // stick the auto-default off forever. This ref resets to false each launch, so
  // a fresh app run always defaults the release to the end, while still honouring
  // a manual drag within the same session.
  const releaseTouchedRef = useRef(false);
  // Empty before any capture (the editor shows its own in-plot hint); only used
  // to surface an analyze error.
  const [note, setNote] = useState("");

  // Re-analyze on each new capture (hasTestCapture has a rising edge per capture).
  useEffect(() => {
    if (!hasTestCapture) return;
    let cancelled = false;
    callNative<AnalyzeResult>(FN_ANALYZE_TEST_ENVELOPE).then((r) => {
      if (cancelled) return;
      if (r && r.ok) {
        setReference({
          samples: r.samples ?? [],
          sampleRate: r.sampleRate,
          numSamples: r.numSamples,
          noteOffSamples: r.noteOffSamples,
        });
        setFound(
          r.foundLoop && r.numSamples > 0
            ? { start: r.foundLoopStart / r.numSamples, end: r.foundLoopEnd / r.numSamples }
            : null,
        );
        setBody(
          r.numSamples > 0
            ? { start: r.bodyStart / r.numSamples, end: r.bodyEnd / r.numSamples }
            : { start: 0, end: 1 },
        );
        setNote("");

        // Default the release so its end lands on the END of the waveform (the
        // full captured release tail), rather than a short stub mid-file. The
        // ramp is anchored at the active loop end (or note-off when no loop), so
        // the length to reach the file end is (1 - anchor) of the duration. Only
        // while the operator hasn't set release themselves (releaseAuto on) —
        // dragging the handle flips that off and their value sticks.
        if (!releaseTouchedRef.current && r.numSamples > 0 && r.sampleRate > 0) {
          const noteOff = clamp01(r.noteOffSamples / r.numSamples);
          const foundEnd = r.foundLoop ? r.foundLoopEnd / r.numSamples : null;
          const anchor = loopManual.value ? loopEndFrac.value : foundEnd ?? noteOff;
          const durMs = (r.numSamples / r.sampleRate) * 1000;
          const defMs = Math.round(Math.max(0, 1 - anchor) * durMs);
          releaseMs.setNormalised(clamp01(defMs / RELEASE_MAX));
        }
      } else {
        setNote(r?.error ?? "Could not analyze the test capture.");
      }
    });
    return () => {
      cancelled = true;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [hasTestCapture]);

  const gated = oneShot.value;

  return (
    <div className="lr-panel">
      {/* Waveform (~2/3) on the left, all loop/release controls stacked in the
          editor's right column. readOnly dims the editor's own bits when One-Shot
          is on; the loop knobs gate individually; One-Shot itself stays live. */}
      <LoopReleaseEditor
        orientation="side"
        readOnly={gated}
        reference={reference}
        searchStartFrac={clamp01(loopStartPct.value / 100)}
        searchEndFrac={clamp01(loopEndPct.value / 100)}
        bodyStartFrac={body.start}
        bodyEndFrac={body.end}
        onSearchChange={(s, e) => {
          loopStartPct.setNormalised(clamp01(s));
          loopEndPct.setNormalised(clamp01(e));
        }}
        loopManual={loopManual.value}
        loopStartFrac={loopStartFrac.value}
        loopEndFrac={loopEndFrac.value}
        foundLoopStartFrac={found?.start ?? null}
        foundLoopEndFrac={found?.end ?? null}
        onLoopChange={(s, e) => {
          loopStartFrac.setNormalised(clamp01(s));
          loopEndFrac.setNormalised(clamp01(e));
        }}
        onLoopManualChange={(m) => {
          // Entering MANUAL: seed the markers from the detected loop, or the
          // search window if nothing was found, so the operator starts at the
          // auto position and fine-tunes instead of jumping to a stale default.
          // Manual fracs are file-relative, so the search-window fallback (which
          // is body-relative %) is mapped through the detected body first.
          if (m && !loopManual.value) {
            const span = Math.max(1e-6, body.end - body.start);
            const winStart = clamp01(body.start + clamp01(loopStartPct.value / 100) * span);
            const winEnd = clamp01(body.start + clamp01(loopEndPct.value / 100) * span);
            loopStartFrac.setNormalised(found?.start ?? winStart);
            loopEndFrac.setNormalised(found?.end ?? winEnd);
          }
          loopManual.setValue(m);
        }}
        releaseMs={releaseMs.value}
        releaseMaxMs={RELEASE_MAX}
        onReleaseChange={(ms) => {
          releaseMs.setNormalised(clamp01(ms / RELEASE_MAX));
          // Operator set release by hand: stop auto-defaulting it to the file end
          // on the next capture this session.
          releaseTouchedRef.current = true;
          // Touching release means the operator wants this value written —
          // flip it Manual so the engine emits ampeg_release.
          if (releaseAuto.value) releaseAuto.setValue(false);
        }}
        width={VIEW_W}
        height={VIEW_H}
        rightSlot={
          <>
            <div className={`lr-knob${gated ? " gated" : ""}`}>
              <ChoiceSelect id={PARAM_LOOP_MODE} label="AUTO-LOOP" />
            </div>
            {/* Auto-loop search window (where the analyzer looks for the loop).
                Mirrors the dim band in the waveform — drag there or set it here. */}
            <div className={`lr-knob${gated ? " gated" : ""}`}>
              <HSlider id={PARAM_LOOP_START_PCT} label="LOOP START" format={(v) => `${Math.round(v)} %`} />
            </div>
            <div className={`lr-knob${gated ? " gated" : ""}`}>
              <HSlider id={PARAM_LOOP_END_PCT} label="LOOP END" format={(v) => `${Math.round(v)} %`} />
            </div>
            <div className={`lr-knob${gated ? " gated" : ""}`}>
              <HSlider id={PARAM_LOOP_CROSSFADE} label="XFADE" format={(v) => `${v.toFixed(2)} s`} />
            </div>
            <Toggle id={PARAM_ONE_SHOT} label="ONE-SHOT" />
          </>
        }
      />

      {/* Message slot — only present when there's something to say (One-Shot
          note / analyze error), so the panel hugs its content otherwise. */}
      {(gated || note) && (
        <div className="lr-foot">
          {gated ? (
            <span className="lr-foot-msg is-warn">
              One-Shot ignores Note Off — loop and release have no effect. Turn it off to shape them.
            </span>
          ) : (
            <span className="lr-foot-msg">{note}</span>
          )}
        </div>
      )}
    </div>
  );
}
