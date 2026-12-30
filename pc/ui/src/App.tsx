import { FreecamHud } from "@/components/freecam/FreecamHud";
import { FpsCounter } from "@/components/fps/FpsCounter";
import { ModPanelHost } from "@/components/modPanel/ModPanelHost";
import { ModPopupHost } from "@/components/modPopup/ModPopupHost";
import { GameToasts } from "@/components/toasts/GameToasts";
import { Narrator } from "@/components/narration/Narrator";
import { StartFailedToast } from "@/components/panels/StartFailedToast";
import { MusicProvider } from "@/engine/MusicProvider";
import { UiScaleProvider } from "@/engine/UiScaleProvider";
import { Router } from "@/router/Router";

export function App() {
  return (
    <UiScaleProvider>
      <MusicProvider>
        <Router />
        <ModPopupHost />
        <StartFailedToast />
        <GameToasts />
        <ModPanelHost />
        <FpsCounter />
        <FreecamHud />
        <Narrator />
      </MusicProvider>
    </UiScaleProvider>
  );
}
