import { useEffect } from "react";
import { useBridge } from "@getcreact/creact";
import { useSettingValues } from "@/hooks/settings/useSettingValues";
import type { TScreenText, TSpokenLine } from "./types";
import { readScreen } from "./readScreen";
import { spokenLine } from "./spokenLine";

const readIntervalMS = 100;

export function Narrator() {
  const bridge = useBridge<{ type: "narration/say" } & TSpokenLine>();
  const { values } = useSettingValues();
  const enabled = values["accessibility.narration"] === true;

  useEffect(() => {
    if (!enabled) return;

    let lastScreen: TScreenText = { focus: null, parts: new Map() };
    const read = () => {
      const next = readScreen();
      const line = spokenLine(lastScreen, next);
      lastScreen = next;
      if (line) bridge.dispatch({ type: "narration/say", ...line });
    };
    const timer = setInterval(read, readIntervalMS);

    return () => {
      clearInterval(timer);
      read();
    };
  }, [enabled, bridge]);

  return null;
}
