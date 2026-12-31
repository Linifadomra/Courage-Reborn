import type { TUiScale } from "@/types/engine";
import { EDisplayCorner } from "@/types/inputDisplay";
import type { TCornerPlacement } from "@/types/inputDisplay";
import { belowFpsTop, displayMargin } from "./displayMargins";

export function cornerPlacement(corner: EDisplayCorner, ui: TUiScale, belowFps: boolean): TCornerPlacement {
  const { px, safeArea } = ui;
  const left = px(safeArea.left + displayMargin);
  const right = px(safeArea.right + displayMargin);
  const top = px(safeArea.top + displayMargin);
  const bottom = px(safeArea.bottom + displayMargin);

  if (corner === EDisplayCorner.TopLeft) return { left, top };
  if (corner === EDisplayCorner.TopRight) return { right, top: belowFps ? px(safeArea.top + belowFpsTop) : top };
  if (corner === EDisplayCorner.BottomLeft) return { left, bottom };

  return { right, bottom };
}
