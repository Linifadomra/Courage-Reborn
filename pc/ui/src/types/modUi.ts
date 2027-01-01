import type { ComponentType } from "react";
import type { TBox } from "./layout";

export enum EModUiKind {
  Panel = "panel",
  Popup = "popup",
}

export enum EModItemScope {
  Pause = "pause",
  Main = "main",
  Both = "both",
}

export type TModItemTarget = {
  modId: string;
  itemId: string;
};

export type TModItem = TModItemTarget & {
  uiId: string;
  label: string;
  hint: string;
  scope: EModItemScope;
  icon: string;
  group: string;
  key: string;
  badge: string;
  order: number;
};

export type TModProfileStat = {
  label: string;
  value: string | number;
};

export type TModProfile = {
  modId: string;
  name?: string;
  title?: string;
  level?: number;
  xp?: number;
  xpNext?: number;
  hearts?: number;
  maxHearts?: number;
  rupees?: number;
  stats?: TModProfileStat[];
};

export type TModOverride = TModItemTarget & {
  target: string;
  label: string;
  hint: string;
};

export type TModItems = {
  items: TModItem[];
  overrides: TModOverride[];
  profiles: TModProfile[];
};

export type TModState = Record<string, unknown>;

export type TModEmit = (action: string, data?: unknown) => void;

export type TModUiProps = {
  modId: string;
  state: TModState;
  emit: TModEmit;
};

export type TModUiEntry = {
  Panel: ComponentType<TModUiProps>;
  title?: string;
};

export type TModPanel = {
  modId: string;
  title: string;
  Panel: ComponentType<TModUiProps>;
};

export type TModUiLayout = {
  width: number;
  height: number;
  scale: number;
};

export type TModPanelLayout = {
  box: TBox;
  contentWidth: number;
  contentHeight: number;
  viewWidth: number;
  barWidth: number;
  barGap: number;
  content: TModUiLayout;
};

export type TModUiInput = {
  handler: ((key: string) => void) | null;
  reveal: ((ratio: number) => void) | null;
};

export type TModUiKit = {
  input: TModUiInput;
  colors: Record<string, string>;
  fonts: Record<string, string>;
  classNames: Record<string, string>;
  styles: Record<string, Record<string, unknown>>;
  layout: TModUiLayout;
  components: Record<string, ComponentType<any>>;
};

export type TModRegister = (modId: string, entry: TModUiEntry) => void;

export type TModGlobals = typeof globalThis & {
  React?: unknown;
  __CREACT_REACT__?: unknown;
  __CR_MOD_UI__?: TModUiKit;
  __cr_mod_register?: TModRegister;
  __cr_mod_register_panel?: TModRegister;
  __cr_mod_register_popup?: TModRegister;
};

export type TLoadedModUi = {
  entry: TModUiEntry;
  state: TModState;
};

export type TModPanelState = {
  panel: TModPanel | null;
  state: TModState;
  emit: TModEmit;
  close: () => void;
};
