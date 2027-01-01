import type { CrElement } from "@getcreact/creact";
import { controlSelector, silentTextSelector, textOverrides, toggledOnSelector, toggleSelector } from "./menuRules";

export function elementText(element: CrElement, skipControls: boolean): string[] {
  if (element.matches(silentTextSelector)) return [];

  const label = element.getAttribute("aria-label") ?? textOverrides[element.className.split(" ")[0] ?? ""]?.(element);
  const checked = element.getAttribute("aria-checked") ?? (element.matches(toggleSelector) ? String(element.matches(toggledOnSelector)) : null);
  const children = element.children;
  const readable = children.filter((child) => !skipControls || !child.matches(controlSelector));
  const text = children.length > 0 ? readable.flatMap((child) => elementText(child, skipControls)) : [element.textContent.trim() || element.value || element.placeholder];
  const spoken = (label === undefined ? text : [label]).filter((part) => part !== "");

  return checked === null ? spoken : [...spoken, checked === "true" ? "On" : "Off"];
}
