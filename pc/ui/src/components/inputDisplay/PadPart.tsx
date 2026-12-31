import { memo } from "react";
import type { ReactNode } from "react";
import type { TOutline } from "@/types/controls";
import { growBox } from "@/engine/boxes";
import { gamepadBox, lineWidth } from "@/parts/controls/gamepadParts";
import { keyCapColors } from "@/parts/controls/keyCapColors";
import { padColors } from "@/parts/controls/padColors";
import { displayColors } from "./displayColors";
import { PadOutline } from "./PadOutline";
import "./padPart.css";

export interface IPadPartProps {
  outline: TOutline;
  color: string;
  lit: boolean;
  unit: number;
  label?: string;
  labelFont?: number;
  moveX?: number;
  moveY?: number;
  children?: ReactNode;
}

export const PadPart = memo(function PadPart({ outline, color, lit, unit, label, labelFont = 0, moveX = 0, moveY = 0, children }: IPadPartProps) {
  const { left, top, width, height } = growBox(outline.box, lineWidth);

  return (
    <box
      className="padPart"
      style={{
        left: (left - gamepadBox.left + moveX) * unit,
        top: (top - gamepadBox.top + moveY) * unit,
        width: width * unit,
        height: height * unit,
      }}
    >
      <PadOutline outline={outline} color={color} lit={lit} idleFill={padColors.body} unit={unit} />
      {children}
      {label && (
        <text className="padPartLabel" style={{ fontSize: labelFont * unit, color: lit ? displayColors.darkText : keyCapColors.text }}>
          {label}
        </text>
      )}
    </box>
  );
});
