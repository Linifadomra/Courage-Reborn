import type { CrElement } from "@getcreact/creact";

export type TScreenText = {
  focus: CrElement | null;
  parts: ReadonlyMap<CrElement, readonly string[]>;
};

export type TSpokenLine = {
  text: string;
  interrupt: boolean;
};
