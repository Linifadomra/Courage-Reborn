import { EInputLayout } from "@/types/inputDisplay";
import type { EDisplayCorner } from "@/types/inputDisplay";
import { useFreecamActive, useUiScale } from "@/hooks";
import { useSettingValues } from "@/hooks/settings/useSettingValues";
import { boundKeys } from "@/utils/inputDisplay/boundKeys";
import { cornerPlacement } from "@/utils/inputDisplay/cornerPlacement";
import { LiveInputs } from "./LiveInputs";
import "./inputDisplay.css";

export function InputDisplay() {
  const ui = useUiScale();
  const { values } = useSettingValues();
  const freecam = useFreecamActive();
  const freecamControlled = freecam && Boolean(values["freecam.control_camera"]);
  if (!values["display.input_display"] || freecamControlled) return null;

  const corner = Number(values["display.input_display_corner"]) as EDisplayCorner;
  const placement = cornerPlacement(corner, ui, Boolean(values["display.fps_counter"]));

  return (
    <box className="inputDisplay" style={{ ...placement, opacity: Number(values["display.input_display_opacity"]) / 100 }}>
      <LiveInputs
        layout={Number(values["display.input_display_layout"]) as EInputLayout}
        scale={ui.scale * Number(values["display.input_display_size"])}
        boundKeys={boundKeys(values)}
      />
    </box>
  );
}
