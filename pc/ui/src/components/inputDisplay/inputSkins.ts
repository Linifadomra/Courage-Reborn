import { EInputLayout } from "@/types/inputDisplay";
import type { TInputSkin } from "@/types/inputDisplay";
import { ControllerSkin } from "./ControllerSkin";
import { KeyboardSkin } from "./KeyboardSkin";

export const inputSkins: Readonly<Record<EInputLayout.Controller | EInputLayout.Keyboard, TInputSkin>> = {
  [EInputLayout.Controller]: ControllerSkin,
  [EInputLayout.Keyboard]: KeyboardSkin,
};
