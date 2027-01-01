#pragma once

#include <string_view>

struct lua_State;

namespace cr::mod::api {
    int openCourageCombat(lua_State *L);

    float dealtDamageScale();

    float takenDamageScale();

    bool downedHitsOn();

    void releaseCombat(std::string_view modId);
}
