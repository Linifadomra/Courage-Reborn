#pragma once

#include "cr/mod/module.hpp"

#include <string_view>

struct lua_State;

namespace cr::mod::api {
    bool stageFilesExist(std::string_view stage);

    int worldTravel(lua_State *L);

    int worldUnlockDoor(lua_State *L);

    int worldRelockDoor(lua_State *L);

    class UnlockedDoorManager : public IModModule {
    public:
        static UnlockedDoorManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

    private:
        UnlockedDoorManager() = default;
    };
}
