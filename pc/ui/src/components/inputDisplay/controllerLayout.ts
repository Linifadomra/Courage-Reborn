import { EPadAction } from "@/types/inputDisplay";
import type { TPanelSize } from "@/types/inputDisplay";
import { gamepadBox } from "@/parts/controls/gamepadParts";

export const padUnit = 8;

export const controllerSize: TPanelSize = { width: gamepadBox.width * padUnit, height: gamepadBox.height * padUnit };

export const triggerLabelFont = 2.1;
export const stickLabelFont = 3;

export const buttonLabelFonts: Readonly<Partial<Record<EPadAction, number>>> = {
  [EPadAction.A]: 3.4,
  [EPadAction.B]: 2.3,
  [EPadAction.X]: 1.9,
  [EPadAction.Y]: 1.9,
  [EPadAction.Z]: 1.75,
  [EPadAction.Start]: 1.4,
};
