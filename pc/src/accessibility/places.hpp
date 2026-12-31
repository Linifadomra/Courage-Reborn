#pragma once

#include "SSystem/SComponent/c_xyz.h"

#include "cues.hpp"

#include <string>
#include <vector>

namespace cr::accessibility::places {
struct Place {
    u64 id = 0;
    Cue cue = Cue::Exit;
    cXyz position;
    const char* name = nullptr;
    const char* stage = nullptr;
};

[[nodiscard]] std::vector<Place> find();
[[nodiscard]] std::string nameOf(const Place& place);
}  // namespace cr::accessibility::places
