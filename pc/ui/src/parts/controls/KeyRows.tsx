import type { ReactNode } from "react";
import type { TKeyCap } from "@/types/controls";
import { keyGap } from "./keyboardRows";
import "./keyRows.css";

export interface IKeyRowsProps {
  rows: readonly (readonly TKeyCap[])[];
  scale: number;
  renderKey: (keyCap: TKeyCap) => ReactNode;
}

export function KeyRows({ rows, scale, renderKey }: IKeyRowsProps) {
  return (
    <>
      {rows.map((row, rowIndex) => (
        <box key={rowIndex} className="keyRow" style={{ marginBottom: keyGap * scale }}>
          {row.map(renderKey)}
        </box>
      ))}
    </>
  );
}
