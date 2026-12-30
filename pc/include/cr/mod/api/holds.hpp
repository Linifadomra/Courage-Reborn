#pragma once

#include "cr/mod/module.hpp"

#include <chrono>
#include <string>
#include <string_view>
#include <vector>

struct lua_State;
class fopAc_ac_c;

namespace cr::mod::api {
    class HoldList {
    public:
        void hold(lua_State *L, const char *what);

        void release();

        bool active();

        void dropMod(std::string_view modId);

        void clear();

    private:
        struct Hold {
            std::string modId;
            std::chrono::steady_clock::time_point until;
        };

        std::vector<Hold> m_holds;
    };

    int playerHoldWhistle(lua_State *L);

    int playerReleaseWhistle(lua_State *L);

    bool blockWhistle(fopAc_ac_c *grass);

    int playerHoldFarTalk(lua_State *L);

    int playerReleaseFarTalk(lua_State *L);

    bool farTalkHeld(float distance);

    bool farTalkOffered();

    int worldHoldAreaEvents(lua_State *L);

    int worldReleaseAreaEvents(lua_State *L);

    bool areaEventsHeld();

    int audioHoldMusic(lua_State *L);

    int audioReleaseMusic(lua_State *L);

    class HoldManager : public IModModule {
    public:
        static HoldManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        HoldManager() = default;
    };
}
