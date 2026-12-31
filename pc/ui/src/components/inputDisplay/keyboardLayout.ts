import type { TPanelSize } from "@/types/inputDisplay";
import { keyboardRows, keyboardUnits, keyGap, keyUnit } from "@/parts/controls/keyboardRows";

export const keyboardShare = 0.9;
export const platePad = 14;
export const plateRadius = 14;
export const sideUnits = 5.25;
export const sideRight = platePad - keyGap;

const arrowRow = keyboardRows.length - 1;

export const boardWidth = keyboardUnits * keyUnit;

export function keyboardSize(extraRows: number): TPanelSize {
  const rows = extraRows + keyboardRows.length;

  return { width: boardWidth - keyGap + platePad * 2, height: rows * keyUnit - keyGap + platePad * 2 };
}

export function sideTop(extraRows: number): number {
  return platePad + (extraRows + arrowRow) * keyUnit;
}
