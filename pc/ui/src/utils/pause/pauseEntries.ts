import { EModItemScope } from "@/types/modUi";
import type { TModItems } from "@/types/modUi";
import { EPauseItem } from "@/types/pause";
import type { TPauseEntries, TPauseEntry } from "@/types/pause";
import { pauseBottomItems, pauseMainItems } from "@/parts/pause/pauseItems";
import { overrideEntry } from "@/utils/modUi/overrideEntry";

export function pauseEntries({ items, overrides }: TModItems, moreItems: readonly TPauseEntry[]): TPauseEntries {
  const withOverride = (entry: TPauseEntry): TPauseEntry => overrideEntry(entry, `pause/${entry.key}`, overrides);

  const modEntries = items
    .filter((item) => item.scope !== EModItemScope.Main)
    .map((item): TPauseEntry => ({
      key: EPauseItem.ModItem,
      label: item.label,
      hint: item.hint || undefined,
      modItem: { modId: item.modId, itemId: item.itemId },
    }));

  return {
    main: [...pauseMainItems.map(withOverride), ...modEntries],
    bottom: pauseBottomItems.map(withOverride),
    more: moreItems.map(withOverride),
  };
}
