#include "cr/mod/api/darknut.hpp"

#include "cr/mod/api/enemies.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/game_api.hpp"

#include "SSystem/SComponent/c_lib.h"
#include "SSystem/SComponent/c_math.h"
#include "SSystem/SComponent/c_xyz.h"
#include "d/actor/d_a_b_tn.h"
#include "d/actor/d_a_player.h"
#include "d/d_com_inf_game.h"
#include "d/d_s_play.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"
#include "m_Do/m_Do_ext.h"
#include "m_Do/m_Do_mtx.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>

namespace cr::mod::api {
    namespace {
        template <typename Tag, typename Tag::Type Member>
        struct Opened {
            friend constexpr typename Tag::Type memberOf(Tag) {
                return Member;
            }
        };

        struct Mode {
            using Type = int daB_TN_c::*;
            friend constexpr Type memberOf(Mode);
        };
        struct Step {
            using Type = int daB_TN_c::*;
            friend constexpr Type memberOf(Step);
        };
        struct BrokenParts {
            using Type = int daB_TN_c::*;
            friend constexpr Type memberOf(BrokenParts);
        };
        struct Kind {
            using Type = u8 daB_TN_c::*;
            friend constexpr Type memberOf(Kind);
        };
        struct PartStates {
            using Type = u16 (daB_TN_c::*)[16];
            friend constexpr Type memberOf(PartStates);
        };
        struct SafeTimer {
            using Type = f32 daB_TN_c::*;
            friend constexpr Type memberOf(SafeTimer);
        };
        struct Guards {
            using Type = bool daB_TN_c::*;
            friend constexpr Type memberOf(Guards);
        };
        struct TurnsNeck {
            using Type = bool daB_TN_c::*;
            friend constexpr Type memberOf(TurnsNeck);
        };
        struct BodyMotion {
            using Type = mDoExt_McaMorfSO *daB_TN_c::*;
            friend constexpr Type memberOf(BodyMotion);
        };
        struct SwordMotion {
            using Type = mDoExt_McaMorfSO *daB_TN_c::*;
            friend constexpr Type memberOf(SwordMotion);
        };
        struct Voice {
            using Type = Z2CreatureEnemy daB_TN_c::*;
            friend constexpr Type memberOf(Voice);
        };
        struct Ground {
            using Type = dBgS_ObjAcch daB_TN_c::*;
            friend constexpr Type memberOf(Ground);
        };
        struct Contact {
            using Type = dCcD_Stts daB_TN_c::*;
            friend constexpr Type memberOf(Contact);
        };
        struct HeadSpheres {
            using Type = dCcD_Sph (daB_TN_c::*)[3];
            friend constexpr Type memberOf(HeadSpheres);
        };
        struct BodySpheres {
            using Type = dCcD_Sph (daB_TN_c::*)[3];
            friend constexpr Type memberOf(BodySpheres);
        };
        struct ShieldSphere {
            using Type = dCcD_Sph daB_TN_c::*;
            friend constexpr Type memberOf(ShieldSphere);
        };

        template struct Opened<Mode, &daB_TN_c::mActionMode1>;
        template struct Opened<Step, &daB_TN_c::mActionMode2>;
        template struct Opened<BrokenParts, &daB_TN_c::mNextBreakPart>;
        template struct Opened<Kind, &daB_TN_c::mType>;
        template struct Opened<PartStates, &daB_TN_c::mStates>;
        template struct Opened<SafeTimer, &daB_TN_c::mInvincibilityTimer>;
        template struct Opened<Guards, &daB_TN_c::field_0xa91>;
        template struct Opened<TurnsNeck, &daB_TN_c::mUpdateNeckAngle>;
        template struct Opened<BodyMotion, &daB_TN_c::mpModelMorf2>;
        template struct Opened<SwordMotion, &daB_TN_c::mpModelMorf1>;
        template struct Opened<Voice, &daB_TN_c::mSound>;
        template struct Opened<Ground, &daB_TN_c::mAcch>;
        template struct Opened<Contact, &daB_TN_c::mStts1>;
        template struct Opened<HeadSpheres, &daB_TN_c::mSphA>;
        template struct Opened<BodySpheres, &daB_TN_c::mSphB>;
        template struct Opened<ShieldSphere, &daB_TN_c::mSphC>;

