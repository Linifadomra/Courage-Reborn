import type { ReactNode } from "react";
import type { CrCSSProperties } from "@getcreact/creact";
import type { TKeyCap } from "@/types/controls";
import { keyGap, keyUnit } from "./keyboardRows";
import "./keyCap.css";

const letterFont = 19;
const wordFont = 15;
const cornerRadius = 6;

export interface IKeyCapProps {
  keyCap: TKeyCap;
  scale: number;
  textColor: string;
  style: CrCSSProperties;
  children?: ReactNode;
}

export function KeyCap({ keyCap, scale, textColor, style, children }: IKeyCapProps) {
  const { cap, units } = keyCap;

  return (
    <box
      className="keyCap"
      style={{
        width: (units * keyUnit - keyGap) * scale,
        height: (keyUnit - keyGap) * scale,
        marginRight: keyGap * scale,
        borderRadius: cornerRadius * scale,
        ...style,
      }}
    >
      <text className="keyCapText" style={{ fontSize: (cap.length > 1 ? wordFont : letterFont) * scale, color: textColor }}>
        {cap}
      </text>
      {children}
    </box>
  );
}
