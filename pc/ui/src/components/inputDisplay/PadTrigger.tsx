import type { TPadButton } from "@/types/controls";
import { growBox } from "@/engine/boxes";
import { lineWidth } from "@/parts/controls/gamepadParts";
import { actionBadges } from "./actionBadges";
import { triggerLabelFont } from "./controllerLayout";
import { displayColors } from "./displayColors";
import { PadOutline } from "./PadOutline";
import { PadPart } from "./PadPart";
import "./padTrigger.css";

export interface IPadTriggerProps {
  button: TPadButton;
  held: boolean;
  amount: number;
  unit: number;
}

export function PadTrigger({ button, held, amount, unit }: IPadTriggerProps) {
  const { action, outline, color } = button;
  const { width, height } = growBox(outline.box, lineWidth);

  return (
    <PadPart outline={outline} color={color} lit={held} label={actionBadges[action].label} labelFont={triggerLabelFont} unit={unit}>
      {!held && amount > 0 && (
        <box className="padTriggerFill" style={{ width: width * amount * unit, height: height * unit }}>
          <PadOutline outline={outline} color={color} lit={false} idleFill={displayColors.halfTrigger} unit={unit} />
        </box>
      )}
    </PadPart>
  );
}
