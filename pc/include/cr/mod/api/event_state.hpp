#pragma once

struct lua_State;

namespace cr::mod::api {
    int worldEventState(lua_State *L);

    int worldEndEvent(lua_State *L);
}
