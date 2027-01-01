import type { TOutline } from "@/types/controls";

export function circleOutline(x: number, y: number, radius: number): TOutline {
  const left = x - radius;
  const right = x + radius;
  const arc = `A ${radius} ${radius} 0 1 0`;

  return {
    path: `M ${left} ${y} ${arc} ${right} ${y} ${arc} ${left} ${y} Z`,
    box: { left, top: y - radius, width: radius * 2, height: radius * 2 },
  };
}
