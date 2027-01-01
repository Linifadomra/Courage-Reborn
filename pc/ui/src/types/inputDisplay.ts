import type { ComponentType } from "react";

export enum EPadAction {
  A = 0,
  B = 1,
  X = 2,
  Y = 3,
  L = 4,
  R = 5,
  Z = 6,
  Start = 7,
  DPadUp = 8,
  DPadDown = 9,
  DPadLeft = 10,
  DPadRight = 11,
  StickUp = 12,
  StickDown = 13,
  StickLeft = 14,
  StickRight = 15,
  CStickUp = 16,
  CStickDown = 17,
  CStickLeft = 18,
  CStickRight = 19,
}

export enum EInputLayout {
  Auto = 0,
  Controller = 1,
  Keyboard = 2,
}

export enum EDisplayCorner {
  TopLeft = 0,
  TopRight = 1,
  BottomLeft = 2,
  BottomRight = 3,
}

export type TStickPosition = {
  x: number;
  y: number;
};

export type TInputDisplayState = {
  held: readonly EPadAction[];
  keys: readonly string[];
  stick: TStickPosition;
  cStick: TStickPosition;
  triggerL: number;
  triggerR: number;
  keyboard: boolean;
};

export type TBoundKeys = ReadonlyMap<string, readonly EPadAction[]>;

export type TActionBadge = {
  label: string;
  color: string;
  square: boolean;
};

export type TPanelSize = {
  width: number;
  height: number;
};

export type TInputSkinProps = {
  state: TInputDisplayState;
  scale: number;
  boundKeys: TBoundKeys;
};

export type TInputSkin = ComponentType<TInputSkinProps>;

export type TCornerPlacement = {
  left?: number;
  right?: number;
  top?: number;
  bottom?: number;
};
