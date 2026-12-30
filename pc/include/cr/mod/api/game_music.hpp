#pragma once

#include "cr/mod/module.hpp"

#include <string_view>

struct lua_State;

namespace cr::mod::api {
    int audioPlayBgm(lua_State *L);

    int audioStopBgm(lua_State *L);

    int audioBgmPlaying(lua_State *L);

    class GameMusicManager : public IModModule {
    public:
        static GameMusicManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        GameMusicManager() = default;
    };
}
