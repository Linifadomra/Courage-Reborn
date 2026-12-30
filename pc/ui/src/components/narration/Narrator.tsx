import { useEffect } from "react";
import { useAppBridge } from "@/bridge/useAppBridge";
import { useSettingValues } from "@/hooks/settings/useSettingValues";
import { EDispatchType } from "@/types/bridge";
import type { TScreenText } from "@/types/narration";
import { readScreen } from "@/utils/narration/readScreen";
import { spokenLine } from "@/utils/narration/spokenLine";

const readEveryMS = 100;

export function Narrator() {
  const bridge = useAppBridge();
  const { values } = useSettingValues();
  const enabled = values["accessibility.narration"] === true;

  useEffect(() => {
    if (!enabled) return;

    let shown: TScreenText = { focus: null, parts: new Map() };
    const timer = setInterval(() => {
      const next = readScreen();
      const line = spokenLine(shown, next);
      shown = next;
      if (line) bridge.dispatch({ type: EDispatchType.NarrationSay, ...line });
    }, readEveryMS);

    return () => clearInterval(timer);
  }, [enabled, bridge]);

  return null;
}
