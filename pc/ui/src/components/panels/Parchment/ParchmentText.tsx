import type { ReactNode } from "react";
import { EParchmentTone } from "@/types/panels";
import { useParchmentScale } from "./parchmentScale";

export interface IParchmentTextProps {
  tone?: EParchmentTone.Plain | EParchmentTone.Note;
  small?: boolean;
  label?: string;
  children: ReactNode;
}

export function ParchmentText({ tone = EParchmentTone.Plain, small = false, label, children }: IParchmentTextProps) {
  const { width, bodyFont, smallFont, gap } = useParchmentScale();
  const fontSize = small || tone === EParchmentTone.Note ? smallFont : bodyFont;

  return (
    <text
      className={tone === EParchmentTone.Note ? "parchmentNote" : "parchmentText"}
      aria-live="polite"
      aria-label={label}
      style={{ fontSize, width, lineHeight: `${Math.round(fontSize * 1.45)}px`, marginBottom: gap }}
    >
      {children}
    </text>
  );
}
