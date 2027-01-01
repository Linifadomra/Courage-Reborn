#pragma once

#include "cr/mod/module.hpp"

#include <string_view>

struct lua_State;
class fopAc_ac_c;

namespace cr::mod::api {
    int actorsSetPace(lua_State *L);

    bool paceHolds(const fopAc_ac_c *actor);

    class PaceManager : public IModModule {
    public:
        static PaceManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        PaceManager() = default;
    };
}
