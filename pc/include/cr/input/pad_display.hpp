#pragma once

#include <rainfall/input/backend/input_backend.h>
#include <rainfall/input/hooks.h>

#include <bitset>

namespace cr::input::display {
    struct PadState {
        std::bitset<GC_ACTION_COUNT> held;
        float stickX = 0.0f;
        float stickY = 0.0f;
        float cStickX = 0.0f;
        float cStickY = 0.0f;
        float triggerL = 0.0f;
        float triggerR = 0.0f;

        bool operator==(const PadState &other) const = default;
    };

    using KeyStates = std::bitset<rainfall::input::kKeyCount>;

    void record();

    PadState shown(float dt);

    void recordKey(int scancode);

    KeyStates shownKeys(float dt);
}
