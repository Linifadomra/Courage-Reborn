import { EFormFactor } from "@/types/engine";
import type { TUiScale } from "@/types/engine";
import type { TMorePanelLayout } from "@/types/mainMenu";
import { pageContent } from "@/engine/boxes";

export function morePanelLayout(ui: TUiScale, count: number): TMorePanelLayout {
  const { px } = ui;
  const phone = ui.formFactor === EFormFactor.Phone;
  const content = pageContent(ui);
  const pad = px(phone ? 32 : 40);
  const slabTop = px(phone ? 56 : 70);
  const slabGap = px(phone ? 18 : 22);
  const width = px(phone ? 620 : 640);
  const maxHeight = phone ? content.height : px(640);
  const gaps = Math.max(0, count - 1) * slabGap;
  const slabRoom = maxHeight - slabTop - pad - gaps;
  const slabHeight = Math.min(px(phone ? 100 : 112), Math.floor(slabRoom / Math.max(1, count)));
  const height = Math.max(px(phone ? 330 : 440), slabTop + count * slabHeight + gaps + pad);
  const left = phone ? Math.round(content.left + (content.width - width) / 2) : px(685);
  const top = phone ? Math.round(content.top + (content.height - height) / 2) : px(28);

  return {
    panel: { left, top, width, height },
    pad,
    slabTop,
    slabHeight,
    slabGap,
    crestSize: px(phone ? 120 : 150),
    showHints: slabHeight >= px(80),
  };
}
