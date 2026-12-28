import { ReactNode } from "react";
import "../styles/section.css";

interface Props {
  title: string;
  children: ReactNode;
  rightSlot?: ReactNode;
}

export function Section({ title, children, rightSlot }: Props) {
  return (
    <section className="section">
      <header className="section-header">
        <span className="section-title">{title}</span>
        <span className="section-rule" />
        {rightSlot && <span className="section-right">{rightSlot}</span>}
      </header>
      <div className="section-body">{children}</div>
    </section>
  );
}
