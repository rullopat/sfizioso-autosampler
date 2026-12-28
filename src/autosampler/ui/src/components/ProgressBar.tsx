import "../styles/progress.css";

interface Props {
  cellIdx: number;
  totalCells: number;
}

export function ProgressBar({ cellIdx, totalCells }: Props) {
  // Idle (no batch armed yet): render nothing — drawing the empty track left a
  // stray divider floating under the SAMPLE button. The textual status now
  // lives in the bottom status bar; here we only show the visual fill, and only
  // once a batch is running / finished.
  if (totalCells <= 0) return null;

  const pct = Math.min(100, (cellIdx / totalCells) * 100);

  return (
    <div className="progress">
      <div className="progress-track">
        <div className="progress-fill" style={{ width: `${pct}%` }} />
      </div>
    </div>
  );
}
