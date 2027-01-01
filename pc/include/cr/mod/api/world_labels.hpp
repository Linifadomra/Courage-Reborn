#pragma once

#include "cr/mod/module.hpp"

#include <string_view>

struct lua_State;

namespace cr::mod::api {
    class WorldLabelManager : public IModModule {
    public:
        static WorldLabelManager &instance();

        void install();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        WorldLabelManager() = default;
    };

    int setWorldLabel(lua_State *L);

    int clearWorldLabel(lua_State *L);
}
