import { useCallback, useEffect, useRef, useState } from "react";
import { useSliderParam } from "@shared/hooks/useParam";
import "../styles/hslider.css";

interface Props {
  id: string;
  label: string;
  format?: (v: number) => string;
  width?: number | string;
  // Display steps on the value readout — defaults to scaled value formatting.
  // Use bipolar=true for params with a meaningful zero (input gain, etc.).
  bipolar?: boolean;
}

const SENSITIVITY = 240;

export function HSlider({ id, label, format, width, bipolar }: Props) {
  const param = useSliderParam(id, 0);
  const [drag, setDrag] = useState<{ startX: number; startNorm: number } | null>(null);
  const localRef = useRef(param.normalised);

  useEffect(() => {
    if (drag == null) localRef.current = param.normalised;
  }, [param.normalised, drag]);

  const norm = drag ? localRef.current : param.normalised;

  const onDown = useCallback(
    (e: React.PointerEvent<HTMLDivElement>) => {
      (e.currentTarget as HTMLDivElement).setPointerCapture(e.pointerId);
      localRef.current = norm;
      setDrag({ startX: e.clientX, startNorm: norm });
      param.dragStart();
    },
    [norm, param]
  );

  const onMove = useCallback(
    (e: React.PointerEvent<HTMLDivElement>) => {
      if (drag == null) return;
      const dx = e.clientX - drag.startX;
      const sens = e.shiftKey ? SENSITIVITY * 4 : SENSITIVITY;
      const next = Math.max(0, Math.min(1, drag.startNorm + dx / sens));
      localRef.current = next;
      param.setNormalised(next);
    },
    [drag, param]
  );

  const onUp = useCallback(() => {
    if (drag == null) return;
    setDrag(null);
    param.dragEnd();
  }, [drag, param]);

  const display = format ? format(param.value) : param.value.toFixed(0);

  const fillFrom = bipolar ? 50 : 0;
  const fillTo = norm * 100;
  const fillLeft = Math.min(fillFrom, fillTo);
  const fillWidth = Math.abs(fillTo - fillFrom);

  return (
    <div className="hslider" style={{ width }}>
      <span className="hslider-label">{label}</span>
      <div
        className="hslider-track"
        onPointerDown={onDown}
        onPointerMove={onMove}
        onPointerUp={onUp}
        onPointerCancel={onUp}
      >
        <div
          className="hslider-fill"
          style={{ left: `${fillLeft}%`, width: `${fillWidth}%` }}
        />
        <div className="hslider-thumb" style={{ left: `${fillTo}%` }} />
      </div>
      <span className="hslider-value">{display}</span>
    </div>
  );
}
