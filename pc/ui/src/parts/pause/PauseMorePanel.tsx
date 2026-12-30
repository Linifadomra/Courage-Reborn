import type { TPauseEntry, TPauseLayout } from "@/types/pause";
import { useUiScale } from "@/hooks";
import { Panel } from "@/components/panels/Panel";
import { modEntryKey } from "@/utils/modUi/modEntryKey";
import { panelBody } from "@/utils/panels/panelBody";
import { PauseSlab } from "./PauseSlab";
import "./pauseMorePanel.css";

const staggerMS = 60;

export interface IPauseMorePanelProps {
  layout: TPauseLayout;
  entries: readonly TPauseEntry[];
  focus: number | null;
  onHover: (index: number) => void;
  onPress: (index: number) => void;
}

export function PauseMorePanel({ layout, entries, focus, onHover, onPress }: IPauseMorePanelProps) {
  const ui = useUiScale();
  const { more, moreSlab, moreGap, moreFont, hintFont } = layout;
  const body = panelBody(ui, more, true);
  const count = entries.length;
  const height = Math.min(moreSlab, Math.floor((body.height - moreGap * (count - 1)) / count));

  return (
    <box className="pauseMorePanel" onClick={(event) => event.stopPropagation()}>
      <Panel box={more} title="More">
        {entries.map((entry, index) => (
          <PauseSlab
            key={modEntryKey(entry)}
            entry={entry}
            box={{ left: 0, top: index * (height + moreGap), width: body.width, height }}
            font={moreFont}
            selected={focus === index}
            delay={staggerMS + index * staggerMS}
            hintFont={hintFont}
            onHover={() => onHover(index)}
            onPress={() => onPress(index)}
          />
        ))}
      </Panel>
    </box>
  );
}
