#pragma once

#include "SSystem/SComponent/c_xyz.h"
#include "f_pc/f_pc_manager.h"

#include "cues.hpp"

#include <string>
#include <vector>

namespace cr::accessibility::places {
inline constexpr Vec kBarnDoor = {-10200.0f, 15000.0f, -20246.0f};

struct Place {
    u64 id = 0;
    Cue cue = Cue::Exit;
    cXyz position;
    const char* name = nullptr;
    const char* stage = nullptr;
    bool isMissing = false;
    bool isInReach = false;
    const char* broken = nullptr;
    fpc_ProcID room = fpcM_ERROR_PROCESS_ID_e;
};

[[nodiscard]] std::vector<Place> find();
[[nodiscard]] std::string nameOf(const Place& place);
[[nodiscard]] s16 turnTo(const Place& place);
[[nodiscard]] std::string describe(const Place& place);
[[nodiscard]] bool hasControl();
[[nodiscard]] f32 floorBelow(const cXyz& position);
}  // namespace cr::accessibility::places
