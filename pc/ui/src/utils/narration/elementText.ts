import type { CrElement } from "@getcreact/creact";

export function elementText(element: CrElement): string[] {
  if (element.getAttribute("aria-hidden") === "true") return [];

  const label = element.getAttribute("aria-label");
  const checked = element.getAttribute("aria-checked");
  const children = element.children;
  const parts = label !== null ? [label] : children.length > 0 ? children.flatMap(elementText) : [element.textContent.trim()];
  const spoken = parts.filter((part) => part !== "");

  return checked === null ? spoken : [...spoken, checked === "true" ? "On" : "Off"];
}
