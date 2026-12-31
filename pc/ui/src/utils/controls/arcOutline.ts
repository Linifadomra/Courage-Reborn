import type { TOutline } from "@/types/controls";

const radians = (degrees: number): number => (degrees * Math.PI) / 180;

export function arcOutline(x: number, y: number, radius: number, thickness: number, from: number, to: number): TOutline {
  const half = thickness / 2;
  const outer = radius + half;
  const inner = radius - half;
  const point = (degrees: number, distance: number): string =>
    `${(x + Math.cos(radians(degrees)) * distance).toFixed(2)} ${(y + Math.sin(radians(degrees)) * distance).toFixed(2)}`;

  const middle = radians((from + to) / 2);
  const extent = (radius * radians(to - from)) / 2 + half;

  return {
    path: `M ${point(from, outer)} A ${outer} ${outer} 0 0 1 ${point(to, outer)} A ${half} ${half} 0 0 1 ${point(to, inner)} A ${inner} ${inner} 0 0 0 ${point(from, inner)} A ${half} ${half} 0 0 1 ${point(from, outer)} Z`,
    box: { left: x + Math.cos(middle) * radius - extent, top: y + Math.sin(middle) * radius - extent, width: extent * 2, height: extent * 2 },
  };
}
