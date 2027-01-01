import type { TOutline } from "@/types/controls";

export function rectangleOutline(left: number, top: number, width: number, height: number): TOutline {
  return { path: `M ${left} ${top} h ${width} v ${height} h ${-width} Z`, box: { left, top, width, height } };
}
