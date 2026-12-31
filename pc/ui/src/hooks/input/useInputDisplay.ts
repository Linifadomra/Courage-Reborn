import { useEffect, useState } from "react";
import { useBridgeEvent } from "@getcreact/creact";
import { EBridgeEvent, EDispatchType } from "@/types/bridge";
import type { TEvent } from "@/types/bridge";
import type { TInputDisplayState } from "@/types/inputDisplay";
import { useAppBridge } from "@/bridge/useAppBridge";

export function useInputDisplay(): TInputDisplayState | null {
  const bridge = useAppBridge();
  const [state, setState] = useState<TInputDisplayState | null>(null);

  useBridgeEvent<TEvent>((event) => {
    if (event.type === EBridgeEvent.InputDisplay) setState(event);
    else if (event.type === EBridgeEvent.Phase && event.phase !== "game") setState(null);
  });

  useEffect(() => {
    bridge.dispatch({ type: EDispatchType.InputDisplayWatch, active: true });

    return () => bridge.dispatch({ type: EDispatchType.InputDisplayWatch, active: false });
  }, [bridge]);

  return state;
}
