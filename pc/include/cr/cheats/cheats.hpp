#pragma once

namespace cr::cheats {
    // Call once per frame, before the HUD applies pending item and health changes
    void update();

    // One-time cheats. They change the loaded save, so they do nothing outside of play
    void collectInsects();
    void collectPoes();

    // Text for their menu buttons
    const char *insectsStatus();
    const char *poesStatus();
}
