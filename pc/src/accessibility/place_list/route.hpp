#pragma once

#include "SSystem/SComponent/c_xyz.h"

#include "../cues.hpp"

namespace cr::accessibility::placelist::route {
struct Next {
    cXyz position;
    float distance = 0.0f;
    const char* climb = nullptr;
    bool isPartial = false;
};

[[nodiscard]] Next follow(const cXyz& goal, Cue cue);
void clear();
}  // namespace cr::accessibility::placelist::route
