import type { TOutline } from "@/types/controls";

const sides = 8;

export function octagonOutline(x: number, y: number, radius: number): TOutline {
  const corners = Array.from({ length: sides }, (_, corner) => {
    const angle = (corner / sides) * Math.PI * 2 - Math.PI / 2;

    return `${(x + Math.cos(angle) * radius).toFixed(2)} ${(y + Math.sin(angle) * radius).toFixed(2)}`;
  });

  return { path: `M ${corners.join(" L ")} Z`, box: { left: x - radius, top: y - radius, width: radius * 2, height: radius * 2 } };
}
