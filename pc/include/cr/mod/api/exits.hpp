#pragma once

#include "cr/mod/module.hpp"

#include <string_view>

struct lua_State;

namespace cr::mod::api {
    int worldHoldExit(lua_State *L);

    int worldReleaseExit(lua_State *L);

    bool sceneExitHeld(int exit);

    class ExitHoldManager : public IModModule {
    public:
        static ExitHoldManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

    private:
        ExitHoldManager() = default;
    };
}
