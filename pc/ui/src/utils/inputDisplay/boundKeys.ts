import { EPadAction } from "@/types/inputDisplay";
import type { TBoundKeys } from "@/types/inputDisplay";
import type { TSettingValues } from "@/types/settings";
import { isKeyboardName } from "./isKeyboardName";

const slots = [0, 1];
const lastAction = EPadAction.CStickRight;

export function boundKeys(values: TSettingValues): TBoundKeys {
  const keys = new Map<string, readonly EPadAction[]>();

  for (let action = EPadAction.A; action <= lastAction; action++) {
    for (const slot of slots) {
      const name: string = String(values[`rebind.${action}.${slot}`] ?? "");
      const actions: readonly EPadAction[] = keys.get(name) ?? [];
      if (isKeyboardName(name) && !actions.includes(action)) keys.set(name, [...actions, action]);
    }
  }

  return keys;
}