        constexpr int kFallMotion = 0x04;
        constexpr int kSwingMotion = 0x15;
        constexpr int kWaitMotion = 0x2A;
        constexpr int kWalkMotion = 0x2D;
        constexpr f32 kKneeFrame = 33.0f;
        constexpr f32 kKneelFrame = 45.0f;
        constexpr f32 kDropSwordFrame = 3.0f;
        constexpr f32 kSwingFrame = 15.0f;
        constexpr f32 kSwordOnFrame = 13.0f;
        constexpr f32 kSwordOffFrame = 38.0f;
        constexpr f32 kRiseSpeed = 1.5f;
        constexpr f32 kRiseTicks = kKneelFrame / kRiseSpeed;
        constexpr f32 kTicksPerSecond = 30.0f;
        constexpr f32 kReached = 40.0f;
        constexpr f32 kWalkMotionPace = 4.7f;
        constexpr f32 kFellBelow = 200.0f;
        constexpr f32 kAroundRoom = 60.0f;
        constexpr f32 kAroundStep = 6.0f;
        constexpr int kLoop = 2;
        constexpr int kOnce = 0;
        constexpr int kSwordPart = 13;
        constexpr int kDrawnSwordPart = 15;
        constexpr int kAllParts = 13;
        constexpr int kMostKeptParts = 8;
        constexpr int kLoosened = 2;
        constexpr u8 kPlainKind = 1;

        enum class Task { none, down, walk, strike, kneel };

        struct Warden {
            std::string modId;
            Task task = Task::none;
            int keptParts = -1;
            bool hasArea = false;
            cXyz center;
            f32 radius = 0.0f;
            f32 blockRadius = 0.0f;
            cXyz goal;
            cXyz face;
            f32 walkSpeed = 10.0f;
            f32 windup = 36.0f;
            f32 ticks = 0.0f;
            bool begun = false;
            bool arrived = false;
            int strikes = 0;
        };

        std::unordered_map<fpc_ProcID, Warden> sWardens;

        template <typename Tag>
        auto &part(daB_TN_c *boss, Tag tag) {
            return boss->*memberOf(tag);
        }

        daB_TN_c *darknutOf(fpc_ProcID id) {
            fopAc_ac_c *actor = inPlayScene() ? fopAcM_SearchByID(id) : nullptr;
            if (!actor || fopAcM_GetName(actor) != fpcNm_B_TN_e || !part(static_cast<daB_TN_c *>(actor), BodyMotion{}))
                return nullptr;
            return static_cast<daB_TN_c *>(actor);
        }

        void forgetHits(daB_TN_c *boss) {
            for (int i = 0; i < 3; ++i) {
                part(boss, HeadSpheres{})[i].ClrTgHit();
                part(boss, BodySpheres{})[i].ClrTgHit();
            }
            part(boss, ShieldSphere{}).ClrTgHit();
        }

        void aimPoint(daB_TN_c *boss) {
            mDoMtx_stack_c::copy(part(boss, BodyMotion{})->getModel()->getAnmMtx(5));
            mDoMtx_stack_c::multVecZero(&boss->eyePos);
            boss->attention_info.position = boss->eyePos;
            boss->attention_info.position.y += 50.0f;
        }

        void runBody(daB_TN_c *boss, bool canBeHit) {
            const s8 reverb = dComIfGp_getReverb(fopAcM_GetRoomNo(boss));
            f32 &safe = part(boss, SafeTimer{});
            safe = countDown(safe);
            boss->calcPartMove();
            fopAcM_posMoveF(boss, part(boss, Contact{}).GetCCMoveP());
            part(boss, Ground{}).CrrPos(dComIfG_Bgsp());
            part(boss, BodyMotion{})->play(0, reverb);
            part(boss, SwordMotion{})->play(0, reverb);
            boss->mtx_set();
            if (canBeHit) {
                boss->cc_set();
                return;
            }
            part(boss, Contact{}).Move();
            aimPoint(boss);
        }

        void lowerSword(daB_TN_c *boss) {
            boss->setSwordAtBit(0);
            boss->setSwordAtBreak(1);
            part(boss, ShieldSphere{}).OffAtSetBit();
        }

        void turnTo(daB_TN_c *boss, const cXyz &point) {
            const s16 wanted = cLib_targetAngleY(&boss->current.pos, &point);
            cLib_addCalcAngleS(&boss->shape_angle.y, wanted, 4, 0x800, 16);
            boss->current.angle.y = boss->shape_angle.y;
        }

