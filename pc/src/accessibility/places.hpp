#pragma once

#include "SSystem/SComponent/c_bg_s_poly_info.h"
#include "SSystem/SComponent/c_xyz.h"
#include "f_pc/f_pc_manager.h"

#include "cues.hpp"

#include <array>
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

struct Climb {
    cXyz position;
    cXyz out;
    f32 low;
    f32 high;
    std::array<const char*, 2> names;
};

[[nodiscard]] std::vector<Place> find();
[[nodiscard]] std::vector<Climb> climbsNear(const cXyz& from, f32 reach);
[[nodiscard]] std::string nameOf(const Place& place);
[[nodiscard]] s16 turnTo(const Place& place);
[[nodiscard]] std::string describe(const Place& place);
[[nodiscard]] bool hasControl();
[[nodiscard]] f32 floorBelow(const cXyz& position);
[[nodiscard]] bool isSlide(const cBgS_PolyInfo& face);
}  // namespace cr::accessibility::places
