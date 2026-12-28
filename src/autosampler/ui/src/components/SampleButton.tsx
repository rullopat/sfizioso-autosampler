import "../styles/sample-button.css";

interface Props {
  phase: string;     // "idle" | "running" | "cancelling" | "completed" | "cancelled" | "failed"
  onStart: () => void;
  onCancel: () => void;
  disabled?: boolean;
}

export function SampleButton({ phase, onStart, onCancel, disabled }: Props) {
  const isActive = phase === "running" || phase === "cancelling";
  const label = isActive
    ? phase === "cancelling"
      ? "STOPPING…"
      : "STOP"
    : "SAMPLE";

  const click = () => (isActive ? onCancel() : onStart());

  return (
    <button
      className={`sample-button ${isActive ? "is-active" : ""}`}
      onClick={click}
      disabled={disabled}
    >
      <span className="sample-button-label">{label}</span>
    </button>
  );
}
