import type { TKeyCap } from "@/types/controls";
import { drawnKeys } from "@/parts/controls/keyboardRows";
import { extraKey } from "./extraKey";

export function extraKeyRows(names: readonly string[], rowUnits: number): TKeyCap[][] {
  const keys = names.filter((name) => !drawnKeys.has(name)).map(extraKey);
  const rows: TKeyCap[][] = [];
  let used = rowUnits;

  for (const key of keys) {
    if (used + key.units > rowUnits) {
      rows.push([]);
      used = 0;
    }
    rows[rows.length - 1]?.push(key);
    used += key.units;
  }

  return rows;
}
