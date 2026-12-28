import { useToggleParam } from "@shared/hooks/useParam";
import "../styles/toggle.css";

interface Props {
  id: string;
  label: string;
}

export function Toggle({ id, label }: Props) {
  const t = useToggleParam(id, false);
  return (
    <div className="toggle-row">
      <span className="toggle-label">{label}</span>
      <button
        className={`toggle-pill ${t.value ? "is-on" : ""}`}
        onClick={() => t.setValue(!t.value)}
        aria-pressed={t.value}
      >
        <span className="toggle-knob" />
      </button>
    </div>
  );
}
