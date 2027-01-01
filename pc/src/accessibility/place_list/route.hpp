#pragma once

#include "SSystem/SComponent/c_xyz.h"

#include "../cues.hpp"

namespace cr::accessibility::placelist::route {
struct Waypoint {
    cXyz position;
    f32 distance = 0.0f;
    const char* climb = nullptr;
    bool isPartial = false;
};

[[nodiscard]] Waypoint getNextWaypoint(const cXyz& goal, Cue cue);
void clear();
}  // namespace cr::accessibility::placelist::route
