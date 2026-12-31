import { useMemo } from "react";
import type { TKeyCap } from "@/types/controls";
import type { TInputSkinProps } from "@/types/inputDisplay";
import { strokeWidth } from "@/engine/boxes";
import { useUiScale } from "@/hooks";
import { KeyRows } from "@/parts/controls/KeyRows";
import { keyboardRows, keyboardUnits } from "@/parts/controls/keyboardRows";
import { extraKeyRows } from "@/utils/inputDisplay/extraKeyRows";
import { fitScale } from "@/utils/inputDisplay/fitScale";
import { DisplayKey } from "./DisplayKey";
import { boardWidth, keyboardShare, keyboardSize, platePad, plateRadius, sideRight, sideTop, sideUnits } from "./keyboardLayout";
import "./keyboardSkin.css";

export function KeyboardSkin({ state, scale, boundKeys }: TInputSkinProps) {
  const ui = useUiScale();
  const boundRows = useMemo(() => extraKeyRows([...boundKeys.keys()], keyboardUnits), [boundKeys]);
  const unboundKeys = state.keys.filter((name) => !boundKeys.has(name));
  const [rightSide = [], leftSide = []] = extraKeyRows(unboundKeys, sideUnits);

  const size = keyboardSize(boundRows.length);
  const fitted = fitScale(size, scale * keyboardShare, ui);
  const pad = platePad * fitted;
  const top = sideTop(boundRows.length) * fitted;

  const displayKey = (keyCap: TKeyCap) => {
    const actions = boundKeys.get(keyCap.name);

    return (
      <DisplayKey
        key={keyCap.name}
        keyCap={keyCap}
        scale={fitted}
        actions={actions}
        heldAction={actions?.find((action) => state.held.includes(action))}
        pressed={state.keys.includes(keyCap.name)}
      />
    );
  };

  return (
    <box
      className="keyboardSkin"
      style={{
        width: Math.round(size.width * fitted),
        height: Math.round(size.height * fitted),
        borderRadius: plateRadius * fitted,
        borderWidth: strokeWidth(fitted, 1),
      }}
    >
      <box className="keyboardSkinRows" style={{ left: pad, top: pad, width: boardWidth * fitted }}>
        <KeyRows rows={[...boundRows, ...keyboardRows]} scale={fitted} renderKey={displayKey} />
      </box>
      <box className="keyboardSkinSide" style={{ left: pad, top }}>
        {leftSide.map(displayKey)}
      </box>
      <box className="keyboardSkinSide" style={{ right: sideRight * fitted, top }}>
        {rightSide.map(displayKey)}
      </box>
    </box>
  );
}