        void finishTask(Warden &warden) {
            warden.task = Task::none;
            warden.begun = false;
            warden.ticks = 0.0f;
        }

        void fallToKnees(daB_TN_c *boss, bool dropsSword) {
            mDoExt_McaMorfSO *motion = part(boss, BodyMotion{});
            if (dropsSword && motion->checkFrame(kDropSwordFrame) && part(boss, PartStates{})[kDrawnSwordPart] == 1)
                part(boss, PartStates{})[kDrawnSwordPart] = kLoosened;
            if (motion->checkFrame(kKneeFrame))
                part(boss, Voice{}).startCreatureSound(Z2SE_EN_TN_HIZA, 0, -1);
            if (motion->getPlaySpeed() > 0.0f && motion->getFrame() >= kKneelFrame)
                motion->setPlaySpeed(0.0f);
        }

        void beginFall(daB_TN_c *boss, Warden &warden) {
            warden.begun = true;
            lowerSword(boss);
            boss->speedF = 0.0f;
            boss->speed.set(0.0f, 0.0f, 0.0f);
            boss->gravity = -5.0f;
            part(boss, TurnsNeck{}) = false;
            boss->setBck(kFallMotion, kOnce, 3.0f, 1.0f);
            part(boss, Voice{}).startCreatureVoice(Z2SE_EN_TN_V_DMG_2, -1);
        }

        bool runDown(daB_TN_c *boss, Warden &warden) {
            if (!warden.begun) {
                boss->setBreakPart(kAllParts);
                part(boss, BrokenParts{}) = kAllParts;
                boss->setActionMode(daB_TN_c::ACT_CHANGEDEMO, daB_TN_c::ACTION2_0_e);
                beginFall(boss, warden);
            }
            fallToKnees(boss, false);
            warden.ticks -= DELTA_TIME;
            mDoExt_McaMorfSO *motion = part(boss, BodyMotion{});
            if (warden.ticks <= kRiseTicks && motion->getPlaySpeed() == 0.0f)
                motion->setPlaySpeed(-kRiseSpeed);
            runBody(boss, false);
            if (warden.ticks <= 0.0f) {
                forgetHits(boss);
                finishTask(warden);
            }
            return true;
        }

        bool runKneel(daB_TN_c *boss, Warden &warden) {
            if (!warden.begun) {
                boss->setActionMode(daB_TN_c::ACT_CHANGEDEMO, daB_TN_c::ACTION2_0_e);
                beginFall(boss, warden);
            }
            fallToKnees(boss, true);
            runBody(boss, false);
            return true;
        }

        bool runWalk(daB_TN_c *boss, Warden &warden) {
            int &mode = part(boss, Mode{});
            if (!warden.begun) {
                if (mode != daB_TN_c::ACT_CHASEL)
                    return false;
                const int step = part(boss, Step{});
                const bool jumping = step >= daB_TN_c::ACTION2_6_e && step <= daB_TN_c::ACTION2_15_e;
                if (jumping || !part(boss, Ground{}).ChkGroundHit())
                    return false;
                warden.begun = true;
                warden.arrived = false;
                lowerSword(boss);
                part(boss, Step{}) = daB_TN_c::ACTION2_3_e;
                boss->setBck(kWalkMotion, kLoop, 10.0f, warden.walkSpeed / kWalkMotionPace);
                part(boss, Guards{}) = true;
            }
            boss->damage_check();
            if (mode != daB_TN_c::ACT_CHASEL) {
                warden.begun = false;
                return false;
            }
            const f32 alongX = warden.goal.x - boss->current.pos.x;
            const f32 alongZ = warden.goal.z - boss->current.pos.z;
            if (!warden.arrived && alongX * alongX + alongZ * alongZ < kReached * kReached) {
                warden.arrived = true;
                boss->setBck(kWaitMotion, kLoop, 10.0f, 1.0f);
            }
            turnTo(boss, warden.arrived ? warden.face : warden.goal);
            boss->speedF = warden.arrived ? 0.0f : warden.walkSpeed;
            runBody(boss, true);
            return true;
        }

