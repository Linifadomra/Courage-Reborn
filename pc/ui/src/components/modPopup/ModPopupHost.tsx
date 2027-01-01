import { useEffect, useState } from "react";
import { useBridgeEvent } from "@getcreact/creact";
import { EBridgeEvent, EBridgeQuery, EDispatchType } from "@/types/bridge";
import type { TEvent } from "@/types/bridge";
import { EModUiKind } from "@/types/modUi";
import type { TModState, TModUiEntry } from "@/types/modUi";
import { useAppBridge } from "@/bridge/useAppBridge";
import { loadModUi } from "@/utils/modUi/loadModUi";
import { parseModState } from "@/utils/modUi/parseModState";
import { Log } from "@/utils/log";
import { menuRoute } from "@/utils/router/menuRoute";
import { ERoute } from "@/types/router";

export function ModPopupHost() {
  const bridge = useAppBridge();
  const [popups, setPopups] = useState<ReadonlyMap<string, TModUiEntry>>(new Map());
  const [states, setStates] = useState<Readonly<Record<string, TModState>>>({});
  const [menuOpen, setMenuOpen] = useState(false);

  const open = (modId: string): void => {
    loadModUi(bridge, modId, EModUiKind.Popup)
      .then((loaded) => {
        if (!loaded) return;

        setPopups((previous) => new Map(previous).set(modId, loaded.entry));
        setStates((previous) => ({ ...previous, [modId]: loaded.state }));
      })
      .catch((error) => Log.error(`mod popup ${modId} failed to load`, String(error)));
  };

  const close = (modId: string): void => {
    setPopups((previous) => {
      if (!previous.has(modId)) return previous;

      const next = new Map(previous);
      next.delete(modId);
      return next;
    });
  };

  useEffect(() => {
    bridge
      .query(EBridgeQuery.ModUiPopupActive, undefined)
      .then((active) => active.popups.forEach(open))
      .catch(() => undefined);
  }, [bridge]);

  useBridgeEvent<TEvent>((event) => {
    if (event.type === EBridgeEvent.ModUiPopupShow) open(event.modId);
    else if (event.type === EBridgeEvent.ModUiPopupHide) close(event.modId);
    else if (event.type === EBridgeEvent.ModUiState) setStates((previous) => ({ ...previous, [event.modId]: parseModState(event.state) }));

    const route = menuRoute(event);
    if (route) setMenuOpen(route !== ERoute.Game);
  });

  if (menuOpen) return null;

  return (
    <>
      {[...popups].map(([modId, popup]) => (
        <popup.Panel
          key={modId}
          modId={modId}
          state={states[modId] ?? {}}
          emit={(action, data) => bridge.dispatch({ type: EDispatchType.ModUiEmit, modId, action, data })}
        />
      ))}
    </>
  );
}
