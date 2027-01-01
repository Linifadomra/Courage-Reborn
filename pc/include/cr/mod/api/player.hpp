#pragma once

#include <string_view>

namespace cr::mod::api {
    struct PlayerActionAnim {
        float startFrame;
        short endFrame;
        float grabFrame;
    };

    inline constexpr PlayerActionAnim wolfGatherAnim{29.0f, 59, 41.0f};
    inline constexpr PlayerActionAnim wolfGatherLoopAnim{11.0f, 41, 41.0f};
    inline constexpr float humanGatherGrabFrame = 14.0f;

    bool playerActionHeld();

    bool playerControlLocked();

    int flooredPlayerDamage(int damage);

    void releasePlayer(std::string_view modId);
}