        bool runStrike(daB_TN_c *boss, Warden &warden) {
            int &mode = part(boss, Mode{});
            mDoExt_McaMorfSO *motion = part(boss, BodyMotion{});
            if (!warden.begun) {
                if (mode < daB_TN_c::ACT_CHASEL || mode == daB_TN_c::ACT_ENDING) {
                    finishTask(warden);
                    return false;
                }
                warden.begun = true;
                lowerSword(boss);
                boss->speed.set(0.0f, 0.0f, 0.0f);
                boss->gravity = -5.0f;
                boss->setBck(kSwingMotion, kOnce, 3.0f, kSwingFrame / warden.windup);
            }
            boss->damage_check();
            if (mode == daB_TN_c::ACT_ENDING) {
                finishTask(warden);
                return false;
            }
            boss->setActionMode(daB_TN_c::ACT_ATTACKL, daB_TN_c::ACTION2_102_e);
            boss->speedF = 0.0f;
            if (motion->getFrame() < kSwingFrame)
                turnTo(boss, warden.face);
            if (motion->checkFrame(kSwordOnFrame))
                boss->setSwordAtBit(1);
            if (motion->checkFrame(kSwingFrame)) {
                motion->setPlaySpeed(1.0f);
                part(boss, Voice{}).startCreatureSound(Z2SE_EN_TN_SWD_S, 0, -1);
                ++warden.strikes;
            }
            if (motion->checkFrame(kSwordOffFrame))
                boss->setSwordAtBit(0);
            const bool done = motion->isStop() != 0;
            runBody(boss, true);
            if (done) {
                lowerSword(boss);
                boss->setActionMode(daB_TN_c::ACT_CHASEL, daB_TN_c::ACTION2_0_e);
                finishTask(warden);
            }
            return true;
        }

        void keepInArea(daB_TN_c *boss, const Warden &warden) {
            if (!warden.hasArea)
                return;
            cXyz &pos = boss->current.pos;
            if (!(pos.y > warden.center.y - kFellBelow)) {
                pos.set(warden.center.x, warden.center.y, warden.center.z - (warden.blockRadius + warden.radius) * 0.5f);
                boss->old.pos = pos;
                boss->speed.set(0.0f, 0.0f, 0.0f);
                return;
            }
            f32 x = pos.x - warden.center.x;
            f32 z = pos.z - warden.center.z;
            f32 away = std::sqrt(x * x + z * z);
            if (away < 1.0f) {
                x = 0.0f;
                z = -1.0f;
                away = 1.0f;
            }
            const f32 allowed = std::clamp(away, warden.blockRadius, warden.radius);
            if (allowed != away) {
                pos.x = warden.center.x + x / away * allowed;
                pos.z = warden.center.z + z / away * allowed;
            }
            const fopAc_ac_c *player = dComIfGp_getPlayer(0);
            if (!player || warden.blockRadius <= 0.0f || boss->speedF == 0.0f || allowed > warden.blockRadius + kAroundRoom)
                return;
            const f32 playerX = player->current.pos.x - warden.center.x;
            const f32 playerZ = player->current.pos.z - warden.center.z;
            if (x * playerX + z * playerZ > 0.0f)
                return;
            const f32 side = x * playerZ - z * playerX >= 0.0f ? 1.0f : -1.0f;
            pos.x -= z / away * side * kAroundStep * DELTA_TIME;
            pos.z += x / away * side * kAroundStep * DELTA_TIME;
        }

        const char *formName(daB_TN_c *boss) {
            const int mode = part(boss, Mode{});
            if (mode < daB_TN_c::ACT_CHANGEDEMO)
                return "armored";
            if (mode == daB_TN_c::ACT_CHANGEDEMO)
                return "changing";
            return mode == daB_TN_c::ACT_ENDING ? "ending" : "open";
        }

        const char *taskName(Task task) {
            switch (task) {
            case Task::down:
                return "down";
            case Task::walk:
                return "walk";
            case Task::strike:
                return "strike";
            case Task::kneel:
                return "kneel";
            case Task::none:
                break;
            }
            return "none";
        }

        fpc_ProcID checkId(lua_State *L, const char *what) {
            const double value = luaL_checknumber(L, 1);
            if (!(value >= 0.0 && value < static_cast<double>(static_cast<fpc_ProcID>(fpcM_UNK_PROCESS_ID_e))) || std::floor(value) != value)
                luaL_error(L, "%s: the actor id %g is not valid", what, value);
            return static_cast<fpc_ProcID>(value);
        }

