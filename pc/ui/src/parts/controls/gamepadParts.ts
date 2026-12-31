import { EPadAction } from "@/types/inputDisplay";
import type { TPadButton, TPadStick } from "@/types/controls";
import type { TBox } from "@/types/layout";
import { arcOutline } from "@/utils/controls/arcOutline";
import { circleOutline } from "@/utils/controls/circleOutline";
import { crossOutline } from "@/utils/controls/crossOutline";
import { octagonOutline } from "@/utils/controls/octagonOutline";
import { pillOutline } from "@/utils/controls/pillOutline";
import { rectangleOutline } from "@/utils/controls/rectangleOutline";
import { padColors } from "./padColors";

export const gamepadBox: TBox = { left: 6, top: 6, width: 52, height: 46 };

// GameCube controller outline from Kenney's "Input Prompts" pack (CC0): https://kenney.nl/assets/input-prompts
export const gamepadBody = "M32 13.5 Q38.55 13.55 44.9 15.7 46.5 14.9 48.65 15.7 50.7 16.5 51.3 18.7 55.3 21.1 55.55 26.6 L55.95 38.8 Q56.25 47.05 54.8 49.05 53.35 51 51.55 50.35 49.3 49.3 48.85 45.95 48 38.55 46.8 36.75 46.1 40.75 42.35 42.5 38.55 44.3 35.65 41.45 33.2 38.75 33.95 34.95 34.5 33 35.95 31.9 37.2 31 37.35 29.9 L32 29.45 26.65 29.9 Q26.8 31 28 31.9 29.5 33 30 34.95 30.8 38.75 28.35 41.45 25.45 44.3 21.65 42.5 17.9 40.75 17.2 36.75 16 38.55 15.15 45.95 14.7 49.3 12.45 50.35 10.65 51 9.2 49.05 7.75 47.05 8.05 38.8 L8.45 26.6 Q8.7 21.1 12.7 18.7 13.3 16.5 15.35 15.7 17.5 14.9 19.1 15.7 25.45 13.55 32 13.5 Z";

export const lineWidth = 0.35;
export const bodyLineWidth = 0.3;

const { grey, green, red, yellow, purple } = padColors;

function stick(x: number, y: number, gate: number, color: string): Omit<TPadStick, "up" | "down" | "left" | "right"> {
  const knob = (gate * 27) / 40;

  return { x, y, color, gate: octagonOutline(x, y, gate), knob: circleOutline(x, y, knob), reach: gate - knob };
}

export const leftTrigger: TPadButton = { action: EPadAction.L, color: grey, outline: pillOutline(13, 8.6, 11, 2.6) };
export const rightTrigger: TPadButton = { action: EPadAction.R, color: grey, outline: pillOutline(40, 8.6, 11, 2.6) };
export const zButton: TPadButton = { action: EPadAction.Z, color: purple, outline: pillOutline(43, 12, 8, 1.8) };

export const mainStick: TPadStick = {
  ...stick(18, 25, 4.8, grey),
  up: EPadAction.StickUp,
  down: EPadAction.StickDown,
  left: EPadAction.StickLeft,
  right: EPadAction.StickRight,
};

export const cStick: TPadStick = {
  ...stick(40, 37, 4.2, yellow),
  up: EPadAction.CStickUp,
  down: EPadAction.CStickDown,
  left: EPadAction.CStickLeft,
  right: EPadAction.CStickRight,
};

const cross = { x: 24, y: 37, reach: 3.7, half: 1.25 };
const armLength = cross.reach - cross.half;
const armWidth = cross.half * 2;

export const crossShape = crossOutline(cross.x, cross.y, cross.reach, cross.half);

export const crossArms: readonly TPadButton[] = [
  { action: EPadAction.DPadUp, color: grey, outline: rectangleOutline(cross.x - cross.half, cross.y - cross.reach, armWidth, armLength) },
  { action: EPadAction.DPadDown, color: grey, outline: rectangleOutline(cross.x - cross.half, cross.y + cross.half, armWidth, armLength) },
  { action: EPadAction.DPadLeft, color: grey, outline: rectangleOutline(cross.x - cross.reach, cross.y - cross.half, armLength, armWidth) },
  { action: EPadAction.DPadRight, color: grey, outline: rectangleOutline(cross.x + cross.half, cross.y - cross.half, armLength, armWidth) },
];

export const faceButtons: readonly TPadButton[] = [
  { action: EPadAction.Start, color: grey, outline: circleOutline(32, 25, 1.5) },
  { action: EPadAction.A, color: green, outline: circleOutline(46, 24, 3.1) },
  { action: EPadAction.B, color: red, outline: circleOutline(39.8, 28, 1.9) },
  { action: EPadAction.X, color: grey, outline: arcOutline(46, 24, 6.3, 1.9, -22, 26) },
  { action: EPadAction.Y, color: grey, outline: arcOutline(46, 24, 6.3, 1.9, 222, 270) },
];
