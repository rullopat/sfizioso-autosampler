import { useEffect, useState } from "react";
import "../styles/select.css";

interface Props {
  label: string;
  value: string;
  placeholder?: string;
  onCommit: (next: string) => void;
  compact?: boolean;
}

export function TextField({ label, value, placeholder, onCommit, compact }: Props) {
  const [draft, setDraft] = useState(value);

  useEffect(() => {
    setDraft(value);
  }, [value]);

  const commit = () => {
    if (draft !== value) onCommit(draft);
  };

  return (
    <div className={`text-row ${compact ? "compact" : ""}`}>
      <span className="text-row-label">{label}</span>
      <input
        className="text-row-input"
        type="text"
        value={draft}
        placeholder={placeholder}
        onChange={(e) => setDraft(e.target.value)}
        onBlur={commit}
        onKeyDown={(e) => {
          if (e.key === "Enter") (e.currentTarget as HTMLInputElement).blur();
        }}
      />
    </div>
  );
}
