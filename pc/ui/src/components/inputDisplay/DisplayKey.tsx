import { memo } from "react";
import type { TKeyCap } from "@/types/controls";
import type { EPadAction } from "@/types/inputDisplay";
import { KeyCap } from "@/parts/controls/KeyCap";
import { keyCapColors } from "@/parts/controls/keyCapColors";
import { padColors } from "@/parts/controls/padColors";
import { strokeWidth } from "@/engine/boxes";
import { actionBadges } from "./actionBadges";
import { displayColors } from "./displayColors";
import { KeyBadge } from "./KeyBadge";
import "./displayKey.css";

const badgeSize = 23;
const badgeRoom = 40;
const badgeInset = 2;
const capInset = 5;

export interface IDisplayKeyProps {
  keyCap: TKeyCap;
  scale: number;
  actions: readonly EPadAction[] | undefined;
  heldAction: EPadAction | undefined;
  pressed: boolean;
}

export const DisplayKey = memo(function DisplayKey({ keyCap, scale, actions, heldAction, pressed }: IDisplayKeyProps) {
  const border = pressed ? strokeWidth(scale) : 0;

  if (!actions) {
    return (
      <KeyCap
        keyCap={keyCap}
        scale={scale}
        textColor={pressed ? displayColors.darkText : displayColors.unboundText}
        style={{ backgroundColor: pressed ? keyCapColors.text : displayColors.unboundKey }}
      />
    );
  }

  const badges = actions.map((action) => ({ action, badge: actionBadges[action] }));
  const color = badges[0]?.badge.color;
  const size = Math.min(badgeSize, badgeRoom / badges.length) * scale;

  return (
    <KeyCap
      keyCap={keyCap}
      scale={scale}
      textColor={pressed ? displayColors.darkText : keyCapColors.text}
      style={{
        position: "relative",
        alignItems: "flex-start",
        justifyContent: "flex-start",
        paddingLeft: capInset * scale - border,
        paddingTop: badgeInset * scale - border,
        borderStyle: "solid",
        borderWidth: border,
        borderColor: padColors.litLine,
        backgroundColor: pressed ? color : keyCapColors.plain,
      }}
    >
      <box className="displayKeyBadges" style={{ right: badgeInset * scale - border, bottom: badgeInset * scale - border }}>
        {badges.map(({ action, badge }) => (
          <KeyBadge key={action} badge={badge} size={size} held={action === heldAction} pressed={pressed} />
        ))}
      </box>
    </KeyCap>
  );
});
