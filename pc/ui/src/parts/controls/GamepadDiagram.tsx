import { gamepadBox } from "./gamepadParts";
import { gamepadShapes } from "./gamepadShapes";
import { ShapeSvg } from "./ShapeSvg";

export interface IGamepadDiagramProps {
  width: number;
  action: number;
}

export function GamepadDiagram({ width, action }: IGamepadDiagramProps) {
  return <ShapeSvg shapes={gamepadShapes(action)} box={gamepadBox} unit={width / gamepadBox.width} />;
}
