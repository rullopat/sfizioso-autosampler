import { useRef, useState, type PointerEvent as ReactPointerEvent, type ReactNode } from "react";
import { useDesign } from "@shared/hooks/useDesign";
import "./styles/loop-release-editor.css";

// Reusable Loop & Release editor. Shows a captured waveform with a dim,
// editable sustain-loop SEARCH WINDOW (background) and bright LOOP markers
// (foreground) that the operator places freely; when Auto, the loop markers show
// where the analyzer's loop landed. A release marker sets the playback release
// length. Backend-agnostic — the consumer supplies values + callbacks.

export interface WaveformRef {
  samples: number[]; // peak-per-bucket, 0..1
  sampleRate: number;
  numSamples: number;
  noteOffSamples: number;
}

export interface LoopReleaseEditorProps {
  reference?: WaveformRef | null;
  // search window (dim band) — fractions 0..1 of the musical BODY (not the raw
  // file). They're mapped onto [bodyStartFrac, bodyEndFrac] for drawing so the
  // band sits over the audible content, matching where the analyzer searches.
  searchStartFrac: number;
  searchEndFrac: number;
  onSearchChange: (startFrac: number, endFrac: number) => void;
  // Detected musical body (onset → last audible sample) as file fractions 0..1.
  // Defaults to the whole file when absent (e.g. before a capture).
  bodyStartFrac?: number;
  bodyEndFrac?: number;
  // manual loop (bright markers) — fractions 0..1
  loopManual: boolean;
  loopStartFrac: number;
  loopEndFrac: number;
  // analyzer's found loop, shown when !loopManual
  foundLoopStartFrac?: number | null;
  foundLoopEndFrac?: number | null;
  onLoopChange: (startFrac: number, endFrac: number) => void;
  onLoopManualChange: (manual: boolean) => void;
  // release
  releaseMs: number;
  releaseMaxMs: number;
  onReleaseChange: (ms: number) => void;
  readOnly?: boolean;
  // "vertical" (default): controls row sits beneath the waveform.
  // "side": waveform left (~2/3), controls column stacked on the right (~1/3).
  orientation?: "vertical" | "side";
  rightSlot?: ReactNode;
  width?: number;
  height?: number;
}

const PAD = { l: 10, r: 10, t: 12, b: 22 };
const clamp = (v: number, lo: number, hi: number) => Math.min(hi, Math.max(lo, v));
const clamp01 = (v: number) => clamp(v, 0, 1);

type DragKey = "searchStart" | "searchEnd" | "loopStart" | "loopEnd" | "release";

