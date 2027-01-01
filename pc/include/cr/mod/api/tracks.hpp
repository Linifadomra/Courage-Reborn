#pragma once

#include "cr/mod/module.hpp"

#include <string_view>

struct lua_State;

namespace cr::mod::api {
    int audioLoadTrack(lua_State *L);

    int audioAddLayer(lua_State *L);

    int audioFreeTrack(lua_State *L);

    int audioStartTrack(lua_State *L);

    int audioStopTrack(lua_State *L);

    int audioFadeLayer(lua_State *L);

    int audioTrackTime(lua_State *L);

    class TrackManager : public IModModule {
    public:
        static TrackManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        TrackManager() = default;
    };
}
