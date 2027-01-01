#pragma once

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
    bool isInactive = false;
    bool isInBoomerangRange = false;
    const char* brokenText = nullptr;
    fpc_ProcID room = fpcM_ERROR_PROCESS_ID_e;
};

struct Climb {
    cXyz position;
    cXyz normal;
    f32 bottom;
    f32 top;
    std::array<const char*, 2> names;
};

[[nodiscard]] std::vector<Place> findPlaces();
[[nodiscard]] std::vector<Climb> findClimbs(const cXyz& from, f32 range);
[[nodiscard]] std::string placeName(const Place& place);
[[nodiscard]] s16 cameraAngleTo(const cXyz& position);
[[nodiscard]] std::string describePlace(const Place& place);
[[nodiscard]] bool hasControl();
}  // namespace cr::accessibility::places
