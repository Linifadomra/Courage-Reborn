#pragma once

#include "cr/mod/module.hpp"

#include "f_pc/f_pc_base.h"
#include "global.h"

#include <string_view>

struct lua_State;
class fopAc_ac_c;

namespace cr::mod::api {
    bool spawnRoomLeft();

    void trackSpawn(fpc_ProcID id);

    bool modSpawned(const fopAc_ac_c *actor);

    bool spawnWades(const fopAc_ac_c *actor, f32 waterHeight);

    int actorsDespawn(lua_State *L);

    int actorsSpawned(lua_State *L);

    class SpawnManager : public IModModule {
    public:
        static SpawnManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        SpawnManager() = default;
    };
}
