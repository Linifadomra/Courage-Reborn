import type { TBox } from "@/types/layout";

export function growBox(box: TBox, amount: number): TBox {
  return { left: box.left - amount, top: box.top - amount, width: box.width + amount * 2, height: box.height + amount * 2 };
}
