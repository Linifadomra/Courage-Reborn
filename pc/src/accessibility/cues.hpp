#pragma once

#include "dolphin/types.h"

namespace cr::accessibility {
enum class Cue {
    Enemy,
    Person,
    Epona,
    Chest,
    Item,
    Eye,
    Switch,
    Door,
    Animal,
    Exit,
    Ladder,
    Wall,
    Crawl,
    Obstacle,
    Aim,
    Ready,
    Beacon,
    Arrival,
    Drop,
    Danger,
    Gap,
    Ledge,
    Count
};

namespace cues {
inline constexpr f32 kVolume = 0.6f;

void play(Cue cue, f32 volume, s16 turn, f32 pitch = 1.0f);
}  // namespace cues
}  // namespace cr::accessibility
