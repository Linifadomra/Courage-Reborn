import { ESettingKind } from "@/types/settings";
import type { TValueItem } from "@/types/settings";

export function isPressed(item: TValueItem): boolean {
  return item.kind === ESettingKind.Controls || item.kind === ESettingKind.Action;
}