        f32 numberOf(lua_State *L, int table, const char *field, double fallback, double low, double high, const char *what) {
            double value = fallback;
            if (lua_istable(L, table)) {
                lua_getfield(L, table, field);
                if (!lua_isnil(L, -1))
                    value = luaL_checknumber(L, -1);
                lua_pop(L, 1);
            }
            if (!(value >= low && value <= high))
                luaL_error(L, "%s: %s must be %g to %g", what, field, low, high);
            return static_cast<f32>(value);
        }

        cXyz pointOf(lua_State *L, int table, const char *field, const cXyz *fallback, const char *what) {
            if (lua_istable(L, table)) {
                lua_getfield(L, table, field);
                if (lua_istable(L, -1)) {
                    const int inner = lua_gettop(L);
                    constexpr double far = 1000000.0;
                    const cXyz point(numberOf(L, inner, "x", far * 2.0, -far, far, what),
                                     numberOf(L, inner, "y", far * 2.0, -far, far, what),
                                     numberOf(L, inner, "z", far * 2.0, -far, far, what));
                    lua_pop(L, 1);
                    return point;
                }
                lua_pop(L, 1);
            }
            if (!fallback)
                luaL_error(L, "%s: needs %s = { x, y, z }", what, field);
            return *fallback;
        }

        void start(Warden &warden, Task task) {
            finishTask(warden);
            warden.task = task;
            warden.arrived = false;
        }

        void defeat(daB_TN_c *boss, Warden &warden) {
            const bool kneeling = warden.task == Task::kneel && warden.begun;
            finishTask(warden);
            boss->attention_info.flags = 0;
            boss->health = 0;
            boss->setActionMode(daB_TN_c::ACT_ENDING, kneeling ? daB_TN_c::ACTION2_1_e : daB_TN_c::ACTION2_0_e);
            if (kneeling)
                part(boss, BodyMotion{})->setPlaySpeed(1.0f);
            else
                lowerSword(boss);
            enemyDefeated(boss, "sword");
        }

        void moveTo(daB_TN_c *boss, const cXyz &pos) {
            boss->current.pos = pos;
            boss->old.pos = pos;
            boss->speed.set(0.0f, 0.0f, 0.0f);
        }
    }

    int actorsDarknut(lua_State *L) {
        const fpc_ProcID id = checkId(L, "Actors.darknut");
        daB_TN_c *boss = darknutOf(id);
        if (!boss) {
            lua_pushnil(L);
            return 1;
        }
        const auto found = sWardens.find(id);
        const Warden *warden = found != sWardens.end() ? &found->second : nullptr;
        lua_createtable(L, 0, 6);
        lua_pushstring(L, formName(boss));
        lua_setfield(L, -2, "form");
        lua_pushstring(L, taskName(warden ? warden->task : Task::none));
        lua_setfield(L, -2, "order");
        lua_pushboolean(L, warden && warden->task == Task::walk && warden->begun && warden->arrived ? 1 : 0);
        lua_setfield(L, -2, "arrived");
        lua_pushinteger(L, warden ? warden->strikes : 0);
        lua_setfield(L, -2, "strikes");
        lua_pushinteger(L, part(boss, BrokenParts{}));
        lua_setfield(L, -2, "brokenParts");
        lua_pushboolean(L, part(boss, Kind{}) == kPlainKind ? 1 : 0);
        lua_setfield(L, -2, "plain");
        return 1;
    }

