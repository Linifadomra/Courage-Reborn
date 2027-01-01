import { EPadAction } from "@/types/inputDisplay";
import type { TInputSkinProps } from "@/types/inputDisplay";
import { useUiScale } from "@/hooks";
import { crossArms, cStick, faceButtons, gamepadBox, leftTrigger, mainStick, rightTrigger, zButton } from "@/parts/controls/gamepadParts";
import { frameShapes } from "@/parts/controls/gamepadShapes";
import { ShapeSvg } from "@/parts/controls/ShapeSvg";
import { fitScale } from "@/utils/inputDisplay/fitScale";
import { actionBadges } from "./actionBadges";
import { buttonLabelFonts, controllerSize, padUnit } from "./controllerLayout";
import { PadPart } from "./PadPart";
import { PadStick } from "./PadStick";
import { PadTrigger } from "./PadTrigger";
import "./controllerSkin.css";

export function ControllerSkin({ state, scale }: TInputSkinProps) {
  const ui = useUiScale();
  const fitted = fitScale(controllerSize, scale, ui);
  const unit = padUnit * fitted;
  const isHeld = (action: EPadAction): boolean => state.held.includes(action);
  const heldArms = crossArms.filter(({ action }) => isHeld(action));

  return (
    <box className="controllerSkin" style={{ width: controllerSize.width * fitted, height: controllerSize.height * fitted }}>
      <ShapeSvg className="controllerSkinFrame" shapes={frameShapes} box={gamepadBox} unit={unit} />
      <PadTrigger button={leftTrigger} held={isHeld(EPadAction.L)} amount={state.triggerL} unit={unit} />
      <PadTrigger button={rightTrigger} held={isHeld(EPadAction.R)} amount={state.triggerR} unit={unit} />
      {[zButton, ...faceButtons].map(({ action, outline, color }) => (
        <PadPart key={action} outline={outline} color={color} lit={isHeld(action)} label={actionBadges[action].label} labelFont={buttonLabelFonts[action]} unit={unit} />
      ))}
      {heldArms.map(({ action, outline, color }) => (
        <PadPart key={action} outline={outline} color={color} lit unit={unit} />
      ))}
      <PadStick stick={mainStick} position={state.stick} unit={unit} />
      <PadStick stick={cStick} position={state.cStick} label="C" unit={unit} />
    </box>
  );
}
