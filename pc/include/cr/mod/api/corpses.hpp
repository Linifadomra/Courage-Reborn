#pragma once

#include "cr/mod/module.hpp"

#include <string_view>

struct lua_State;
class fopAc_ac_c;
struct cXyz;
class J3DModel;

namespace cr::mod::api {
    int actorsIdOf(lua_State *L);

    int actorsHoldCorpse(lua_State *L);

    int actorsCorpses(lua_State *L);

    int actorsReleaseCorpse(lua_State *L);

    bool holdCorpse(const fopAc_ac_c *actor, const cXyz *pos, unsigned char size, unsigned char type,
                    unsigned char enemyId);

    bool keepCorpse(fopAc_ac_c *actor);

    bool corpseHeld(const fopAc_ac_c *actor);

    void corpseDrawBegin(const fopAc_ac_c *actor);

    void corpseDrawEnd();

    void corpseModel(J3DModel *model);

    class CorpseManager : public IModModule {
    public:
        static CorpseManager &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        CorpseManager() = default;
    };
}
