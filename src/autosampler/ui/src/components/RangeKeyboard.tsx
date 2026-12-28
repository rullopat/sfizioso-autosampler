import { useCallback, useRef, useState } from "react";
import { useSliderParam } from "@shared/hooks/useParam";
import { PARAM_LOW_NOTE, PARAM_HIGH_NOTE, PARAM_NOTE_STEP } from "../paramIds";
import "../styles/keyboard.css";

// MIDI range to display: C-1 (0) .. C8 (120). Matches the legacy
// SampleRangeKeyboard. The lowNote / highNote params are 0..127 but the top
// 7 notes are above any practical synth range; clamping the display to 120
// keeps the keyboard readable.
const KEY_LOW  = 0;
const KEY_HIGH = 120;
const MAX_MIDI = 127;       // param domain end

const WHITE_NOTES = new Set([0, 2, 4, 5, 7, 9, 11]);
const isWhite = (midi: number) => WHITE_NOTES.has(midi % 12);

function totalWhiteKeys(): number {
  let n = 0;
  for (let m = KEY_LOW; m <= KEY_HIGH; m++) if (isWhite(m)) n++;
  return n;
}

const TOTAL_WHITES = totalWhiteKeys();

// Count of white keys strictly before `midi`.
function whiteIndexOf(midi: number): number {
  let n = 0;
  for (let m = KEY_LOW; m < midi; m++) if (isWhite(m)) n++;
  return n;
}

// Octave-naming convention used everywhere else in this app: middle C (MIDI 60)
// = C3. Legacy SampleRangeKeyboard uses the same offset.
function midiToName(midi: number): string {
  const names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
  const octave = Math.floor(midi / 12) - 2;
  return names[midi % 12] + octave;
}

interface Props {
  width?: number;
  height?: number;
}

type DragMode = "none" | "left" | "right" | "body";

