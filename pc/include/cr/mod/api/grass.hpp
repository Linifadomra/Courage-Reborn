#pragma once

#include "cr/mod/module.hpp"

#include <string_view>

struct lua_State;

namespace cr::mod::api {
    int openCourageGrass(lua_State *L);

    void hitGrassField();

    void drawGrassField();

    bool isCuttingGrassField();

    class GrassManager : public IModModule {
    public:
        static GrassManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

    private:
        GrassManager() = default;
    };
}
