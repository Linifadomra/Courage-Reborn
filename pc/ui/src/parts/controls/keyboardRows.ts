import type { TKeyCap } from "@/types/controls";

export const keyUnit = 50;
export const keyGap = 5;
export const keyboardUnits = 15;

const key = (cap: string, name: string, units = 1): TKeyCap => ({ cap, name, units });
const plain = (letters: string): TKeyCap[] => [...letters].map((letter) => key(letter, letter));

export const keyboardRows: readonly (readonly TKeyCap[])[] = [
  [key("Esc", "Escape"), ...plain("1234567890-="), key("Bksp", "Backspace", 2)],
  [key("Tab", "Tab", 1.5), ...plain("QWERTYUIOP[]"), key("\\", "\\", 1.5)],
  [key("Caps", "CapsLock", 1.75), ...plain("ASDFGHJKL;'"), key("Enter", "Return", 2.25)],
  [key("Shift", "Left Shift", 2.25), ...plain("ZXCVBNM,./"), key("Shift", "Right Shift", 2.75)],
  [key("Ctrl", "Left Ctrl", 1.5), key("Alt", "Left Alt", 1.5), key("Space", "Space", 6), key("Alt", "Right Alt", 1.5), key("Ctrl", "Right Ctrl", 1.5)],
  [key("\u2190", "Left"), key("\u2191", "Up"), key("\u2193", "Down"), key("\u2192", "Right")],
];

export const drawnKeys: ReadonlySet<string> = new Set(keyboardRows.flat().map(({ name }) => name));
