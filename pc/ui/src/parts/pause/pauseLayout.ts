import { EFormFactor } from "@/types/engine";
import type { TUiScale } from "@/types/engine";
import type { TBox } from "@/types/layout";
import type { TPauseLayout } from "@/types/pause";
import { pageContent, snapBox } from "@/engine/boxes";
import { pauseBottomItems, pauseExitIndex, pauseForceRespawnIndex, pauseTitleIndex } from "./pauseItems";

const phoneGridShare = 0.56;

function desktopPause(ui: TUiScale, slabCount: number, moreCount: number): TPauseLayout {
  const { px } = ui;
  const content = pageContent(ui);
  const columnWidth = px(680);
  const left = content.left + px(8);

  const bottomHeight = px(50);
  const bottomGap = px(24);
  const bottomWidth = Math.round((columnWidth - bottomGap) / 2);
  const bottomTop = content.top + content.height - bottomHeight;
  const bottomRowGap = px(14);
  const respawnTop = bottomTop - bottomHeight - bottomRowGap;
  const exitLeft = left + bottomWidth + bottomGap;
  const exitWidth = columnWidth - bottomWidth - bottomGap;

  const bottom: TBox[] = [];
  bottom[pauseForceRespawnIndex] = snapBox({ left: exitLeft, top: respawnTop, width: exitWidth, height: bottomHeight });
  bottom[pauseTitleIndex] = snapBox({ left, top: bottomTop, width: bottomWidth, height: bottomHeight });
  bottom[pauseExitIndex] = snapBox({ left: exitLeft, top: bottomTop, width: exitWidth, height: bottomHeight });

  const titleBottom = px(79) + px(66);
  const columnRoom = respawnTop - titleBottom - px(48);
  const fullHeight = slabCount * px(66) + Math.max(0, slabCount - 1) * px(12);
  const fit = fullHeight > columnRoom ? columnRoom / fullHeight : 1;
  const slabHeight = Math.floor(px(66) * fit);
  const gap = Math.floor(px(12) * fit);
  const stackHeight = slabCount * slabHeight + Math.max(0, slabCount - 1) * gap;
  const top = titleBottom + Math.round((respawnTop - titleBottom - stackHeight) / 2);

  const slabs = Array.from({ length: slabCount }, (_, index) =>
    snapBox({ left, top: top + index * (slabHeight + gap), width: columnWidth, height: slabHeight }),
  );

  const moreSlab = px(100);
  const moreGap = px(18);
  const moreHeight = Math.min(content.height, px(70) + moreCount * moreSlab + (moreCount - 1) * moreGap);
  const moreTop = Math.min(top + px(26), content.top + content.height - moreHeight);

  const mapLoaderGap = px(24);
  const mapLoaderLeft = left + columnWidth + mapLoaderGap;
  const availableWidth = content.left + content.width - mapLoaderLeft;
  const mapLoaderWidth = Math.max(px(520), availableWidth);
  const mapLoaderTop = content.top;
  const mapLoaderHeight = content.height;

  return {
    slabs,
    bottom,
    more: snapBox({ left: left + columnWidth + px(64), top: moreTop, width: px(640), height: moreHeight }),
    mapLoader: snapBox({
      left: mapLoaderLeft,
      top: mapLoaderTop,
      width: mapLoaderWidth,
      height: mapLoaderHeight,
    }),
    moreSlab,
    moreGap,
    slabFont: Math.round(px(26) * Math.max(0.7, fit)),
    moreFont: px(26),
    bottomFont: px(19),
    hintFont: Math.round(px(26) * 0.62),
    bottomFrameScale: 0.7,
  };
}

function phonePause(ui: TUiScale, slabCount: number, moreCount: number): TPauseLayout {
  const { px } = ui;
  const content = pageContent(ui);
  const gridSlabCount = Math.max(0, slabCount - 1);
  const rowCount = Math.ceil(gridSlabCount / 2);
  const fullHeight = px(104) + (rowCount + 1) * (px(88) + px(14));
  const fit = fullHeight > content.height ? content.height / fullHeight : 1;
  const gap = Math.floor(px(14) * fit);
  const heroHeight = Math.floor(px(104) * fit);
  const slabHeight = Math.floor(px(88) * fit);
  const gridWidth = Math.round(content.width * phoneGridShare);
  const columnWidth = Math.floor((gridWidth - gap) / 2);
  const gridHeight = heroHeight + (rowCount + 1) * (slabHeight + gap);
  const left = content.left;
  const top = content.top + Math.max(0, Math.round((content.height - gridHeight) / 2));
  const gridTop = top + heroHeight + gap;

  const cell = (position: number, alone: boolean): TBox => {
    const column = position % 2;
    const cellTop = gridTop + Math.floor(position / 2) * (slabHeight + gap);
    if (alone) return snapBox({ left, top: cellTop, width: gridWidth, height: slabHeight });

    const cellLeft = column === 0 ? left : left + columnWidth + gap;
    const cellWidth = column === 0 ? columnWidth : gridWidth - columnWidth - gap;

    return snapBox({ left: cellLeft, top: cellTop, width: cellWidth, height: slabHeight });
  };

  const slabs = Array.from({ length: slabCount }, (_, index) => {
    if (index === 0) return snapBox({ left, top, width: gridWidth, height: heroHeight });

    const position = index - 1;
    return cell(position, position === gridSlabCount - 1 && position % 2 === 0);
  });

  const bottomCount = pauseBottomItems.length;
  const bottomTop = gridTop + rowCount * (slabHeight + gap);
  const bottomWidth = Math.floor((gridWidth - (bottomCount - 1) * gap) / bottomCount);
  const bottom = Array.from({ length: bottomCount }, (_, index) => {
    const cellLeft = left + index * (bottomWidth + gap);
    const cellWidth = index === bottomCount - 1 ? left + gridWidth - cellLeft : bottomWidth;

    return snapBox({ left: cellLeft, top: bottomTop, width: cellWidth, height: slabHeight });
  });

  const moreSlab = px(88);
  const moreGap = px(12);
  const moreLeft = left + gridWidth + px(32);
  const moreHeight = Math.min(content.height, px(70) + moreCount * moreSlab + (moreCount - 1) * moreGap);

  return {
    slabs,
    bottom,
    more: snapBox({
      left: moreLeft,
      top: content.top + Math.round((content.height - moreHeight) / 2),
      width: content.left + content.width - moreLeft,
      height: moreHeight,
    }),
    mapLoader: snapBox({ left: content.left, top: content.top + px(12), width: content.width, height: content.height - px(12) }),
    moreSlab,
    moreGap,
    slabFont: Math.round(px(28) * Math.max(0.7, fit)),
    moreFont: px(28),
    bottomFont: px(20),
    hintFont: px(20),
    bottomFrameScale: 1,
  };
}

export function pauseLayout(ui: TUiScale, slabCount: number, moreCount: number): TPauseLayout {
  return ui.formFactor === EFormFactor.Phone ? phonePause(ui, slabCount, moreCount) : desktopPause(ui, slabCount, moreCount);
}
