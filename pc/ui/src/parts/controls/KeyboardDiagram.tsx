import type { TKeyCap } from "@/types/controls";
import { KeyCap } from "./KeyCap";
import { KeyRows } from "./KeyRows";
import { keyboardRows } from "./keyboardRows";
import { keyCapColors } from "./keyCapColors";
import "./controls.css";

export interface IKeyboardDiagramProps {
  scale: number;
  selected: string;
  bound: readonly string[];
}

export function KeyboardDiagram({ scale, selected, bound }: IKeyboardDiagramProps) {
  const same = (first: string, second: string): boolean => first.toLowerCase() === second.toLowerCase();

  const diagramKey = (keyCap: TKeyCap) => {
    const lit = same(keyCap.name, selected);
    const used = bound.some((binding) => same(binding, keyCap.name));

    return (
      <KeyCap
        key={keyCap.name}
        keyCap={keyCap}
        scale={scale}
        textColor={lit ? keyCapColors.litText : keyCapColors.text}
        style={{ backgroundColor: lit ? keyCapColors.selected : used ? keyCapColors.used : keyCapColors.plain }}
      />
    );
  };

  return (
    <box className="controlsKeyboard" style={{ width: 760 * scale, height: 540 * scale }}>
      <KeyRows rows={keyboardRows} scale={scale} renderKey={diagramKey} />
    </box>
  );
}
