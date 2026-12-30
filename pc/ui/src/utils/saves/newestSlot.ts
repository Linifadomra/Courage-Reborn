import type { TSaveFile, TSaveSlot } from "@/types/saves";

export function newestSlot(files: readonly TSaveFile[]): TSaveSlot | null {
  let latest: TSaveSlot | null = null;
  for (const file of files) {
    for (const slot of file.slots) {
      if (slot.empty || slot.missingMods.length > 0) continue;

      if (!latest || (slot.lastPlayedISO ?? "") > (latest.lastPlayedISO ?? "")) latest = slot;
    }
  }

  return latest;
}
