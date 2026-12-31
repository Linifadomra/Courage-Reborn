import { EInputLayout } from "@/types/inputDisplay";
import type { TBoundKeys } from "@/types/inputDisplay";
import { useInputDisplay } from "@/hooks/input/useInputDisplay";
import { inputSkins } from "./inputSkins";

export interface ILiveInputsProps {
  layout: EInputLayout;
  scale: number;
  boundKeys: TBoundKeys;
}

export function LiveInputs({ layout, scale, boundKeys }: ILiveInputsProps) {
  const state = useInputDisplay();
  if (!state) return null;

  const usedLayout = state.keyboard ? EInputLayout.Keyboard : EInputLayout.Controller;
  const Skin = inputSkins[layout === EInputLayout.Auto ? usedLayout : layout];

  return <Skin state={state} scale={scale} boundKeys={boundKeys} />;
}
