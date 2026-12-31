import type { TPadButton, TPadStick, TShape } from "@/types/controls";
import { circleOutline } from "@/utils/controls/circleOutline";
import { bodyLineWidth, crossArms, crossShape, cStick, faceButtons, gamepadBody, leftTrigger, mainStick, rightTrigger, zButton } from "./gamepadParts";
import { padColors } from "./padColors";
import { partShape } from "./partShape";

const bodyShape: TShape = { d: gamepadBody, fill: padColors.body, stroke: padColors.bodyLine, strokeWidth: bodyLineWidth };
const mainGate = partShape(mainStick.gate, mainStick.color, false);
const cGate = partShape(cStick.gate, cStick.color, false);
const cross = partShape(crossShape, padColors.grey, false);

export const frameShapes: readonly TShape[] = [bodyShape, mainGate, cGate, cross];

function knobShape(stick: TPadStick, action: number): TShape {
  const { x, y, color, knob, reach, up, down, left, right } = stick;
  const moveX = action === left ? -reach : action === right ? reach : 0;
  const moveY = action === up ? -reach : action === down ? reach : 0;
  const moved = moveX !== 0 || moveY !== 0;

  return partShape(moved ? circleOutline(x + moveX, y + moveY, knob.box.width / 2) : knob, color, moved);
}

export function gamepadShapes(action: number): TShape[] {
  const buttonShape = (button: TPadButton): TShape => partShape(button.outline, button.color, button.action === action);

  return [
    bodyShape,
    ...[leftTrigger, rightTrigger, zButton].map(buttonShape),
    mainGate,
    knobShape(mainStick, action),
    cGate,
    knobShape(cStick, action),
    ...crossArms.filter((arm) => arm.action === action).map(buttonShape),
    cross,
    ...faceButtons.map(buttonShape),
  ];
}
