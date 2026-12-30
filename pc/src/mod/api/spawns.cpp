#include "cr/mod/api/spawns.hpp"

#include "cr/mod/context.hpp"
#include "cr/mod/runtime.hpp"

#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_manager.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace cr::mod::api {
    namespace {
        constexpr std::size_t kMaxSpawns = 64;
        constexpr f32 kWadeDepth = 60.0f;

        struct Spawn {
            fpc_ProcID id;
            std::string modId;
            bool doomed = false;
        };

        std::vector<Spawn> sSpawns;

        bool gone(const Spawn &spawn) {
            return !fpcM_IsCreating(spawn.id) && fopAcM_SearchByID(spawn.id) == nullptr;
        }

        void settle() {
            for (const Spawn &spawn: sSpawns) {
                if (spawn.doomed && !fpcM_IsCreating(spawn.id))
                    fopAcM_delete(spawn.id);
            }
            std::erase_if(sSpawns, gone);
        }
    }

    bool spawnRoomLeft() {
        settle();
        return sSpawns.size() < kMaxSpawns;
    }

    void trackSpawn(fpc_ProcID id) {
        sSpawns.push_back({id, activeModId()});
    }

    bool modSpawned(const fopAc_ac_c *actor) {
        const fpc_ProcID id = fopAcM_GetID(actor);
        return std::any_of(sSpawns.begin(), sSpawns.end(), [id](const Spawn &spawn) { return spawn.id == id; });
    }

    bool spawnWades(const fopAc_ac_c *actor, f32 waterHeight) {
        return waterHeight - actor->current.pos.y <= kWadeDepth && modSpawned(actor);
    }

    int actorsDespawn(lua_State *L) {
        const double wanted = luaL_checknumber(L, 1);
        const std::string &owner = activeModId();
        bool found = false;
        for (Spawn &spawn: sSpawns) {
            if (static_cast<double>(spawn.id) != wanted || spawn.modId != owner || spawn.doomed)
                continue;
            spawn.doomed = true;
            found = true;
        }
        if (found && gameReady())
            settle();
        lua_pushboolean(L, found ? 1 : 0);
        return 1;
    }

    int actorsSpawned(lua_State *L) {
        const std::string &owner = activeModId();
        if (gameReady())
            settle();
        lua_newtable(L);
        int count = 0;
        for (const Spawn &spawn: sSpawns) {
            if (spawn.doomed || spawn.modId != owner)
                continue;
            lua_pushnumber(L, static_cast<double>(spawn.id));
            lua_rawseti(L, -2, ++count);
        }
        return 1;
    }

    SpawnManager &SpawnManager::instance() {
        static SpawnManager sInstance;
        return sInstance;
    }

    void SpawnManager::onModUnload(std::string_view modId) {
        for (Spawn &spawn: sSpawns) {
            if (spawn.modId == modId)
                spawn.doomed = true;
        }
        if (gameReady())
            settle();
    }

    void SpawnManager::onShutdown() {
        sSpawns.clear();
    }

    void SpawnManager::onUpdate() {
        if (!sSpawns.empty() && gameReady())
            settle();
    }
}
