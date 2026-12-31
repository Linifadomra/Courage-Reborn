import type { TActionBadge } from "@/types/inputDisplay";
import { padColors } from "@/parts/controls/padColors";
import { displayColors } from "./displayColors";
import "./keyBadge.css";

const fontShare = 0.72;
const longFontShare = 0.6;
const squareRadius = 0.2;

export interface IKeyBadgeProps {
  badge: TActionBadge;
  size: number;
  held: boolean;
  pressed: boolean;
}

export function KeyBadge({ badge, size, held, pressed }: IKeyBadgeProps) {
  const { label, color, square } = badge;
  const heldFill = held ? padColors.litLine : color;

  return (
    <box
      className="keyBadge"
      style={{
        width: size,
        height: size,
        borderRadius: size * (square ? squareRadius : 0.5),
        backgroundColor: pressed ? displayColors.darkText : heldFill,
      }}
    >
      <text
        className="keyBadgeText"
        style={{ fontSize: size * (label.length > 1 ? longFontShare : fontShare), color: pressed ? padColors.litLine : displayColors.darkText }}
      >
        {label}
      </text>
    </box>
  );
}
