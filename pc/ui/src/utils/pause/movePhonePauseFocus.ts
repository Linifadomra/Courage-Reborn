import { EMenuKey } from "@/types/input";
import { EPauseZone } from "@/types/pause";
import type { TPauseEntries, TPauseFocus, TPauseGridCell } from "@/types/pause";
import { movePauseFocus } from "./movePauseFocus";

function cellOf({ zone, index }: TPauseFocus, gridCount: number, bottomRow: number): TPauseGridCell {
  if (zone === EPauseZone.Bottom) return { row: bottomRow, column: index, span: false };
  if (index === 0) return { row: 0, column: 0, span: true };

  const position = index - 1;
  return { row: 1 + Math.floor(position / 2), column: position % 2, span: position === gridCount - 1 && position % 2 === 0 };
}

function focusAt(row: number, column: number, gridCount: number, bottomRow: number, bottomCount: number): TPauseFocus | null {
  if (row === 0) return { zone: EPauseZone.Main, index: 0 };
  if (row === bottomRow) return column >= 0 && column < bottomCount ? { zone: EPauseZone.Bottom, index: column } : null;

  const position = (row - 1) * 2 + column;
  return position < gridCount ? { zone: EPauseZone.Main, index: position + 1 } : null;
}

export function movePhonePauseFocus(focus: TPauseFocus, key: EMenuKey, entries: TPauseEntries): TPauseFocus {
  if (focus.zone === EPauseZone.More) return movePauseFocus(focus, key, entries);

  const gridCount = entries.main.length - 1;
  const bottomRow = Math.ceil(gridCount / 2) + 1;
  const bottomCount = entries.bottom.length;
  const cell = cellOf(focus, gridCount, bottomRow);
  const at = (row: number, column: number): TPauseFocus | null => focusAt(row, column, gridCount, bottomRow, bottomCount);

  if (key === EMenuKey.Up || key === EMenuKey.Down) {
    const row = cell.row + (key === EMenuKey.Up ? -1 : 1);
    if (row < 0 || row > bottomRow) return focus;

    const column = cell.span ? 0 : Math.min(cell.column, 1);
    return at(row, column) ?? at(row, 0) ?? focus;
  }

  if (cell.span) return focus;
  if (key === EMenuKey.Left) return at(cell.row, cell.column - 1) ?? focus;
  if (key === EMenuKey.Right) return at(cell.row, cell.column + 1) ?? focus;

  return focus;
}
