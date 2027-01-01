import type { TPadStick } from "@/types/controls";
import type { TStickPosition } from "@/types/inputDisplay";
import { stickLabelFont } from "./controllerLayout";
import { PadPart } from "./PadPart";

export interface IPadStickProps {
  stick: TPadStick;
  position: TStickPosition;
  label?: string;
  unit: number;
}

export function PadStick({ stick, position, label, unit }: IPadStickProps) {
  const { knob, color, reach } = stick;
  const { x, y } = position;

  return <PadPart outline={knob} color={color} lit={x !== 0 || y !== 0} moveX={x * reach} moveY={-y * reach} label={label} labelFont={stickLabelFont} unit={unit} />;
}
