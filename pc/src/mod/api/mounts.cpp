#include "cr/mod/api/mounts.hpp"

#include "cr/mod/api/world_actions.hpp"
#include "cr/mod/context.hpp"

#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"

#include <lua.h>
#include <lualib.h>

#include <chrono>
#include <cmath>
#include <string>
#include <vector>

namespace cr::mod::api {
    namespace {
        using Clock = std::chrono::steady_clock;

        constexpr double kDefaultSeconds = 1.0;
        constexpr double kMaxSeconds = 10.0;

        struct Hold {
            std::string modId;
            Clock::time_point until;
        };

        std::vector<Hold> sHolds;

        void dropLapsed() {
            const Clock::time_point now = Clock::now();
            std::erase_if(sHolds, [now](const Hold &hold) { return hold.until <= now; });
        }
    }

    int playerHoldMount(lua_State *L) {
        const double seconds = luaL_optnumber(L, 1, kDefaultSeconds);
        if (!std::isfinite(seconds) || seconds <= 0.0 || seconds > kMaxSeconds)
            luaL_error(L, "Player.holdMount: seconds must be above 0 and at most %g", kMaxSeconds);
        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "Player.holdMount needs an active mod");
        dropLapsed();
        const Clock::time_point until =
            Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
        for (Hold &hold: sHolds) {
            if (hold.modId == owner) {
                hold.until = until;
                return 0;
            }
        }
        sHolds.push_back({owner, until});
        return 0;
    }

    int playerReleaseMount(lua_State *) {
        const std::string &owner = activeModId();
        std::erase_if(sHolds, [&](const Hold &hold) { return hold.modId == owner; });
        return 0;
    }

    bool blockMount(fopAc_ac_c *mount) {
        if (sHolds.empty() || !mount || fopAcM_GetName(mount) != fpcNm_HORSE_e)
            return false;
        dropLapsed();
        if (sHolds.empty())
            return false;
        queueGameEvent("game:mountBlocked", {{"horse", static_cast<double>(fopAcM_GetID(mount))}});
        return true;
    }

    MountHoldManager &MountHoldManager::instance() {
        static MountHoldManager sInstance;
        return sInstance;
    }

    void MountHoldManager::onModUnload(std::string_view modId) {
        std::erase_if(sHolds, [modId](const Hold &hold) { return hold.modId == modId; });
    }

    void MountHoldManager::onShutdown() {
        sHolds.clear();
    }
}
