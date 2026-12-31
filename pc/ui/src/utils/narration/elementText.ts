import type { CrElement } from "@getcreact/creact";

export function elementText(element: CrElement, skipControls: boolean): string[] {
  if (element.getAttribute("aria-hidden") === "true") return [];

  const label = element.getAttribute("aria-label");
  const checked = element.getAttribute("aria-checked");
  const children = element.children;
  const read = children.filter((child) => !skipControls || child.getAttribute("aria-selected") === null);
  const own = children.length > 0 ? read.flatMap((child) => elementText(child, skipControls)) : [element.textContent.trim() || element.value || element.placeholder];
  const spoken = (label === null ? own : [label]).filter((part) => part !== "");

  return checked === null ? spoken : [...spoken, checked === "true" ? "On" : "Off"];
}
