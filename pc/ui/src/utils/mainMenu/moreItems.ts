import { EMenuItem } from "@/types/mainMenu";
import type { TMenuEntry } from "@/types/mainMenu";
import { EModItemScope } from "@/types/modUi";
import type { TModItems } from "@/types/modUi";
import { morePanelItems } from "@/parts/mainMenu/panels/MorePanel";
import { overrideEntry } from "@/utils/modUi/overrideEntry";

export function moreItems({ items, overrides }: TModItems): TMenuEntry[] {
  const modEntries = items
    .filter((item) => item.scope !== EModItemScope.Pause)
    .map((item): TMenuEntry => ({
      key: EMenuItem.ModItem,
      label: item.label,
      hint: item.hint,
      modItem: { modId: item.modId, itemId: item.itemId },
    }));

  return [...morePanelItems.map((entry) => overrideEntry(entry, `main/${entry.key}`, overrides)), ...modEntries];
}
