#pragma once

#include "cues.hpp"

#include <initializer_list>

class fopAc_ac_c;

namespace cr::accessibility::places {
struct ActorInfo {
    Cue cue;
    const char* name;
    std::initializer_list<s16> procs;
    const char* brokenText = nullptr;
    f32 depthBelow = 0.0f;
};

[[nodiscard]] const ActorInfo* findActorInfo(fopAc_ac_c& actor);
[[nodiscard]] const char* itemName(int number);
[[nodiscard]] const char* actorName(fopAc_ac_c& actor, const ActorInfo& info);
[[nodiscard]] bool isInBoomerangRange(fopAc_ac_c& actor);
[[nodiscard]] bool isInactive(fopAc_ac_c& actor, const ActorInfo& info);
}  // namespace cr::accessibility::places
