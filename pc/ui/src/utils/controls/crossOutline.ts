import type { TOutline } from "@/types/controls";

export function crossOutline(x: number, y: number, reach: number, half: number): TOutline {
  const width = half * 2;
  const arm = reach - half;

  return {
    path: `M ${x - half} ${y - reach} h ${width} v ${arm} h ${arm} v ${width} h ${-arm} v ${arm} h ${-width} v ${-arm} h ${-arm} v ${-width} h ${arm} Z`,
    box: { left: x - reach, top: y - reach, width: reach * 2, height: reach * 2 },
  };
}