    int actorsOrderDarknut(lua_State *L) {
        constexpr const char *what = "Actors.orderDarknut";
        const fpc_ProcID id = checkId(L, what);
        const std::string order = luaL_checkstring(L, 2);
        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "%s needs an active mod", what);
        daB_TN_c *boss = darknutOf(id);
        if (!boss || part(boss, Kind{}) != kPlainKind || part(boss, Mode{}) == daB_TN_c::ACT_ENDING) {
            lua_pushboolean(L, 0);
            return 1;
        }
        Warden &warden = sWardens[id];
        warden.modId = owner;
        const bool armored = part(boss, Mode{}) < daB_TN_c::ACT_CHANGEDEMO;
        bool taken = true;
        if (order == "area") {
            warden.center = pointOf(L, 3, "center", nullptr, what);
            warden.radius = numberOf(L, 3, "radius", 0.0, 1.0, 100000.0, what);
            warden.blockRadius = numberOf(L, 3, "blockRadius", 0.0, 0.0, warden.radius, what);
            warden.hasArea = true;
        } else if (order == "keepArmor") {
            warden.keptParts = static_cast<int>(numberOf(L, 3, "parts", 0.0, 0.0, kMostKeptParts, what));
        } else if (order == "breakArmor") {
            taken = armored;
            if (taken) {
                const f32 seconds = numberOf(L, 3, "seconds", 8.0, 2.0, 60.0, what);
                start(warden, Task::down);
                warden.keptParts = -1;
                warden.ticks = seconds * kTicksPerSecond;
            }
        } else if (order == "walk") {
            taken = !armored;
            const cXyz goal = pointOf(L, 3, "pos", nullptr, what);
            const cXyz face = pointOf(L, 3, "face", &goal, what);
            const f32 speed = numberOf(L, 3, "speed", 10.0, 1.0, 40.0, what);
            if (taken) {
                start(warden, Task::walk);
                warden.goal = goal;
                warden.face = face;
                warden.walkSpeed = speed;
            }
        } else if (order == "strike") {
            taken = !armored && part(boss, Mode{}) != daB_TN_c::ACT_CHANGEDEMO;
            const cXyz face = pointOf(L, 3, "face", nullptr, what);
            const f32 seconds = numberOf(L, 3, "windup", 1.2, 0.2, 5.0, what);
            if (taken) {
                start(warden, Task::strike);
                warden.face = face;
                warden.windup = seconds * kTicksPerSecond;
            }
        } else if (order == "kneel") {
            taken = !armored;
            if (taken && warden.task != Task::kneel)
                start(warden, Task::kneel);
        } else if (order == "free") {
            taken = warden.task == Task::walk || warden.task == Task::strike;
            if (taken) {
                if (warden.begun && part(boss, Mode{}) >= daB_TN_c::ACT_CHASEL) {
                    lowerSword(boss);
                    boss->setActionMode(daB_TN_c::ACT_CHASEL, daB_TN_c::ACTION2_0_e);
                }
                finishTask(warden);
            }
        } else if (order == "defeat") {
            defeat(boss, warden);
        } else if (order == "place") {
            moveTo(boss, pointOf(L, 3, "pos", nullptr, what));
        } else {
            luaL_error(L, "%s: the order '%s' does not exist", what, order.c_str());
        }
        lua_pushboolean(L, taken ? 1 : 0);
        return 1;
    }

    bool darknutDirected(const fopAc_ac_c *actor) {
        if (sWardens.empty() || dComIfGp_event_runCheck())
            return false;
        const auto found = sWardens.find(fopAcM_GetID(actor));
        if (found == sWardens.end())
            return false;
        daB_TN_c *boss = darknutOf(found->first);
        if (!boss)
            return false;
        Warden &warden = found->second;
        if (warden.keptParts >= 0 && part(boss, Mode{}) < daB_TN_c::ACT_CHANGEDEMO)
            part(boss, BrokenParts{}) = std::min(part(boss, BrokenParts{}), warden.keptParts);
        if (part(boss, Mode{}) != daB_TN_c::ACT_ENDING)
            keepInArea(boss, warden);
        if (warden.task == Task::none)
            return false;
        boss->old = boss->current;
        switch (warden.task) {
        case Task::down:
            return runDown(boss, warden);
        case Task::walk:
            return runWalk(boss, warden);
        case Task::strike:
            return runStrike(boss, warden);
        case Task::kneel:
            return runKneel(boss, warden);
        case Task::none:
            break;
        }
        return false;
    }

    DarknutManager &DarknutManager::instance() {
        static DarknutManager sInstance;
        return sInstance;
    }

    void DarknutManager::onModUnload(std::string_view modId) {
        std::erase_if(sWardens, [modId](const auto &entry) { return entry.second.modId == modId; });
    }

    void DarknutManager::onShutdown() {
        sWardens.clear();
    }

    void DarknutManager::onUpdate() {
        if (sWardens.empty())
            return;
        if (!inPlayScene()) {
            sWardens.clear();
            return;
        }
        std::erase_if(sWardens, [](const auto &entry) { return fopAcM_SearchByID(entry.first) == nullptr; });
    }
}