export function LoopReleaseEditor({
  reference,
  searchStartFrac,
  searchEndFrac,
  onSearchChange,
  bodyStartFrac = 0,
  bodyEndFrac = 1,
  loopManual,
  loopStartFrac,
  loopEndFrac,
  foundLoopStartFrac,
  foundLoopEndFrac,
  onLoopChange,
  onLoopManualChange,
  releaseMs,
  releaseMaxMs,
  onReleaseChange,
  readOnly = false,
  orientation = "vertical",
  rightSlot,
  width = 1000,
  height = 200,
}: LoopReleaseEditorProps) {
  const design = useDesign();
  const svgRef = useRef<SVGSVGElement | null>(null);
  const [drag, setDrag] = useState<DragKey | null>(null);

  const W = width;
  const H = height;
  const PLOT_W = W - PAD.l - PAD.r;
  const PLOT_H = H - PAD.t - PAD.b;

  const xOf = (frac: number) => PAD.l + clamp01(frac) * PLOT_W;
  const yOf = (lvl: number) => PAD.t + (1 - clamp01(lvl)) * PLOT_H;
  const fracFromClientX = (clientX: number) => {
    const rect = svgRef.current?.getBoundingClientRect();
    if (!rect || rect.width === 0) return 0;
    const vx = ((clientX - rect.left) / rect.width) * W;
    return clamp01((vx - PAD.l) / PLOT_W);
  };

  const sr = reference && reference.sampleRate > 0 ? reference.sampleRate : 48000;
  const numSamples = reference && reference.numSamples > 0 ? reference.numSamples : 1;
  const releaseFrac = clamp01(((releaseMs / 1000) * sr) / numSamples);
  const noteOffFrac =
    reference && reference.numSamples > 0
      ? clamp01(reference.noteOffSamples / reference.numSamples)
      : bodyEndFrac;

  // Search window is expressed as a fraction of the musical body, so map it onto
  // the body's file position for drawing (and back for dragging). Before a
  // capture body = whole file, so this is the identity.
  const bodySpan = Math.max(1e-6, bodyEndFrac - bodyStartFrac);
  const searchToFile = (b: number) => clamp01(bodyStartFrac + clamp01(b) * bodySpan);
  const fileToSearch = (f: number) => clamp01((f - bodyStartFrac) / bodySpan);
  const searchStartFile = searchToFile(searchStartFrac);
  const searchEndFile = searchToFile(searchEndFrac);

  // AUTO with a detected loop, or MANUAL: there's a loop region to draw. AUTO
  // with no detected loop is a real "nothing to loop here" state — we show it as
  // such instead of silently pretending the search window is the loop (which
  // looked identical to a successful detection).
  const autoLoopFound = !loopManual && foundLoopStartFrac != null && foundLoopEndFrac != null;
  const showLoop = loopManual || autoLoopFound;
  const noLoopFound = !loopManual && !autoLoopFound;
  const effLoopStart = loopManual ? loopStartFrac : foundLoopStartFrac ?? 0;
  const effLoopEnd = loopManual ? loopEndFrac : foundLoopEndFrac ?? 0;

  // Release fades from the END of the active loop — that's the sustain point the
  // operator placed (the loop is what plays while the key is held). Anchoring it
  // to the loop end means dragging the loop carries the release with it. With no
  // loop (Auto, none found) there's no sustain point, so it fades from note-off.
  const releaseAnchorFrac = showLoop ? effLoopEnd : noteOffFrac;
  const releaseStartFrac = releaseAnchorFrac;
  const releaseEndFrac = clamp01(releaseAnchorFrac + releaseFrac);

  let wavePath = "";
  if (reference && reference.samples.length > 1) {
    const n = reference.samples.length;
    wavePath = reference.samples
      .map((v, i) => `${i === 0 ? "M" : "L"} ${xOf(i / (n - 1)).toFixed(1)} ${yOf(v).toFixed(1)}`)
      .join(" ");
  }

  const startDrag = (k: DragKey) => (e: ReactPointerEvent) => {
    if (readOnly) return;
    e.preventDefault();
    (e.currentTarget as Element).setPointerCapture?.(e.pointerId);
    setDrag(k);
  };
  const onMove = (e: ReactPointerEvent) => {
    if (!drag || readOnly) return;
    const f = fracFromClientX(e.clientX);
    switch (drag) {
      case "searchStart": {
        const b = fileToSearch(f);
        onSearchChange(Math.min(b, searchEndFrac - 0.01), searchEndFrac);
        break;
      }
      case "searchEnd": {
        const b = fileToSearch(f);
        onSearchChange(searchStartFrac, Math.max(b, searchStartFrac + 0.01));
        break;
      }
      case "loopStart":
        onLoopManualChange(true);
        onLoopChange(Math.min(f, effLoopEnd - 0.005), effLoopEnd);
        break;
      case "loopEnd":
        onLoopManualChange(true);
        onLoopChange(effLoopStart, Math.max(f, effLoopStart + 0.005));
        break;
      case "release": {
        const relFrac = Math.max(0, f - releaseStartFrac);
        onReleaseChange(Math.round(clamp(((relFrac * numSamples) / sr) * 1000, 0, releaseMaxMs)));
        break;
      }
    }
  };
  const endDrag = (e: ReactPointerEvent) => {
    if (!drag) return;
    (e.currentTarget as Element).releasePointerCapture?.(e.pointerId);
    setDrag(null);
  };

  const loopCls = loopManual ? "is-manual" : "is-auto";
  const hasRef = !!reference;

  return (
    <div
      className={`lre-editor lre-${design}${orientation === "side" ? " lre-side" : ""}`}
      data-readonly={readOnly || undefined}
    >
      <div className="lre-svg-wrap">
      <svg
        ref={svgRef}
        className="lre-svg"
        viewBox={`0 0 ${W} ${H}`}
        preserveAspectRatio="none"
        // Vertical keeps the fixed aspect ratio. Side mode drops it so the SVG
        // fills the wrapper, which flex-stretches to the controls' height.
        style={orientation === "side" ? undefined : { aspectRatio: `${W} / ${H}` }}
        onPointerMove={onMove}
        onPointerUp={endDrag}
        onPointerCancel={endDrag}
      >
        <line className="lre-axis" x1={PAD.l} y1={yOf(0)} x2={W - PAD.r} y2={yOf(0)} />

        {/* Empty state — the search window / loop / release overlays are only
            meaningful over a real waveform, so before a capture we show a hint
            instead of barren markers floating in the void. */}
        {!hasRef && (
          <text
            className="lre-empty"
            x={W / 2}
            y={PAD.t + PLOT_H / 2}
            textAnchor="middle"
            dominantBaseline="middle"
          >
            Run a Test capture to see the waveform
          </text>
        )}

        {hasRef && (
          <>
            {/* AUTO only: the search window (where the analyzer hunts for the
                loop) as a dim, draggable band. In MANUAL the operator places the
                loop directly, so the search window is irrelevant and hidden. */}
            {!loopManual && (
              <rect
                className="lre-search"
                x={xOf(searchStartFile)}
                y={PAD.t}
                width={Math.max(0, xOf(searchEndFile) - xOf(searchStartFile))}
                height={PLOT_H}
              />
            )}

            {/* captured waveform */}
            {wavePath && (
              <path className="lre-wave" d={`${wavePath} L ${xOf(1).toFixed(1)} ${yOf(0).toFixed(1)} L ${xOf(0).toFixed(1)} ${yOf(0).toFixed(1)} Z`} />
            )}

            {/* loop region — MANUAL only. AUTO is hands-off: the analyzer picks
                the loop within the search window, so the view stays clean (just
                the search band) and the detected range is reported in the
                readout. MANUAL draws the placed loop as a filled band with solid
                boundary lines you grab to drag. */}
            {loopManual && showLoop && (
              <>
                <rect
                  className={`lre-loop ${loopCls}`}
                  x={xOf(effLoopStart)}
                  y={PAD.t}
                  width={Math.max(0, xOf(effLoopEnd) - xOf(effLoopStart))}
                  height={PLOT_H}
                />
                <line className={`lre-loop-line ${loopCls}`} x1={xOf(effLoopStart)} y1={PAD.t} x2={xOf(effLoopStart)} y2={yOf(0)} />
                <line className={`lre-loop-line ${loopCls}`} x1={xOf(effLoopEnd)} y1={PAD.t} x2={xOf(effLoopEnd)} y2={yOf(0)} />
              </>
            )}

            {/* AUTO, nothing found — say so instead of faking a loop. The search
                band stays visible so the operator can move it onto a sustaining
                region (or switch to MANUAL). */}
            {noLoopFound && (
              <text
                className="lre-noloop"
                x={(xOf(searchStartFile) + xOf(searchEndFile)) / 2}
                y={PAD.t + 14}
                textAnchor="middle"
              >
                No loop found in window
              </text>
            )}

            {/* release ramp — MANUAL only, same as the loop. AUTO defaults the
                release to the full tail (shown in the readout); the draggable
                ramp + handle belong to hands-on MANUAL placement. */}
            {loopManual && (
              <line className="lre-release-ramp" x1={xOf(releaseStartFrac)} y1={PAD.t} x2={xOf(releaseEndFrac)} y2={yOf(0)} />
            )}

            {/* AUTO: drag the search-window edges. MANUAL: drag the loop handles.
                Mode-exclusive so the inactive mode's grips never linger. */}
            {!loopManual ? (
              <>
                <rect className="lre-grip" x={xOf(searchStartFile) - 6} y={PAD.t} width={12} height={PLOT_H} onPointerDown={startDrag("searchStart")} />
                <rect className="lre-grip" x={xOf(searchEndFile) - 6} y={PAD.t} width={12} height={PLOT_H} onPointerDown={startDrag("searchEnd")} />
              </>
            ) : (
              <>
                <rect className="lre-grip" x={xOf(effLoopStart) - 6} y={PAD.t} width={12} height={PLOT_H} onPointerDown={startDrag("loopStart")} />
                <rect className="lre-grip" x={xOf(effLoopEnd) - 6} y={PAD.t} width={12} height={PLOT_H} onPointerDown={startDrag("loopEnd")} />
              </>
            )}
            {loopManual && (
              <circle className="lre-handle lre-handle-release" cx={xOf(releaseEndFrac)} cy={yOf(0)} r={6} onPointerDown={startDrag("release")} />
            )}
          </>
        )}
      </svg>
      {/* Readouts overlay — values you set by dragging in the plot, shown only
          when there's a waveform to drag on (top-right corner). */}
      {hasRef && (
        <div className="lre-readouts">
          <div className="lre-ro">
            <span className="lre-ro-k">LOOP</span>
            <span className="lre-ro-v">
              {showLoop ? `${Math.round(effLoopStart * 100)}–${Math.round(effLoopEnd * 100)} %` : "—"}
            </span>
          </div>
          <div className="lre-ro">
            <span className="lre-ro-k">RELEASE</span>
            <span className="lre-ro-v">{releaseMs} ms</span>
          </div>
        </div>
      )}
      </div>

      <div className="lre-controls">
        {/* Segmented AUTO / MANUAL switch — same affordance as the SOURCE
            hardware / hosted-plugin toggle so the loop mode reads at a glance. */}
        <div className="lre-modesw" data-disabled={readOnly || undefined}>
          <button
            className={`lre-modesw-pill ${!loopManual ? "is-on" : ""}`}
            onClick={() => onLoopManualChange(false)}
          >
            AUTO LOOP
          </button>
          <button
            className={`lre-modesw-pill ${loopManual ? "is-on" : ""}`}
            onClick={() => onLoopManualChange(true)}
          >
            MANUAL
          </button>
        </div>
        {rightSlot && <div className="lre-extra">{rightSlot}</div>}
      </div>
    </div>
  );
}
