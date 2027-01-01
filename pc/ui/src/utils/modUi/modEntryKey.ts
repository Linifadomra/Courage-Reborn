import type { TModItemTarget } from "@/types/modUi";

export function modEntryKey(entry: { key: string; modItem?: TModItemTarget }): string {
  if (!entry.modItem) return entry.key;

  return `${entry.key}:${entry.modItem.modId}:${entry.modItem.itemId}`;
}
