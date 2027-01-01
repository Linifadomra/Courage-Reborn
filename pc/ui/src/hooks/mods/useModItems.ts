import { useState } from "react";
import { useBridgeEvent, useBridgeQuery } from "@getcreact/creact";
import { EBridgeEvent, EBridgeQuery } from "@/types/bridge";
import type { TEvent } from "@/types/bridge";
import type { TModItems } from "@/types/modUi";
import { useAppBridge } from "@/bridge/useAppBridge";

const noItems: TModItems = { items: [], overrides: [], profiles: [] };

export function useModItems(): TModItems {
  const bridge = useAppBridge();
  const query = useBridgeQuery(bridge, EBridgeQuery.ModUiItems);
  const [pushed, setPushed] = useState<TModItems | null>(null);

  useBridgeEvent<TEvent>((event) => {
    if (event.type === EBridgeEvent.ModUiItems) setPushed({ items: event.items, overrides: event.overrides, profiles: event.profiles });
  });

  return pushed ?? query.data ?? noItems;
}
