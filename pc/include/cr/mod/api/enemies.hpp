#pragma once

#include "cr/mod/module.hpp"

#include <string_view>

struct lua_State;
class fopAc_ac_c;
class fopEn_enemy_c;
class dCcD_Sph;
struct dCcU_AtInfo;

namespace cr::mod::api {
    int actorsEnemies(lua_State *L);

    int actorsHealth(lua_State *L);

    int actorsSetHealth(lua_State *L);

    int actorsSetHealthFloor(lua_State *L);

    int actorsSetSourceHealthFloor(lua_State *L);

    void enemyHit(fopAc_ac_c *enemy, const dCcU_AtInfo &hit);

    bool healthManaged(const fopAc_ac_c *enemy);

    bool healthBelow(const fopAc_ac_c *enemy, float fraction, int fullHealth);

    bool managedAlive(const fopAc_ac_c *enemy);

    bool enemyKeptAlive(const fopAc_ac_c *enemy, const dCcU_AtInfo &hit);

    void enemyTouched(fopAc_ac_c *enemy, const dCcU_AtInfo &hit, int touchPower);

    bool enemySurvivesTouch(fopAc_ac_c *enemy, const dCcU_AtInfo &hit, int touchPower);

    bool enemySurvivesKill(fopAc_ac_c *enemy, dCcU_AtInfo &hit);

    void enemyTakesHit(fopAc_ac_c *enemy, int power, const char *source);

    bool enemySurvivesBlow(fopAc_ac_c *enemy, int power, const char *source);

    bool enemySurvivesFinisher(fopAc_ac_c *enemy);

    enum class DownedHit { Closed, Open, Hurt, Killed };

    bool openWhileDown(const fopEn_enemy_c *enemy, float &hitTimer, float &lieTimer);

    DownedHit downedHit(fopEn_enemy_c *enemy, dCcD_Sph *spheres, int sphereCount, dCcU_AtInfo &hit, float &hitTimer,
                        float &lieTimer);

    void enemyDefeated(const fopAc_ac_c *enemy, const char *source);

    void enemyDefeatedBy(const fopAc_ac_c *enemy, const dCcU_AtInfo &hit);

    void enemyHitUndone(const fopAc_ac_c *enemy, const dCcU_AtInfo &hit);

    void notePlayerHitSource(const char *source, const fopAc_ac_c *attacker = nullptr);

    void playerHit(int damage);

    class HitEventQueue : public IModModule {
    public:
        static HitEventQueue &instance();

        void onModUnload(std::string_view modId) override;

        void onShutdown() override;

        void onUpdate() override;

    private:
        HitEventQueue() = default;
    };
}
