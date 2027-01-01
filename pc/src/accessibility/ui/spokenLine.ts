import type { TScreenText, TSpokenLine } from "./types";
import { urgentTextSelector } from "./menuRules";

export function spokenLine(before: TScreenText, after: TScreenText): TSpokenLine | null {
  const changes = [...after.parts].map(([element, parts]) => ({
    element,
    parts: element === after.focus && element !== before.focus ? parts : parts.filter((part) => !before.parts.get(element)?.includes(part)),
  }));
  const text = [...new Set(changes.flatMap((change) => change.parts))].join(", ").replace(/([.!?]), /g, "$1 ");
  if (!text) return null;

  const focusSpeaks = changes.some((change) => change.element === after.focus && change.parts.length > 0);
  const isUrgent = changes.some((change) => change.parts.length > 0 && change.element.matches(urgentTextSelector));

  return { text, interrupt: isUrgent || (focusSpeaks && (before.focus !== null || before.parts.size === 0)) };
}
