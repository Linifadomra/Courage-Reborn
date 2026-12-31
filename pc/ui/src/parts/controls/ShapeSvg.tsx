import { memo } from "react";
import type { TShape } from "@/types/controls";
import type { TBox } from "@/types/layout";

export interface IShapeSvgProps {
  shapes: readonly TShape[];
  box: TBox;
  unit: number;
  className?: string;
}

export const ShapeSvg = memo(function ShapeSvg({ shapes, box, unit, className }: IShapeSvgProps) {
  const { left, top, width, height } = box;

  return (
    <svg className={className} viewBox={`${left} ${top} ${width} ${height}`} style={{ width: width * unit, height: height * unit }}>
      {shapes.map((shape, index) => (
        <path key={index} d={shape.d} fill={shape.fill} stroke={shape.stroke} strokeWidth={shape.strokeWidth} strokeLinejoin="round" />
      ))}
    </svg>
  );
});
