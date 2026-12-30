import { EPauseZone } from "@/types/pause";
import type { TPauseEntries, TPauseEntry, TPauseFocus } from "@/types/pause";

export function focusedPauseEntry(focus: TPauseFocus, entries: TPauseEntries): TPauseEntry | undefined {
  if (focus.zone === EPauseZone.More) return entries.more[focus.index];
  if (focus.zone === EPauseZone.Bottom) return entries.bottom[focus.index];

  return entries.main[focus.index];
}
