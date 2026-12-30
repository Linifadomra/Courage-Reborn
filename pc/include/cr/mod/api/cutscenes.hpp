#pragma once

#include "cr/mod/module.hpp"

#include <string_view>

struct lua_State;

namespace cr::mod::api {
    int worldPlayCutscene(lua_State *L);

    int worldCutscenePlaying(lua_State *L);

    int worldCutsceneFrame(lua_State *L);

    int worldFreezeCutscene(lua_State *L);

    bool demoMessagesHidden();

    float demoStepFrames(int frame, float step);

    class CutsceneManager : public IModModule {
    public:
        static CutsceneManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        CutsceneManager() = default;
    };
}
