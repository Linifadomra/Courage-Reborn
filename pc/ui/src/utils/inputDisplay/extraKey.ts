import type { TKeyCap } from "@/types/controls";

const letterUnits = 0.2;
const paddingUnits = 0.2;
const unitSteps = 4;

export function extraKey(name: string): TKeyCap {
  const cap = name.replace("Keypad", "Num");
  const units = Math.ceil((cap.length * letterUnits + paddingUnits) * unitSteps) / unitSteps;

  return { cap, name, units: Math.max(1, units) };
}
