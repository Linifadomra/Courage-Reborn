import type { TUiScale } from "@/types/engine";
import type { TPanelSize } from "@/types/inputDisplay";
import { belowFpsTop, displayMargin } from "./displayMargins";

export function fitScale(panel: TPanelSize, scale: number, ui: TUiScale): number {
  const { screen, safeArea } = ui;
  const roomWidth = screen.width - (safeArea.left + safeArea.right + displayMargin * 2) * ui.scale;
  const roomHeight = screen.height - (safeArea.top + safeArea.bottom + belowFpsTop + displayMargin) * ui.scale;

  return Math.min(scale, roomWidth / panel.width, roomHeight / panel.height);
}
