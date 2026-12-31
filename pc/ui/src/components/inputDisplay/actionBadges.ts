import { EPadAction } from "@/types/inputDisplay";
import type { TActionBadge } from "@/types/inputDisplay";
import { padColors } from "@/parts/controls/padColors";
import { displayColors } from "./displayColors";

const { green, red, yellow, purple } = padColors;
const { silver } = displayColors;
const arrows = { up: "\u2191", down: "\u2193", left: "\u2190", right: "\u2192" };

const round = (label: string, color: string): TActionBadge => ({ label, color, square: false });
const square = (label: string, color: string): TActionBadge => ({ label, color, square: true });

export const actionBadges: Readonly<Record<EPadAction, TActionBadge>> = {
  [EPadAction.A]: round("A", green),
  [EPadAction.B]: round("B", red),
  [EPadAction.X]: round("X", silver),
  [EPadAction.Y]: round("Y", silver),
  [EPadAction.L]: round("L", silver),
  [EPadAction.R]: round("R", silver),
  [EPadAction.Z]: round("Z", purple),
  [EPadAction.Start]: round("ST", silver),
  [EPadAction.DPadUp]: square(arrows.up, silver),
  [EPadAction.DPadDown]: square(arrows.down, silver),
  [EPadAction.DPadLeft]: square(arrows.left, silver),
  [EPadAction.DPadRight]: square(arrows.right, silver),
  [EPadAction.StickUp]: round(arrows.up, silver),
  [EPadAction.StickDown]: round(arrows.down, silver),
  [EPadAction.StickLeft]: round(arrows.left, silver),
  [EPadAction.StickRight]: round(arrows.right, silver),
  [EPadAction.CStickUp]: round(arrows.up, yellow),
  [EPadAction.CStickDown]: round(arrows.down, yellow),
  [EPadAction.CStickLeft]: round(arrows.left, yellow),
  [EPadAction.CStickRight]: round(arrows.right, yellow),
};
