#include "cr/mod/api/exits.hpp"

#include "cr/mod/context.hpp"

#include <lua.h>
#include <lualib.h>

#include <chrono>
#include <string>
#include <vector>

namespace cr::mod::api {
    namespace {
        using Clock = std::chrono::steady_clock;

        constexpr std::chrono::milliseconds kHoldTime{1000};
        constexpr int kMaxExit = 0xFF;

        struct Hold {
            std::string modId;
            int exit;
            Clock::time_point until;
        };

        std::vector<Hold> sHolds;

        int checkExit(lua_State *L, const char *what) {
            const int exit = luaL_checkinteger(L, 1);
            if (exit < 0 || exit > kMaxExit)
                luaL_error(L, "%s: exit %d is out of range (0 to %d)", what, exit, kMaxExit);
            return exit;
        }

        void dropLapsed() {
            const Clock::time_point now = Clock::now();
            std::erase_if(sHolds, [now](const Hold &hold) { return hold.until <= now; });
        }
    }

    int worldHoldExit(lua_State *L) {
        const int exit = checkExit(L, "World.holdExit");
        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "World.holdExit needs an active mod");
        dropLapsed();
        const Clock::time_point until = Clock::now() + kHoldTime;
        for (Hold &hold: sHolds) {
            if (hold.exit == exit && hold.modId == owner) {
                hold.until = until;
                return 0;
            }
        }
        sHolds.push_back({owner, exit, until});
        return 0;
    }

    int worldReleaseExit(lua_State *L) {
        const int exit = checkExit(L, "World.releaseExit");
        const std::string &owner = activeModId();
        std::erase_if(sHolds, [&](const Hold &hold) { return hold.exit == exit && hold.modId == owner; });
        return 0;
    }

    bool sceneExitHeld(int exit) {
        if (sHolds.empty())
            return false;
        dropLapsed();
        for (const Hold &hold: sHolds) {
            if (hold.exit == exit)
                return true;
        }
        return false;
    }

    ExitHoldManager &ExitHoldManager::instance() {
        static ExitHoldManager sInstance;
        return sInstance;
    }

    void ExitHoldManager::onModUnload(std::string_view modId) {
        std::erase_if(sHolds, [modId](const Hold &hold) { return hold.modId == modId; });
    }

    void ExitHoldManager::onShutdown() {
        sHolds.clear();
    }
}
