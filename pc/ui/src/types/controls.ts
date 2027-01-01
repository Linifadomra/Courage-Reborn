import type { EPadAction } from "./inputDisplay";
import type { TBox } from "./layout";

export type TKeyCap = {
  cap: string;
  name: string;
  units: number;
};

export type TShape = {
  d: string;
  fill: string;
  stroke: string;
  strokeWidth: number;
};

export type TOutline = {
  path: string;
  box: TBox;
};

export type TPadButton = {
  action: EPadAction;
  color: string;
  outline: TOutline;
};

export type TPadStick = {
  x: number;
  y: number;
  color: string;
  gate: TOutline;
  knob: TOutline;
  reach: number;
  up: EPadAction;
  down: EPadAction;
  left: EPadAction;
  right: EPadAction;
};
