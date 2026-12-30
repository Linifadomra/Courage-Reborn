#pragma once

#include "cr/mod/module.hpp"

#include <string_view>

struct lua_State;
class fopAc_ac_c;

namespace cr::mod::api {
    int playerHoldMount(lua_State *L);

    int playerReleaseMount(lua_State *L);

    bool blockMount(fopAc_ac_c *mount);

    class MountHoldManager : public IModModule {
    public:
        static MountHoldManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

    private:
        MountHoldManager() = default;
    };
}
