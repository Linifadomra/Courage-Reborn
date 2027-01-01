import { creactDocument } from "@getcreact/creact";
import type { TScreenText } from "./types";
import { elementText } from "./elementText";
import { focusedControlSelector } from "./menuRules";
import { spokenTextSelector } from "./spokenTextSelector";

export function readScreen(): TScreenText {
  const visible = creactDocument.querySelectorAll(`${focusedControlSelector}, ${spokenTextSelector}`).filter((element) => element.closest(".pageFrame")?.offsetWidth !== 0);
  const focus = visible.filter((element) => element.matches(focusedControlSelector) && !element.parentElement?.closest(focusedControlSelector)).at(-1) ?? null;
  const spoken = visible.filter((element) => element === focus || element.matches(spokenTextSelector));

  return { focus, parts: new Map(spoken.map((element) => [element, elementText(element, element !== focus)])) };
}
