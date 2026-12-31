import type { TOutline, TShape } from "@/types/controls";
import { lineWidth } from "./gamepadParts";
import { padColors } from "./padColors";

export function partShape(outline: TOutline, color: string, lit: boolean, idleFill = "none"): TShape {
  return { d: outline.path, fill: lit ? color : idleFill, stroke: lit ? padColors.litLine : color, strokeWidth: lineWidth };
}