export function RangeKeyboard({ width = 1140, height = 130 }: Props) {
  const low  = useSliderParam(PARAM_LOW_NOTE,  36);
  const high = useSliderParam(PARAM_HIGH_NOTE, 95);
  const step = useSliderParam(PARAM_NOTE_STEP,  6);

  const lowMidi  = Math.round(low.value);
  const highMidi = Math.round(high.value);
  const stepSemis = Math.max(1, Math.round(step.value));

  // Layout regions
  const bracketH  = 22;
  const labelH    = 14;
  const keysY     = bracketH;
  const keysH     = height - bracketH - labelH;
  const labelY    = height - labelH;
  const whiteW    = width / TOTAL_WHITES;
  const blackW    = whiteW * 0.62;
  const blackH    = keysH * 0.62;

  // ---- Drag state ----
  const svgRef = useRef<SVGSVGElement | null>(null);
  const dragRef = useRef<{ mode: DragMode; anchorMidi: number; anchorLow: number; anchorHigh: number } | null>(null);
  const [dragging, setDragging] = useState<DragMode>("none");

  const setLow  = (m: number) => low.setNormalised(clamp01(m / MAX_MIDI));
  const setHigh = (m: number) => high.setNormalised(clamp01(m / MAX_MIDI));

  const noteAtClientX = useCallback((clientX: number): number => {
    if (!svgRef.current) return lowMidi;
    const rect = svgRef.current.getBoundingClientRect();
    const px = clientX - rect.left;
    // Convert pixel x within rect to viewBox x. preserveAspectRatio="none"
    // gives a uniform horizontal scale.
    const vx = (px / rect.width) * width;
    return xToMidi(vx, whiteW, blackW);
  }, [lowMidi, whiteW, blackW, width]);

  const onPointerDown = (mode: DragMode) => (e: React.PointerEvent<SVGElement>) => {
    e.stopPropagation();
    (e.currentTarget as Element).setPointerCapture(e.pointerId);
    const anchorMidi = noteAtClientX(e.clientX);
    dragRef.current = { mode, anchorMidi, anchorLow: lowMidi, anchorHigh: highMidi };
    setDragging(mode);
    low.dragStart();
    high.dragStart();
  };

  const onPointerMove = (e: React.PointerEvent<SVGElement>) => {
    const d = dragRef.current;
    if (!d) return;
    const m = noteAtClientX(e.clientX);
    switch (d.mode) {
      case "left":
        setLow(clamp(m, KEY_LOW, d.anchorHigh));
        break;
      case "right":
        setHigh(clamp(m, d.anchorLow, KEY_HIGH));
        break;
      case "body": {
        const delta = m - d.anchorMidi;
        const span = d.anchorHigh - d.anchorLow;
        const newLow = clamp(d.anchorLow + delta, KEY_LOW, KEY_HIGH - span);
        setLow(newLow);
        setHigh(newLow + span);
        break;
      }
      default: break;
    }
  };

  const onPointerUp = (e: React.PointerEvent<SVGElement>) => {
    (e.currentTarget as Element).releasePointerCapture(e.pointerId);
    dragRef.current = null;
    setDragging("none");
    low.dragEnd();
    high.dragEnd();
  };

  // ---- Geometry of every key ----
  type Key = { midi: number; x: number; w: number; h: number; white: boolean };
  const whites: Key[] = [];
  const blacks: Key[] = [];
  for (let m = KEY_LOW; m <= KEY_HIGH; m++) {
    if (isWhite(m)) {
      whites.push({ midi: m, x: whiteIndexOf(m) * whiteW, w: whiteW, h: keysH, white: true });
    } else {
      const cx = whiteIndexOf(m) * whiteW;
      blacks.push({ midi: m, x: cx - blackW / 2, w: blackW, h: blackH, white: false });
    }
  }

  // Notes that will actually be captured. Highlight intensifies vs the
  // dim "in-range" tint so the operator sees the sampling grid at a glance.
  const isSampled = (m: number) =>
    m >= lowMidi && m <= highMidi && ((m - lowMidi) % stepSemis) === 0;

  const inRange = (m: number) => m >= lowMidi && m <= highMidi;

  // ---- Bracket geometry ----
  const lowKey  = [...whites, ...blacks].find(k => k.midi === lowMidi);
  const highKey = [...whites, ...blacks].find(k => k.midi === highMidi);
  const bracketLeftX  = lowKey  ? lowKey.x : 0;
  const bracketRightX = highKey ? highKey.x + highKey.w : width;
  const bracketW = Math.max(0, bracketRightX - bracketLeftX);

  const handleHotW = 14;          // touchable handle width
  const handleVisW = 4;            // drawn handle width
  const showLabel = bracketW > 130;

  return (
    <svg
      ref={svgRef}
      className={`range-keyboard ${dragging !== "none" ? "is-dragging" : ""}`}
      viewBox={`0 0 ${width} ${height}`}
      width="100%"
      height={height}
      preserveAspectRatio="none"
      shapeRendering="crispEdges"
      onPointerMove={onPointerMove}
      onPointerUp={onPointerUp}
    >
      {/* ---- Bracket (above keys) ---- */}
      <rect
        x={bracketLeftX}
        y={2}
        width={bracketW}
        height={bracketH - 4}
        rx={3}
        fill="var(--accent)"
        opacity={0.92}
        style={{ filter: "drop-shadow(0 0 6px var(--accent-glow))", cursor: "grab" }}
        onPointerDown={onPointerDown("body")}
      />
      {showLabel && (
        <text
          x={bracketLeftX + bracketW / 2}
          y={bracketH / 2 + 4}
          textAnchor="middle"
          fontSize={10}
          fill="#fff"
          fontWeight={600}
          letterSpacing={2}
          style={{ pointerEvents: "none" }}
        >
          SAMPLE NOTE RANGE
        </text>
      )}
      {/* Handles. Hot zone is a wider transparent rect; visible part is a
          narrow white sliver inside. */}
      <rect
        x={bracketLeftX - handleHotW / 2}
        y={0}
        width={handleHotW}
        height={bracketH}
        fill="transparent"
        style={{ cursor: "ew-resize" }}
        onPointerDown={onPointerDown("left")}
      />
      <rect
        x={bracketLeftX + 2}
        y={5}
        width={handleVisW}
        height={bracketH - 10}
        fill="#fff"
        opacity={0.85}
        style={{ pointerEvents: "none" }}
      />
      <rect
        x={bracketRightX - handleHotW / 2}
        y={0}
        width={handleHotW}
        height={bracketH}
        fill="transparent"
        style={{ cursor: "ew-resize" }}
        onPointerDown={onPointerDown("right")}
      />
      <rect
        x={bracketRightX - 2 - handleVisW}
        y={5}
        width={handleVisW}
        height={bracketH - 10}
        fill="#fff"
        opacity={0.85}
        style={{ pointerEvents: "none" }}
      />

      {/* ---- White keys ---- */}
      {whites.map((k) => (
        <rect
          key={k.midi}
          x={k.x}
          y={keysY}
          width={k.w}
          height={k.h}
          fill={
            isSampled(k.midi)
              ? "#ff8a6b"
              : inRange(k.midi)
              ? "#f4d2c5"
              : "#d6d8de"
          }
          stroke="#0a0b0e"
          strokeWidth={0.5}
        />
      ))}

      {/* ---- Black keys on top ---- */}
      {blacks.map((k) => (
        <rect
          key={k.midi}
          x={k.x}
          y={keysY}
          width={k.w}
          height={k.h}
          fill={
            isSampled(k.midi)
              ? "var(--accent)"
              : inRange(k.midi)
              ? "#5a2a1f"
              : "#16191e"
          }
          stroke="#0a0b0e"
          strokeWidth={0.5}
        />
      ))}

      {/* ---- Octave labels under each C ---- */}
      {whites
        .filter((k) => k.midi % 12 === 0)
        .map((k) => (
          <text
            key={k.midi}
            x={k.x + k.w / 2}
            y={labelY + labelH - 3}
            textAnchor="middle"
            fontSize={9}
            fill="var(--text-3)"
            letterSpacing={0.5}
            style={{ pointerEvents: "none" }}
          >
            {midiToName(k.midi)}
          </text>
        ))}
    </svg>
  );
}

function clamp(v: number, lo: number, hi: number): number {
  return Math.max(lo, Math.min(hi, v));
}

function clamp01(v: number): number {
  return Math.max(0, Math.min(1, v));
}

// Pixel-x → midi note. Black keys are tested first because they sit on top
// of whites; matching legacy SampleRangeKeyboard::noteAtX.
function xToMidi(x: number, whiteW: number, blackW: number): number {
  // Black keys
  for (let m = KEY_LOW; m <= KEY_HIGH; m++) {
    if (isWhite(m)) continue;
    const cx = whiteIndexOf(m) * whiteW;
    const left = cx - blackW / 2;
    const right = cx + blackW / 2;
    if (x >= left && x < right) return m;
  }
  // Whites
  for (let m = KEY_LOW; m <= KEY_HIGH; m++) {
    if (!isWhite(m)) continue;
    const left = whiteIndexOf(m) * whiteW;
    if (x >= left && x < left + whiteW) return m;
  }
  if (x < 0) return KEY_LOW;
  return KEY_HIGH;
}
