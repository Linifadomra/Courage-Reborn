#pragma once

#include "cues.hpp"

#include <initializer_list>

class fopAc_ac_c;

namespace cr::accessibility::places {
struct Thing {
    Cue cue;
    const char* name;
    std::initializer_list<s16> procs;
    const char* broken = nullptr;
    f32 drop = 0.0f;
};

[[nodiscard]] const Thing* findThing(fopAc_ac_c& actor);
[[nodiscard]] const char* itemName(int number);
[[nodiscard]] const char* nameOf(fopAc_ac_c& actor, const Thing& thing);
[[nodiscard]] bool isInReach(fopAc_ac_c& actor);
[[nodiscard]] bool isMissing(fopAc_ac_c& actor, const Thing& thing);
}  // namespace cr::accessibility::places
