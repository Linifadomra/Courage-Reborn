import type { TOutline } from "@/types/controls";

export function pillOutline(left: number, top: number, width: number, height: number): TOutline {
  const radius = height / 2;
  const start = left + radius;
  const end = left + width - radius;
  const bottom = top + height;
  const arc = `A ${radius} ${radius} 0 0 1`;

  return {
    path: `M ${start} ${top} L ${end} ${top} ${arc} ${end} ${bottom} L ${start} ${bottom} ${arc} ${start} ${top} Z`,
    box: { left, top, width, height },
  };
}
