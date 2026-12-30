#include "cr/mod/api/enemies.hpp"

#include "cr/mod/api/combat.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/events.hpp"
#include "cr/mod/game_api.hpp"
#include "cr/mod/runtime.hpp"

#include "SSystem/SComponent/c_cc_d.h"
#include "SSystem/SComponent/c_xyz.h"
#include "d/actor/d_a_player.h"
#include "d/d_attention.h"
#include "d/d_cc_uty.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_manager.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace cr::mod::api {
    namespace {
        constexpr double kDefaultRadius = 3000.0;
        constexpr float kFallbackHeight = 100.0f;
        constexpr float kMaxHeight = 1000.0f;
        constexpr s8 kProcessRunning = 2;
        constexpr int kMaxHealthValue = 32767;
        constexpr std::size_t kMaxQueuedHits = 256;
        constexpr const char *kDefaultPlayerHitSource = "other";
        constexpr int kFinisherPower = 100;
        constexpr float kHitPause = 10.0f;
        constexpr float kLongHitPause = 20.0f;
        constexpr float kClosedToHits = 1000.0f;
        constexpr float kWolfLieTicks = 30.0f;

        struct HealthFloor {
            std::string modId;
            s16 value;
            std::vector<std::string> sources;
        };

        struct ManagedHealth {
            std::string modId;
            s16 full;
        };

        struct EnemyHitEvent {
            fpc_ProcID id;
            s16 procName;
            int damage;
            int healthBefore;
            int healthAfter;
            const char *source;
        };

        struct PlayerHitEvent {
            int damage;
            const char *source;
            const char *attacker;
            fpc_ProcID attackerId;
        };

        struct PlayerHitSource {
            const char *source = kDefaultPlayerHitSource;
            const char *attacker = "";
            fpc_ProcID attackerId = static_cast<fpc_ProcID>(fpcM_ERROR_PROCESS_ID_e);
        };

        std::unordered_map<fpc_ProcID, s16> sMaxHealth;
        std::unordered_map<fpc_ProcID, HealthFloor> sHealthFloors;
        std::unordered_map<fpc_ProcID, ManagedHealth> sManagedHealth;
        std::vector<EnemyHitEvent> sEnemyHits;
        std::vector<PlayerHitEvent> sPlayerHits;
        PlayerHitSource sPlayerHitSource;

        bool isLivingEnemy(const fopAc_ac_c *actor) {
            return fopAcM_GetGroup(actor) == fopAc_ENEMY_e && actor->state.init_state == kProcessRunning &&
                   actor->health > 0;
        }

        int collectEnemy(void *process, void *list) {
            auto *actor = static_cast<fopAc_ac_c *>(process);
            if (isLivingEnemy(actor))
                static_cast<std::vector<fopAc_ac_c *> *>(list)->push_back(actor);
            return 1;
        }

        std::vector<fopAc_ac_c *> livingEnemies() {
            std::vector<fopAc_ac_c *> enemies;
            fopAcIt_Executor(collectEnemy, &enemies);
            return enemies;
        }

        s16 trackMaxHealth(const fopAc_ac_c *actor) {
            s16 &maxHealth = sMaxHealth[fopAcM_GetID(actor)];
            maxHealth = std::max(maxHealth, actor->health);
            return maxHealth;
        }

        void forgetMissingEnemies(const std::vector<fopAc_ac_c *> &enemies) {
            if (sMaxHealth.size() == enemies.size())
                return;
            std::erase_if(sMaxHealth, [&](const auto &entry) {
                return std::none_of(enemies.begin(), enemies.end(), [&](const fopAc_ac_c *actor) {
                    return fopAcM_GetID(actor) == entry.first;
                });
            });
        }

        void trackLivingEnemies() {
            if (!inPlayScene()) {
                sMaxHealth.clear();
                return;
            }
            const std::vector<fopAc_ac_c *> enemies = livingEnemies();
            forgetMissingEnemies(enemies);
            for (const fopAc_ac_c *actor: enemies)
                trackMaxHealth(actor);
        }

        float headHeight(const fopAc_ac_c *actor) {
            const float top = std::max(actor->eyePos.y, actor->attention_info.position.y) - actor->current.pos.y;
            if (top > 0.0f && top <= kMaxHeight)
                return top;
            return kFallbackHeight;
        }

        fopAc_ac_c *lockedTarget() {
            dAttention_c *attention = dComIfGp_getAttention();
            if (!attention || !attention->LockonTruth())
                return nullptr;
            return attention->LockonTarget(0);
        }

        const char *hitSource(const dCcU_AtInfo &hit) {
            const cCcD_Obj *collider = hit.mpCollider;
            if (!collider)
                return "other";
            if (hit.mHitType == HIT_TYPE_ARROW || collider->ChkAtType(AT_TYPE_ARROW))
                return "arrow";
            if (hit.mHitType == HIT_TYPE_BOMB || collider->ChkAtType(AT_TYPE_BOMB))
                return "bomb";
            if (hit.mHitType == HIT_TYPE_BOOMERANG || collider->ChkAtType(AT_TYPE_BOOMERANG))
                return "boomerang";
            if (collider->ChkAtType(AT_TYPE_SLINGSHOT))
                return "slingshot";
            if (collider->ChkAtType(AT_TYPE_HOOKSHOT))
                return "clawshot";
            if (collider->ChkAtType(AT_TYPE_IRON_BALL))
                return "ballAndChain";
            if (collider->ChkAtType(AT_TYPE_SPINNER))
                return "spinner";
            if (collider->ChkAtType(AT_TYPE_SHIELD_ATTACK))
                return "shield";
            if (collider->ChkAtType(AT_TYPE_THROW_OBJ))
                return "thrown";
            if (collider->ChkAtType(AT_TYPE_MIDNA_LOCK))
                return "midna";
            if (collider->ChkAtType(AT_TYPE_WOLF_ATTACK | AT_TYPE_WOLF_CUT_TURN))
                return "wolf";
            if (collider->ChkAtType(AT_TYPE_NORMAL_SWORD | AT_TYPE_MASTER_SWORD))
                return "sword";
            if (hit.mHitType == HIT_TYPE_LINK_NORMAL_ATTACK)
                return daPy_py_c::checkNowWolf() ? "wolf" : "sword";
            return "other";
        }

        fopAc_ac_c *checkActor(lua_State *L, int index, const char *what) {
            const double value = luaL_checknumber(L, index);
            if (!(value >= 0.0 && value < static_cast<double>(static_cast<fpc_ProcID>(fpcM_UNK_PROCESS_ID_e))) || std::floor(value) != value)
                luaL_error(L, "%s: the actor id %g is not valid", what, value);
            if (!inPlayScene())
                return nullptr;
            fopAc_ac_c *actor = fopAcM_SearchByID(static_cast<fpc_ProcID>(value));
            if (!actor || actor->state.init_state != kProcessRunning)
                return nullptr;
            return actor;
        }

        s16 checkHealthValue(lua_State *L, int index, const char *what) {
            const double value = luaL_checknumber(L, index);
            if (!(value >= 0.0 && value <= kMaxHealthValue))
                luaL_error(L, "%s: health %g is out of range (0..%d)", what, value, kMaxHealthValue);
            return static_cast<s16>(value);
        }

        std::vector<std::string> checkFloorSources(lua_State *L, int index, const char *what) {
            std::vector<std::string> sources;
            luaL_checktype(L, index, LUA_TTABLE);
            const int count = lua_objlen(L, index);
            for (int i = 1; i <= count; ++i) {
                lua_rawgeti(L, index, i);
                if (!lua_isstring(L, -1))
                    luaL_error(L, "%s: sources must be a list of hit source names", what);
                sources.emplace_back(lua_tostring(L, -1));
                lua_pop(L, 1);
            }
            return sources;
        }

        bool floorCovers(const HealthFloor &floor, const char *source) {
            if (floor.sources.empty())
                return true;
            return std::find(floor.sources.begin(), floor.sources.end(), source) != floor.sources.end();
        }

        int setFloor(lua_State *L, const char *what, std::vector<std::string> sources) {
            const fopAc_ac_c *actor = checkActor(L, 1, what);
            const s16 floor = lua_isnoneornil(L, 2) ? 0 : checkHealthValue(L, 2, what);
            const std::string &owner = activeModId();
            if (owner.empty())
                luaL_error(L, "%s needs an active mod", what);
            if (!actor) {
                lua_pushboolean(L, 0);
                return 1;
            }
            if (floor > 0)
                sHealthFloors.insert_or_assign(fopAcM_GetID(actor), HealthFloor{owner, floor, std::move(sources)});
            else
                sHealthFloors.erase(fopAcM_GetID(actor));
            lua_pushboolean(L, 1);
            return 1;
        }

        void forgetMissingFloors() {
            std::erase_if(sHealthFloors, [](const auto &entry) { return fopAcM_SearchByID(entry.first) == nullptr; });
        }

        void forgetMissingManaged() {
            std::erase_if(sManagedHealth, [](const auto &entry) { return fopAcM_SearchByID(entry.first) == nullptr; });
        }

        bool floorHolds(const fopAc_ac_c *enemy, const char *source) {
            const auto floor = sHealthFloors.find(fopAcM_GetID(enemy));
            return floor != sHealthFloors.end() && floorCovers(floor->second, source);
        }

        void reportHit(fopAc_ac_c *enemy, int power, const char *source) {
            const int healthBefore = enemy->health + power;
            if (!sHealthFloors.empty()) {
                if (const auto floor = sHealthFloors.find(fopAcM_GetID(enemy));
                    floor != sHealthFloors.end() && floorCovers(floor->second, source))
                    enemy->health = std::max(enemy->health, floor->second.value);
            }
            if (fopAcM_GetGroup(enemy) != fopAc_ENEMY_e)
                return;
            s16 &maxHealth = sMaxHealth[fopAcM_GetID(enemy)];
            maxHealth = static_cast<s16>(std::clamp<int>(healthBefore, maxHealth, kMaxHealthValue));
            if (sEnemyHits.size() >= kMaxQueuedHits)
                return;
            sEnemyHits.push_back({fopAcM_GetID(enemy), fopAcM_GetProfName(enemy), power, healthBefore,
                                  std::max<int>(enemy->health, 0), source});
        }

        void fireEnemyHits() {
            std::vector<EnemyHitEvent> hits;
            hits.swap(sEnemyHits);
            for (const EnemyHitEvent &hit: hits) {
                const char *name = actorProcName(hit.procName);
                const events::Payload payload = {
                    {"id", static_cast<double>(hit.id)},
                    {"name", std::string(name ? name : "")},
                    {"damage", static_cast<double>(hit.damage)},
                    {"healthBefore", static_cast<double>(hit.healthBefore)},
                    {"healthAfter", static_cast<double>(hit.healthAfter)},
                    {"source", std::string(hit.source)},
                };
                events::fire("game:enemyHit", &payload);
            }
        }

        void firePlayerHits() {
            std::vector<PlayerHitEvent> hits;
            hits.swap(sPlayerHits);
            for (const PlayerHitEvent &hit: hits) {
                events::Payload payload = {
                    {"damage", static_cast<double>(hit.damage)},
                    {"source", std::string(hit.source)},
                    {"attacker", std::string(hit.attacker)},
                };
                if (hit.attackerId != fpcM_ERROR_PROCESS_ID_e)
                    payload.push_back({"attackerId", static_cast<double>(hit.attackerId)});
                events::fire("game:playerHit", &payload);
            }
        }

        void paceDowned(float &hitTimer, float &lieTimer) {
            if (daPy_getPlayerActorClass()->getCutType() == daPy_py_c::CUT_TYPE_DOWN)
                hitTimer = kHitPause;
            if (daPy_py_c::checkNowWolf())
                lieTimer = std::min(lieTimer, kWolfLieTicks);
        }

        void setNumber(lua_State *L, const char *key, double value) {
            lua_pushnumber(L, value);
            lua_setfield(L, -2, key);
        }

        void setBoolean(lua_State *L, const char *key, bool value) {
            lua_pushboolean(L, value ? 1 : 0);
            lua_setfield(L, -2, key);
        }

        void pushEnemy(lua_State *L, const fopAc_ac_c *actor, s16 maxHealth, bool lockedOn) {
            lua_createtable(L, 0, 8);
            setNumber(L, "id", static_cast<double>(fopAcM_GetID(actor)));
            const char *name = actorProcName(fopAcM_GetProfName(actor));
            lua_pushstring(L, name ? name : "");
            lua_setfield(L, -2, "name");
            lua_createtable(L, 0, 3);
            setNumber(L, "x", actor->current.pos.x);
            setNumber(L, "y", actor->current.pos.y);
            setNumber(L, "z", actor->current.pos.z);
            lua_setfield(L, -2, "pos");
            setNumber(L, "height", headHeight(actor));
            setNumber(L, "health", actor->health);
            setNumber(L, "maxHealth", maxHealth);
            setBoolean(L, "alive", true);
            setBoolean(L, "lockedOn", lockedOn);
        }
    }

    int actorsEnemies(lua_State *L) {
        const double radius = luaL_optnumber(L, 1, kDefaultRadius);
        if (!std::isfinite(radius) || radius < 0.0)
            luaL_error(L, "Actors.enemies: radius must be 0 or more");

        lua_newtable(L);
        const fopAc_ac_c *player = inPlayScene() ? dComIfGp_getPlayer(0) : nullptr;
        if (!player)
            return 1;

        const std::vector<fopAc_ac_c *> enemies = livingEnemies();
        const fopAc_ac_c *locked = lockedTarget();
        const double radiusSquared = radius * radius;
        int count = 0;
        for (const fopAc_ac_c *actor: enemies) {
            const s16 maxHealth = trackMaxHealth(actor);
            const double dx = actor->current.pos.x - player->current.pos.x;
            const double dy = actor->current.pos.y - player->current.pos.y;
            const double dz = actor->current.pos.z - player->current.pos.z;
            if (dx * dx + dy * dy + dz * dz > radiusSquared)
                continue;
            pushEnemy(L, actor, maxHealth, actor == locked);
            lua_rawseti(L, -2, ++count);
        }
        return 1;
    }

    int actorsHealth(lua_State *L) {
        const fopAc_ac_c *actor = checkActor(L, 1, "Actors.health");
        if (!actor) {
            lua_pushnil(L);
            return 1;
        }
        lua_pushnumber(L, actor->health);
        lua_pushnumber(L, trackMaxHealth(actor));
        return 2;
    }

    int actorsSetHealth(lua_State *L) {
        constexpr const char *what = "Actors.setHealth";
        fopAc_ac_c *actor = checkActor(L, 1, what);
        const s16 health = checkHealthValue(L, 2, what);
        if (actor) {
            actor->health = health;
            trackMaxHealth(actor);
            if (const std::string &owner = activeModId(); !owner.empty()) {
                ManagedHealth &managed = sManagedHealth[fopAcM_GetID(actor)];
                managed.modId = owner;
                managed.full = std::max(managed.full, health);
            }
        }
        lua_pushboolean(L, actor ? 1 : 0);
        return 1;
    }

    int actorsSetHealthFloor(lua_State *L) {
        return setFloor(L, "Actors.setHealthFloor", {});
    }

    int actorsSetSourceHealthFloor(lua_State *L) {
        constexpr const char *what = "Actors.setSourceHealthFloor";
        return setFloor(L, what, checkFloorSources(L, 3, what));
    }

    void enemyHit(fopAc_ac_c *enemy, const dCcU_AtInfo &hit) {
        reportHit(enemy, hit.mAttackPower, hitSource(hit));
    }

    void enemyTakesHit(fopAc_ac_c *enemy, int power, const char *source) {
        enemy->health -= power;
        reportHit(enemy, power, source);
    }

    bool enemySurvivesBlow(fopAc_ac_c *enemy, int power, const char *source) {
        if (!sManagedHealth.contains(fopAcM_GetID(enemy)) && !floorHolds(enemy, source)) {
            if (enemy->health > 0)
                enemyDefeated(enemy, source);
            return false;
        }
        enemyTakesHit(enemy, power, source);
        if (enemy->health > 0)
            return true;
        enemy->health = 0;
        return false;
    }

    bool enemySurvivesFinisher(fopAc_ac_c *enemy) {
        if (enemy->health <= 0)
            return false;
        return enemySurvivesBlow(enemy, kFinisherPower, daPy_py_c::checkNowWolf() ? "wolf" : "sword");
    }

    bool openWhileDown(const fopEn_enemy_c *enemy, float &hitTimer, float &lieTimer) {
        if (!downedHitsOn() || enemy->health <= 0)
            return false;
        paceDowned(hitTimer, lieTimer);
        return true;
    }

    DownedHit downedHit(fopEn_enemy_c *enemy, dCcD_Sph *spheres, int sphereCount, dCcU_AtInfo &hit, float &hitTimer,
                        float &lieTimer) {
        const bool alreadyOpen = hitTimer <= kLongHitPause;
        if (!downedHitsOn() && !alreadyOpen)
            return DownedHit::Closed;
        if (enemy->health <= 0) {
            if (downedHitsOn())
                hitTimer = kClosedToHits;
            return DownedHit::Closed;
        }
        if (!alreadyOpen)
            hitTimer = kHitPause;
        paceDowned(hitTimer, lieTimer);
        if (hitTimer > 0.0f)
            return DownedHit::Open;

        for (int i = 0; i < sphereCount; ++i) {
            if (enemy->health <= 1)
                spheres[i].SetTgHitMark(CcG_Tg_UNK_MARK_3);
        }
        dCcD_Sph *struck = std::find_if(spheres, spheres + sphereCount,
                                        [](dCcD_Sph &sphere) { return sphere.ChkTgHit() != 0; });
        if (struck == spheres + sphereCount)
            return DownedHit::Open;

        hit.mpCollider = struck->GetTgHitObj();
        cc_at_check(enemy, &hit);
        lieTimer = 0.0f;
        if (enemy->health <= 0) {
            hitTimer = kClosedToHits;
            enemy->onCutDownHitFlg();
            return DownedHit::Killed;
        }
        const bool longPause = hit.mAttackPower > 1 && hit.mpCollider->ChkAtType(AT_TYPE_UNK);
        hitTimer = longPause ? kLongHitPause : kHitPause;
        return DownedHit::Hurt;
    }

    void enemyDefeated(const fopAc_ac_c *enemy, const char *source) {
        if (sEnemyHits.size() >= kMaxQueuedHits)
            return;
        sEnemyHits.push_back({fopAcM_GetID(enemy), fopAcM_GetProfName(enemy), 0, std::max<int>(enemy->health, 0), 0,
                              source});
    }

    void enemyDefeatedBy(const fopAc_ac_c *enemy, const dCcU_AtInfo &hit) {
        enemyDefeated(enemy, hitSource(hit));
    }

    void enemyHitUndone(const fopAc_ac_c *enemy, const dCcU_AtInfo &hit) {
        if (hit.mAttackPower != 0 && !sEnemyHits.empty() && sEnemyHits.back().id == fopAcM_GetID(enemy))
            sEnemyHits.pop_back();
    }

    bool healthManaged(const fopAc_ac_c *enemy) {
        return sManagedHealth.contains(fopAcM_GetID(enemy));
    }

    bool healthBelow(const fopAc_ac_c *enemy, float fraction, int fullHealth) {
        if (const auto managed = sManagedHealth.find(fopAcM_GetID(enemy)); managed != sManagedHealth.end())
            fullHealth = managed->second.full;
        return enemy->health < static_cast<s16>(fullHealth * fraction);
    }

    bool managedAlive(const fopAc_ac_c *enemy) {
        return enemy->health > 0 && healthManaged(enemy);
    }

    bool enemyKeptAlive(const fopAc_ac_c *enemy, const dCcU_AtInfo &hit) {
        if (enemy->health <= 0)
            return false;
        return sManagedHealth.contains(fopAcM_GetID(enemy)) || floorHolds(enemy, hitSource(hit));
    }

    void enemyTouched(fopAc_ac_c *enemy, const dCcU_AtInfo &hit, int touchPower) {
        if (hit.mAttackPower == 0)
            enemyTakesHit(enemy, touchPower, hitSource(hit));
    }

    bool enemySurvivesTouch(fopAc_ac_c *enemy, const dCcU_AtInfo &hit, int touchPower) {
        const char *source = hitSource(hit);
        enemyTouched(enemy, hit, touchPower);
        if (enemy->health > 0) {
            if (sManagedHealth.contains(fopAcM_GetID(enemy)) || floorHolds(enemy, source))
                return true;
            enemyDefeated(enemy, source);
        }
        enemy->health = 0;
        return false;
    }

    bool enemySurvivesKill(fopAc_ac_c *enemy, dCcU_AtInfo &hit) {
        if (!sManagedHealth.contains(fopAcM_GetID(enemy)) && !floorHolds(enemy, hitSource(hit)))
            return false;
        at_power_check(&hit);
        if (hit.mHitType == HIT_TYPE_LINK_NORMAL_ATTACK && !daPy_py_c::checkNowWolf() &&
            daPy_py_c::checkWoodSwordEquip())
            hit.mAttackPower /= 2;
        hit.mAttackPower = std::max<u16>(hit.mAttackPower, 1);
        enemy->health -= hit.mAttackPower;
        enemyHit(enemy, hit);
        if (enemy->health > 0)
            return true;
        enemy->health = 0;
        return false;
    }

    void notePlayerHitSource(const char *source, const fopAc_ac_c *attacker) {
        sPlayerHitSource.source = source;
        const char *name = attacker ? actorProcName(fopAcM_GetProfName(attacker)) : nullptr;
        sPlayerHitSource.attacker = name ? name : "";
        sPlayerHitSource.attackerId = attacker ? fopAcM_GetID(attacker) : fpcM_ERROR_PROCESS_ID_e;
    }

    void playerHit(int damage) {
        const PlayerHitSource noted = sPlayerHitSource;
        sPlayerHitSource = {};
        if (sPlayerHits.size() >= kMaxQueuedHits)
            return;
        sPlayerHits.push_back({damage, noted.source, noted.attacker, noted.attackerId});
    }

    HitEventQueue &HitEventQueue::instance() {
        static HitEventQueue sInstance;
        return sInstance;
    }

    void HitEventQueue::onModUnload(std::string_view modId) {
        std::erase_if(sHealthFloors, [&](const auto &entry) { return entry.second.modId == modId; });
        std::erase_if(sManagedHealth, [&](const auto &entry) { return entry.second.modId == modId; });
    }

    void HitEventQueue::onShutdown() {
        sHealthFloors.clear();
        sManagedHealth.clear();
        sMaxHealth.clear();
        sEnemyHits.clear();
        sPlayerHits.clear();
        sPlayerHitSource = {};
    }

    void HitEventQueue::onUpdate() {
        sPlayerHitSource = {};
        if (!gameReady()) {
            sEnemyHits.clear();
            sPlayerHits.clear();
            sMaxHealth.clear();
            return;
        }
        trackLivingEnemies();
        if (!sHealthFloors.empty())
            forgetMissingFloors();
        if (!sManagedHealth.empty())
            forgetMissingManaged();
        if (!sEnemyHits.empty())
            fireEnemyHits();
        if (!sPlayerHits.empty())
            firePlayerHits();
    }
}
