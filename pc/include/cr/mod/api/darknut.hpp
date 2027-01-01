#pragma once

#include "cr/mod/module.hpp"

#include <string_view>

struct lua_State;
class fopAc_ac_c;

namespace cr::mod::api {
    int actorsDarknut(lua_State *L);

    int actorsOrderDarknut(lua_State *L);

    bool darknutDirected(const fopAc_ac_c *actor);

    class DarknutManager : public IModModule {
    public:
        static DarknutManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        DarknutManager() = default;
    };
}
