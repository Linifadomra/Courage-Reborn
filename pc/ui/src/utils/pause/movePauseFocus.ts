import { EMenuKey } from "@/types/input";
import { EPauseZone } from "@/types/pause";
import type { TPauseEntries, TPauseFocus } from "@/types/pause";
import { pauseExitIndex, pauseForceRespawnIndex, pauseTitleIndex } from "@/parts/pause/pauseItems";

export function movePauseFocus(focus: TPauseFocus, key: EMenuKey, entries: TPauseEntries): TPauseFocus {
  const { zone, index } = focus;

  if (zone === EPauseZone.More) {
    if (key === EMenuKey.Up) return { zone, index: Math.max(0, index - 1) };
    if (key === EMenuKey.Down) return { zone, index: Math.min(entries.more.length - 1, index + 1) };

    return focus;
  }

  if (zone === EPauseZone.Bottom) {
    const lastMain = { zone: EPauseZone.Main, index: entries.main.length - 1 };

    if (index === pauseForceRespawnIndex) {
      if (key === EMenuKey.Up) return lastMain;
      if (key === EMenuKey.Down) return { zone, index: pauseExitIndex };
      if (key === EMenuKey.Left) return { zone, index: pauseTitleIndex };

      return focus;
    }

    if (key === EMenuKey.Up) return index === pauseExitIndex ? { zone, index: pauseForceRespawnIndex } : lastMain;
    if (key === EMenuKey.Left) return { zone, index: pauseTitleIndex };
    if (key === EMenuKey.Right) return { zone, index: pauseExitIndex };

    return focus;
  }

  if (key === EMenuKey.Up) return { zone, index: Math.max(0, index - 1) };
  if (key === EMenuKey.Down) return index + 1 < entries.main.length ? { zone, index: index + 1 } : { zone: EPauseZone.Bottom, index: pauseForceRespawnIndex };

  return focus;
}
