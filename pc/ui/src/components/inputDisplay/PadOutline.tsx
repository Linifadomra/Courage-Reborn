import { memo } from "react";
import type { TOutline } from "@/types/controls";
import { growBox } from "@/engine/boxes";
import { lineWidth } from "@/parts/controls/gamepadParts";
import { partShape } from "@/parts/controls/partShape";
import { ShapeSvg } from "@/parts/controls/ShapeSvg";
import "./padOutline.css";

export interface IPadOutlineProps {
  outline: TOutline;
  color: string;
  lit: boolean;
  idleFill: string;
  unit: number;
}

export const PadOutline = memo(function PadOutline({ outline, color, lit, idleFill, unit }: IPadOutlineProps) {
  return <ShapeSvg className="padOutline" shapes={[partShape(outline, color, lit, idleFill)]} box={growBox(outline.box, lineWidth)} unit={unit} />;
});
