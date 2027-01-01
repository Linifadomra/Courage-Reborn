#pragma once

#include "cr/mod/module.hpp"

#include "dolphin/types.h"

#include <string_view>

struct lua_State;
struct cXyz;

namespace cr::mod::api {
    class WorldPropManager : public IModModule {
    public:
        static WorldPropManager &instance();

        void install();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        WorldPropManager() = default;
    };

    cXyz checkWorldPosition(lua_State *L, int index, const char *what);

    int spawnWorldProp(lua_State *L);

    int moveWorldProp(lua_State *L);

    int despawnWorldProp(lua_State *L);

    int playWorldSound(lua_State *L);
}
