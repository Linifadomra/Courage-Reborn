import { creactDocument } from "@getcreact/creact";
import type { TScreenText } from "@/types/narration";
import { elementText } from "./elementText";

export function readScreen(): TScreenText {
  const visible = creactDocument.querySelectorAll('[aria-selected="true"], [aria-live]').filter((element) => element.closest('[aria-hidden="true"]') === null);
  const selected = visible.filter((element) => element.getAttribute("aria-selected") === "true");
  const focus = selected.filter((element) => !element.parentElement?.closest('[aria-selected="true"]')).at(-1) ?? null;
  const spoken = visible.filter((element) => element === focus || element.getAttribute("aria-live") !== null);

  return { focus, parts: new Map(spoken.map((element) => [element, elementText(element, element !== focus)])) };
}
