import { useComboBoxParam } from "@shared/hooks/useParam";
import "../styles/select.css";

interface Props {
  id: string;
  label: string;
  fallbackOptions?: string[];
  // Optional reordering of displayed options. Each entry is an index into the
  // underlying choices array — useful when the legacy editor displayed items
  // in a non-array order (e.g. velocityResponse: Exp3, Exp2, Exp1, Linear,
  // Log1, Log2, Log3) but we don't want to change the C++ StringArray (which
  // would break existing saved sessions because APVTS persists the index).
  displayOrder?: number[];
}

export function ChoiceSelect({ id, label, fallbackOptions, displayOrder }: Props) {
  const param = useComboBoxParam(id, 0);
  const options = param.choices.length > 0 ? param.choices : (fallbackOptions ?? []);
  const order = displayOrder ?? options.map((_, i) => i);

  return (
    <div className="choice-row">
      <span className="choice-label">{label}</span>
      <select
        className="choice-select"
        value={param.index}
        onChange={(e) => param.setIndex(Number(e.target.value))}
      >
        {order.map((origIdx) => (
          <option key={origIdx} value={origIdx}>
            {options[origIdx]}
          </option>
        ))}
      </select>
    </div>
  );
}
