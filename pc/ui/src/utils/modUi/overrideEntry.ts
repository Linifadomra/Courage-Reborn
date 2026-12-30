import type { TModItemTarget, TModOverride } from "@/types/modUi";

type TOverridableEntry = {
  label: string;
  hint?: string;
  modItem?: TModItemTarget;
};

export function overrideEntry<TEntry extends TOverridableEntry>(entry: TEntry, target: string, overrides: readonly TModOverride[]): TEntry {
  const override = overrides.find((candidate) => candidate.target === target);
  if (!override) return entry;

  return {
    ...entry,
    label: override.label || entry.label,
    hint: override.hint || entry.hint,
    modItem: { modId: override.modId, itemId: override.itemId },
  };
}
