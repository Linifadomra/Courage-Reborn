#include "cr/mod/game_api.hpp"

#include "cr/mod/api/holds.hpp"
#include "cr/mod/api/items.hpp"
#include "cr/mod/api/mounts.hpp"
#include "cr/mod/api/player.hpp"
#include "cr/mod/api/world_props.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/lua_util.hpp"
#include "cr/mod/runtime.hpp"

#include "SSystem/SComponent/c_m3d.h"
#include "SSystem/SComponent/c_math.h"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_horse.h"
#include "d/actor/d_a_mg_rod.h"
#include "d/actor/d_a_player.h"
#include "d/d_attention.h"
#include "d/d_camera.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "d/d_meter2.h"
#include "d/d_meter2_info.h"
#include "d/d_save.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_manager.h"
#include "f_pc/f_pc_name.h"
#include "m_Do/m_Do_mtx.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace cr::mod {
    namespace {
        constexpr int kMaxHealthFloor = 0xFF;

        constexpr float kFramesPerSecond = 30.0f;

        constexpr float kPlacedCameraHeight = 120.0f;
        constexpr float kPlacedCameraRise = 80.0f;
        constexpr float kPlacedCameraDistance = 420.0f;

        std::set<std::string, std::less<> > sControlLockers;
        std::string sActionOwner;
        bool sActionHeld = false;
        std::map<std::string, int, std::less<> > sHealthFloors;

        int highestHealthFloor() {
            int highest = 0;
            for (const auto &[modId, floor]: sHealthFloors)
                highest = std::max(highest, floor);
            return highest;
        }

        fopAc_ac_c *linkActor() {
            if (!gameReady())
                return nullptr;
            return dComIfGp_getLinkPlayer();
        }

        int checkRange(lua_State *L, int index, int minValue, int maxValue, const char *what) {
            const double value = luaL_checknumber(L, index);
            if (!(value >= minValue && value <= maxValue))
                luaL_error(L, "%s: value %g is out of range (%d..%d)", what, value, minValue, maxValue);
            return static_cast<int>(value);
        }

        int getHearts(lua_State *L) {
            lua_pushinteger(L, dComIfGs_getLife());
            return 1;
        }

        int setHearts(lua_State *L) {
            requireGameReady(L, "Player.set_hearts");
            const int life = checkRange(L, 1, 0, 0xFFFF, "Player.set_hearts");
            dComIfGs_setLife(static_cast<u16>(std::min<int>(life, dComIfGs_getMaxLifeGauge())));
            return 0;
        }

        int getMaxHearts(lua_State *L) {
            lua_pushinteger(L, dComIfGs_getMaxLifeGauge());
            return 1;
        }

        int setMaxHearts(lua_State *L) {
            requireGameReady(L, "Player.set_max_hearts");
            constexpr int kPiecesPerHeart = 5;
            constexpr int kQuartersPerHeart = 4;
            constexpr int kMaxPieces = 0xFF;
            const int pieces = dComIfGs_getMaxLife() % kPiecesPerHeart;
            const int maxGauge = (kMaxPieces - pieces) / kPiecesPerHeart * kQuartersPerHeart;
            const int gauge = checkRange(L, 1, kQuartersPerHeart, maxGauge, "Player.set_max_hearts");
            if (gauge % kQuartersPerHeart != 0)
                luaL_error(L, "Player.set_max_hearts: %d is not a whole number of hearts (multiple of 4)", gauge);
            dComIfGs_setMaxLife(static_cast<u8>(gauge / kQuartersPerHeart * kPiecesPerHeart + pieces));
            if (dComIfGs_getLife() > gauge)
                dComIfGs_setLife(static_cast<u16>(gauge));
            return 0;
        }

        int getMagic(lua_State *L) {
            lua_pushinteger(L, dComIfGs_getMagic());
            return 1;
        }

        int setMagic(lua_State *L) {
            requireGameReady(L, "Player.set_magic");
            const int magic = checkRange(L, 1, 0, 0xFF, "Player.set_magic");
            dComIfGs_setMagic(static_cast<u8>(std::min<int>(magic, dComIfGs_getMaxMagic())));
            return 0;
        }

        int getMaxMagic(lua_State *L) {
            lua_pushinteger(L, dComIfGs_getMaxMagic());
            return 1;
        }

        int getRupees(lua_State *L) {
            lua_pushinteger(L, dComIfGs_getRupee());
            return 1;
        }

        int setRupees(lua_State *L) {
            requireGameReady(L, "Player.set_rupees");
            const int rupees = checkRange(L, 1, 0, 0xFFFF, "Player.set_rupees");
            dComIfGs_setRupee(static_cast<u16>(std::min<int>(rupees, dComIfGs_getRupeeMax())));
            return 0;
        }

        int getMaxRupees(lua_State *L) {
            lua_pushinteger(L, dComIfGs_getRupeeMax());
            return 1;
        }

        void lookFromBehind(const cXyz &position, s16 angle) {
            camera_process_class *camera = dComIfGp_getCamera(0);
            if (!camera)
                return;
            const cXyz center(position.x, position.y + kPlacedCameraHeight, position.z);
            const cXyz eye(center.x - cM_ssin(angle) * kPlacedCameraDistance, center.y + kPlacedCameraRise,
                           center.z - cM_scos(angle) * kPlacedCameraDistance);
            camera->mCamera.Reset(center, eye);
        }

        int place(lua_State *L) {
            constexpr const char *what = "Player.place";
            requireGameReady(L, what);
            const cXyz position = api::checkWorldPosition(L, 1, what);
            const s16 angle = static_cast<s16>(checkRange(L, 2, -0x8000, 0xFFFF, what));
            daAlink_c *link = linkActor() ? daAlink_getAlinkActorClass() : nullptr;
            if (!link || link->checkEventRun() || link->checkRide()) {
                lua_pushboolean(L, 0);
                return 1;
            }
            link->setPlayerPosAndAngle(&position, angle, TRUE);
            link->speed.set(0.0f, 0.0f, 0.0f);
            link->speedF = 0.0f;
            link->mNormalSpeed = 0.0f;
            lookFromBehind(position, angle);
            lua_pushboolean(L, 1);
            return 1;
        }

        int getPosition(lua_State *L) {
            fopAc_ac_c *player = linkActor();
            if (!player) {
                lua_pushnil(L);
                return 1;
            }
            const cXyz *position = fopAcM_GetPosition_p(player);
            lua_pushnumber(L, position->x);
            lua_pushnumber(L, position->y);
            lua_pushnumber(L, position->z);
            return 3;
        }

        int actor(lua_State *L) {
            fopAc_ac_c *player = linkActor();
            if (player)
                lua_pushlightuserdata(L, player);
            else
                lua_pushnil(L);
            return 1;
        }

        int attention(lua_State *L) {
            dAttention_c *attention = linkActor() ? dComIfGp_getAttention() : nullptr;
            if (attention)
                lua_pushlightuserdata(L, attention);
            else
                lua_pushnil(L);
            return 1;
        }

        void setBoolean(lua_State *L, const char *key, bool value) {
            lua_pushboolean(L, value ? 1 : 0);
            lua_setfield(L, -2, key);
        }

        void setNumber(lua_State *L, const char *key, double value) {
            lua_pushnumber(L, value);
            lua_setfield(L, -2, key);
        }

        int combatState(lua_State *L) {
            daAlink_c *link = linkActor() ? daAlink_getAlinkActorClass() : nullptr;
            if (!link) {
                lua_pushnil(L);
                return 1;
            }

            const bool swordEquipped = link->checkItemSwordEquip();
            lua_createtable(L, 0, 12);
            setBoolean(L, "sword_equipped", swordEquipped);
            setBoolean(L, "sword_available", link->checkSwordDraw());
            setBoolean(L, "item_equipped", !link->checkNoEquipItem() && !swordEquipped);
            setNumber(L, "equip_item", link->mEquipItem);
            setNumber(L, "proc_id", link->mProcID);
            setBoolean(L, "target_is_enemy", link->checkEnemyAttentionLock() != 0);

            bool lockedOn = false;
            int lockType = -1;
            bool enemyNear = false;
            float enemyDist = 0.0f;
            fopAc_ac_c *target = nullptr;
            if (dAttention_c *attention = dComIfGp_getAttention()) {
                lockedOn = attention->LockonTruth();
                target = attention->LockonTarget(0);
                if (dAttList_c *list = attention->GetLockonList(0))
                    lockType = static_cast<int>(list->mType);
                enemyNear = attention->mEnemyActorID != fpcM_ERROR_PROCESS_ID_e;
                enemyDist = attention->mEnemyDist;
            }
            setNumber(L, "do_status", dComIfGp_getDoStatus());
            setBoolean(L, "far_talk", api::farTalkOffered());
            setBoolean(L, "locked_on", lockedOn);
            setNumber(L, "lock_type", lockType);
            setBoolean(L, "enemy_near", enemyNear);
            setNumber(L, "enemy_dist", enemyDist);
            if (target) {
                lua_pushlightuserdata(L, target);
                lua_setfield(L, -2, "target");
            }
            return 1;
        }

        int facing(lua_State *L) {
            fopAc_ac_c *player = linkActor();
            if (!player) {
                lua_pushnil(L);
                return 1;
            }
            lua_createtable(L, 0, 5);
            setNumber(L, "angle_y", player->shape_angle.y);
            setNumber(L, "move_angle_y", player->current.angle.y);
            setNumber(L, "speed", player->speedF);
            setBoolean(L, "is_wolf", daPy_py_c::checkNowWolf() != 0);
            setBoolean(L, "on_horse", static_cast<daPy_py_c *>(player)->checkHorseRide() != 0);
            return 1;
        }

        int horse(lua_State *L) {
            fopAc_ac_c *player = linkActor();
            daHorse_c *horseActor = dComIfGp_getHorseActor();
            if (!player || !horseActor || !static_cast<daPy_py_c *>(player)->checkHorseRide()) {
                lua_pushnil(L);
                return 1;
            }
            lua_createtable(L, 0, 4);
            setNumber(L, "spurs", dMeter2Info_getHorseLifeCount());
            setNumber(L, "max_spurs", 6);
            setNumber(L, "recover", horseActor->m_lashRecoverTime);
            setBoolean(L, "rodeo", horseActor->checkRodeoMode() != 0);
            return 1;
        }
        struct ProcContext {
            int proc;
            const char *context;
        };

        constexpr ProcContext kProcContexts[] = {
            {daAlink_c::PROC_HAWK_CATCH, "hawk"},
            {daAlink_c::PROC_HAWK_SUBJECT, "hawk"},
            {daAlink_c::PROC_GRASS_WHISTLE_WAIT, "whistle"},
            {daAlink_c::PROC_BOW_SUBJECT, "bowAim"},
            {daAlink_c::PROC_BOW_MOVE, "bowAim"},
            {daAlink_c::PROC_HORSE_BOW_SUBJECT, "bowAim"},
            {daAlink_c::PROC_HORSE_BOW_MOVE, "bowAim"},
            {daAlink_c::PROC_CANOE_BOW_SUBJECT, "bowAim"},
            {daAlink_c::PROC_CANOE_BOW_MOVE, "bowAim"},
            {daAlink_c::PROC_BOOMERANG_SUBJECT, "boomerangAim"},
            {daAlink_c::PROC_BOOMERANG_MOVE, "boomerangAim"},
            {daAlink_c::PROC_HORSE_BOOMERANG_SUBJECT, "boomerangAim"},
            {daAlink_c::PROC_HORSE_BOOMERANG_MOVE, "boomerangAim"},
            {daAlink_c::PROC_CANOE_BOOMERANG_SUBJECT, "boomerangAim"},
            {daAlink_c::PROC_CANOE_BOOMERANG_MOVE, "boomerangAim"},
            {daAlink_c::PROC_HOOKSHOT_SUBJECT, "clawshotAim"},
            {daAlink_c::PROC_HOOKSHOT_MOVE, "clawshotAim"},
            {daAlink_c::PROC_HORSE_HOOKSHOT_SUBJECT, "clawshotAim"},
            {daAlink_c::PROC_HORSE_HOOKSHOT_MOVE, "clawshotAim"},
            {daAlink_c::PROC_CANOE_HOOKSHOT_SUBJECT, "clawshotAim"},
            {daAlink_c::PROC_CANOE_HOOKSHOT_MOVE, "clawshotAim"},
            {daAlink_c::PROC_SWIM_HOOKSHOT_SUBJECT, "clawshotAim"},
            {daAlink_c::PROC_SWIM_HOOKSHOT_MOVE, "clawshotAim"},
            {daAlink_c::PROC_HOOKSHOT_ROOF_WAIT, "clawshotAim"},
            {daAlink_c::PROC_HOOKSHOT_ROOF_SHOOT, "clawshotAim"},
            {daAlink_c::PROC_HOOKSHOT_WALL_WAIT, "clawshotAim"},
            {daAlink_c::PROC_HOOKSHOT_WALL_SHOOT, "clawshotAim"},
            {daAlink_c::PROC_COPY_ROD_SUBJECT, "dominionRodAim"},
            {daAlink_c::PROC_COPY_ROD_MOVE, "dominionRodAim"},
            {daAlink_c::PROC_IRON_BALL_SUBJECT, "ballAndChainAim"},
            {daAlink_c::PROC_IRON_BALL_MOVE, "ballAndChainAim"},
            {daAlink_c::PROC_SUBJECTIVITY, "firstPerson"},
            {daAlink_c::PROC_SWIM_SUBJECTIVITY, "firstPerson"},
            {daAlink_c::PROC_HORSE_SUBJECTIVITY, "firstPerson"},
            {daAlink_c::PROC_CANOE_SUBJECTIVITY, "firstPerson"},
            {daAlink_c::PROC_BOARD_SUBJECTIVITY, "firstPerson"},
            {daAlink_c::PROC_TALK, "talking"},
            {daAlink_c::PROC_WOLF_ENEMY_HANG_BITE, "wolfHangBite"},
            {daAlink_c::PROC_BOSS_BODY_HANG, "bossHang"},
        };

        const char *procContext(const daAlink_c *link) {
            for (const ProcContext &entry: kProcContexts) {
                if (link->mProcID == entry.proc)
                    return entry.context;
            }
            return nullptr;
        }

        const char *heldToolContext(const daAlink_c *link) {
            switch (link->mEquipItem) {
                case dItemNo_BOW_e:
                case dItemNo_BOMB_ARROW_e:
                case dItemNo_HAWK_ARROW_e:
                    return "bow";
                case dItemNo_PACHINKO_e:
                    return "slingshot";
                case dItemNo_BOOMERANG_e:
                    return "boomerang";
                case dItemNo_HOOKSHOT_e:
                case dItemNo_W_HOOKSHOT_e:
                    return "clawshot";
                case dItemNo_COPY_ROD_e:
                    return "dominionRod";
                case dItemNo_IRONBALL_e:
                    return "ballAndChain";
                default:
                    return nullptr;
            }
        }

        const char *bobberContext(const dmg_rod_class *rod) {
            switch (rod->action) {
                case ACTION_UKI_READY:
                    return "fishingRod";
                case ACTION_UKI_STANDBY:
                    return rod->field_0x10a5 != 0 ? "fishingBite" : "fishing";
                case ACTION_UKI_HIT:
                    return "fishingHooked";
                default:
                    return nullptr;
            }
        }

        const char *fishingContext() {
            const auto *rod = reinterpret_cast<const dmg_rod_class *>(fopAcM_SearchByName(fpcNm_MG_ROD_e));
            if (rod == nullptr)
                return nullptr;
            return rod->kind == MG_ROD_KIND_LURE ? "lureFishing" : bobberContext(rod);
        }

        const char *mountName(const daAlink_c *link) {
            if (link->checkHorseRide())
                return "horse";
            if (link->checkBoarRide())
                return "boar";
            if (link->checkCanoeRide())
                return "canoe";
            if (link->checkBoardRide())
                return "snowboard";
            if (link->checkSpinnerRide())
                return "spinner";
            return nullptr;
        }

        bool procBetween(const daAlink_c *link, int first, int last) {
            return link->mProcID >= first && link->mProcID <= last;
        }

        bool swimming(const daAlink_c *link) {
            return procBetween(link, daAlink_c::PROC_SWIM_UP, daAlink_c::PROC_SWIM_DAMAGE) ||
                   procBetween(link, daAlink_c::PROC_WOLF_SWIM_UP, daAlink_c::PROC_WOLF_SWIM_END_WAIT);
        }

        bool combatLocked() {
            dAttention_c *attention = dComIfGp_getAttention();
            if (attention == nullptr || !attention->Lockon())
                return false;
            fopAc_ac_c *target = attention->LockonTarget(0);
            return target == nullptr || fopAcM_GetGroup(target) != fopAc_NPC_e;
        }

        const char *lockOnContext() {
            if (daPy_py_c::checkNowWolf())
                return "wolfLockOn";
            switch (dComIfGp_getDoStatus()) {
                case BUTTON_STATUS_FINISH:
                    return "lockOnFinish";
                case BUTTON_STATUS_HELM_SPLITTER:
                    return "lockOnHelmSplitter";
                default:
                    return "lockOn";
            }
        }

        const char *controlContext(const daAlink_c *link, const char *mount) {
            const char *fromProc = procContext(link);
            if (fromProc != nullptr) {
                const bool sling = link->mEquipItem == dItemNo_PACHINKO_e && std::string_view(fromProc) == "bowAim";
                return sling ? "slingshotAim" : fromProc;
            }
            if (dComIfGp_event_runCheck())
                return "event";
            if (const char *fishing = fishingContext())
                return fishing;
            const bool locked = combatLocked();
            if (const char *held = heldToolContext(link); held != nullptr && !locked)
                return held;
            if (mount != nullptr)
                return link->checkHorseRide() ? "riding" : mount;
            if (procBetween(link, daAlink_c::PROC_SUMOU_READY, daAlink_c::PROC_SUMOU_SHIKO))
                return "sumo";
            if (swimming(link))
                return "swimming";
            if (locked)
                return lockOnContext();
            if (daPy_py_c::checkNowWolf())
                return "wolf";
            return "none";
        }

        int context(lua_State *L) {
            const daAlink_c *link = linkActor() ? daAlink_getAlinkActorClass() : nullptr;
            if (!link) {
                lua_pushliteral(L, "none");
                return 1;
            }
            const char *mount = mountName(link);
            const char *id = controlContext(link, mount);
            lua_pushstring(L, id);
            lua_createtable(L, 0, 6);
            setNumber(L, "proc_id", link->mProcID);
            setBoolean(L, "wolf", daPy_py_c::checkNowWolf() != 0);
            setBoolean(L, "locked_on", combatLocked());
            setNumber(L, "do_status", dComIfGp_getDoStatus());
            if (mount != nullptr) {
                lua_pushstring(L, mount);
                lua_setfield(L, -2, "mount");
            }
            const bool usesItemButton = heldToolContext(link) != nullptr && link->mSelectItemId < 2;
            if (usesItemButton) {
                lua_pushstring(L, link->mSelectItemId == 0 ? "X" : "Y");
                lua_setfield(L, -2, "item_button");
            }
            return 2;
        }

        int keys(lua_State *L) {
            stage_stag_info_class *stageInfo = linkActor() ? dComIfGp_getStage()->getStagInfo() : nullptr;
            dMeter2_c *meter = dMeter2Info_getMeterClass();
            const u32 stageType = stageInfo ? dStage_stagInfo_GetSTType(stageInfo) : ST_FIELD;
            const bool inDungeon = stageType == ST_DUNGEON || stageType == ST_BOSS_ROOM;
            lua_createtable(L, 0, 3);
            setNumber(L, "small", stageInfo ? dComIfGs_getKeyNum() : 0);
            setBoolean(L, "boss", inDungeon && dComIfGs_isDungeonItemBossKey() != 0);
            setBoolean(L, "shown", stageInfo != nullptr && meter != nullptr && meter->isKeyVisible() != 0);
            return 1;
        }

        bool atDigSpot() {
            dAttention_c *attention = dComIfGp_getAttention();
            dAttList_c *action = attention ? attention->getActionBtnB() : nullptr;
            fopAc_ac_c *spot = action && action->mType == fopAc_attn_ETC_e ? action->getActor() : nullptr;
            if (spot == nullptr)
                return false;
            switch (fopAcM_GetName(spot)) {
                case fpcNm_Obj_Digpl_e:
                case fpcNm_Obj_Digholl_e:
                case fpcNm_Obj_DigSnow_e:
                case fpcNm_Obj_Lv4DigSand_e:
                    return true;
                default:
                    return false;
            }
        }

        bool wolfSensesUnlocked() {
            return dComIfGs_isEventBit(dSv_event_flag_c::F_0550) != 0;
        }

        int wolf(lua_State *L) {
            const daAlink_c *link = linkActor() ? daAlink_getAlinkActorClass() : nullptr;
            if (!link || !daPy_py_c::checkNowWolf()) {
                lua_pushnil(L);
                return 1;
            }
            const bool digging = link->mProcID == daAlink_c::PROC_WOLF_DIG ||
                                 link->mProcID == daAlink_c::PROC_WOLF_DIG_THROUGH;
            lua_createtable(L, 0, 5);
            setBoolean(L, "senses_unlocked", wolfSensesUnlocked());
            setBoolean(L, "senses_on", link->checkWolfEyeUp() != 0);
            setBoolean(L, "dig_spot", atDigSpot());
            setBoolean(L, "digging", digging);
            setBoolean(L, "midna", link->checkMidnaRide() != 0);
            return 1;
        }

        int failWolfAction(lua_State *L, const char *reason) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, reason);
            return 2;
        }

        int wolfAction(lua_State *L) {
            const char *action = luaL_checkstring(L, 1);
            const bool senses = std::strcmp(action, "senses") == 0;
            if (!senses && std::strcmp(action, "dig") != 0)
                luaL_error(L, "Player.wolfAction: action must be \"dig\" or \"senses\", got \"%s\"", action);

            const daAlink_c *link = linkActor() ? daAlink_getAlinkActorClass() : nullptr;
            if (!link)
                return failWolfAction(L, "not in game");
            if (!daPy_py_c::checkNowWolf())
                return failWolfAction(L, "not wolf");
            if (link->checkEventRun())
                return failWolfAction(L, "event");
            if (dMeter2Info_getPauseStatus() != 0)
                return failWolfAction(L, "paused");
            if (senses && !wolfSensesUnlocked())
                return failWolfAction(L, "locked");

            api::tapItemButton(senses ? SELECT_ITEM_X : SELECT_ITEM_Y);
            lua_pushboolean(L, 1);
            return 1;
        }

        int eyeGaze(lua_State *L) {
            fopAc_ac_c *player = linkActor();
            daAlink_c *link = player ? static_cast<daAlink_c *>(player) : nullptr;
            if (!link || !link->field_0x2180[0] || !link->field_0x2180[1] || daPy_py_c::checkNowWolf()) {
                lua_pushnil(L);
                return 1;
            }
            lua_createtable(L, 0, 4);
            setBoolean(L, "active", daAlink_matAnm_c::getEyeMoveFlg());
            setNumber(L, "x_left", *link->field_0x2180[0]->getNowOffsetXP());
            setNumber(L, "x_right", *link->field_0x2180[1]->getNowOffsetXP());
            setNumber(L, "y", *link->field_0x2180[0]->getNowOffsetYP());
            return 1;
        }

        void setVector(lua_State *L, const char *key, const cXyz &value) {
            lua_createtable(L, 0, 3);
            setNumber(L, "x", value.x);
            setNumber(L, "y", value.y);
            setNumber(L, "z", value.z);
            lua_setfield(L, -2, key);
        }

        int head(lua_State *L) {
            daAlink_c *link = linkActor() ? daAlink_getAlinkActorClass() : nullptr;
            if (!link || !link->mpLinkModel) {
                lua_pushnil(L);
                return 1;
            }
            cXyz joint;
            mDoMtx_multVecZero(link->getHeadMtx(), &joint);
            lua_createtable(L, 0, 8);
            setNumber(L, "x", joint.x);
            setNumber(L, "y", joint.y);
            setNumber(L, "z", joint.z);
            setNumber(L, "joint", link->field_0x30b4);
            setVector(L, "center", link->field_0x34e0);
            setVector(L, "top", link->getHeadTopPos());
            setVector(L, "eye", link->eyePos);
            setBoolean(L, "wolf", daPy_py_c::checkNowWolf() != 0);
            return 1;
        }

        int water(lua_State *L) {
            const daAlink_c *link = linkActor() ? daAlink_getAlinkActorClass() : nullptr;
            if (!link) {
                lua_pushnil(L);
                return 1;
            }
            const bool hasSurface = link->mWaterY > -G_CM3D_F_INF;
            const bool isSwimming = swimming(link);
            lua_createtable(L, 0, 5);
            setBoolean(L, "swimming", isSwimming);
            setBoolean(L, "wading", link->checkWaterInMove() != 0);
            setBoolean(L, "in_water", isSwimming || (hasSurface && link->current.pos.y < link->mWaterY));
            if (hasSurface) {
                setNumber(L, "surface_y", link->mWaterY);
                setNumber(L, "depth", link->mWaterY - link->current.pos.y);
            }
            return 1;
        }

        bool actionRunning(const daAlink_c *link) {
            return link->mProcID == daAlink_c::PROC_MOD_ACTION;
        }

        bool actionStarting(const daAlink_c *link) {
            return link->mProcID == daAlink_c::PROC_PREACTION_UNEQUIP &&
                   link->field_0x3198 == daAlink_c::PROC_MOD_ACTION;
        }

        bool canStartAction(const daAlink_c *link) {
            switch (link->mProcID) {
                case daAlink_c::PROC_SERVICE_WAIT:
                case daAlink_c::PROC_TIRED_WAIT:
                case daAlink_c::PROC_WAIT:
                case daAlink_c::PROC_MOVE:
                case daAlink_c::PROC_ATN_MOVE:
                case daAlink_c::PROC_ATN_ACTOR_WAIT:
                case daAlink_c::PROC_ATN_ACTOR_MOVE:
                case daAlink_c::PROC_WAIT_TURN:
                case daAlink_c::PROC_MOVE_TURN:
                case daAlink_c::PROC_WOLF_SERVICE_WAIT:
                case daAlink_c::PROC_WOLF_TIRED_WAIT:
                case daAlink_c::PROC_WOLF_WAIT:
                case daAlink_c::PROC_WOLF_MOVE:
                case daAlink_c::PROC_WOLF_ATN_AC_MOVE:
                    return true;
                default:
                    return false;
            }
        }

        float actionGrabFrame() {
            return daPy_py_c::checkNowWolf() ? api::wolfGatherAnim.grabFrame : api::humanGatherGrabFrame;
        }

        bool actionHolding(const daAlink_c *link) {
            return actionRunning(link) && link->mProcVar2.field_0x300c != 0;
        }

        bool wantsHold(lua_State *L, int index) {
            if (lua_isnoneornil(L, index))
                return false;
            luaL_checktype(L, index, LUA_TTABLE);
            lua_getfield(L, index, "hold");
            const bool hold = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            return hold;
        }

        void stopLinkAction(daAlink_c *link) {
            if (actionRunning(link) || actionStarting(link))
                link->checkWaitAction();
            sActionOwner.clear();
            sActionHeld = false;
        }

        int failAction(lua_State *L, const char *reason) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, reason);
            return 2;
        }

        void faceActionTarget(lua_State *L, int index, daAlink_c *link) {
            if (!lua_istable(L, index))
                return;
            lua_getfield(L, index, "x");
            lua_getfield(L, index, "z");
            const bool hasTarget = lua_isnumber(L, -2) && lua_isnumber(L, -1);
            const f32 dx = static_cast<f32>(lua_tonumber(L, -2)) - link->current.pos.x;
            const f32 dz = static_cast<f32>(lua_tonumber(L, -1)) - link->current.pos.z;
            lua_pop(L, 2);
            if (hasTarget && dx * dx + dz * dz > 1.0f)
                link->shape_angle.y = cM_atan2s(dx, dz);
        }

        int playAction(lua_State *L) {
            const char *name = luaL_checkstring(L, 1);
            if (std::strcmp(name, "gather") != 0)
                luaL_error(L, "Player.playAction: action must be \"gather\", got \"%s\"", name);
            const std::string &owner = activeModId();
            if (owner.empty())
                luaL_error(L, "Player.playAction needs an active mod");
            const bool hold = wantsHold(L, 3);

            daAlink_c *link = linkActor() ? daAlink_getAlinkActorClass() : nullptr;
            if (!link)
                return failAction(L, "not in game");
            if (link->checkEventRun())
                return failAction(L, "event");
            if (dMeter2Info_getPauseStatus() != 0)
                return failAction(L, "paused");
            if (link->checkDeadHP())
                return failAction(L, "dead");
            if (!canStartAction(link))
                return failAction(L, "busy");
            if (!link->mLinkAcch.ChkGroundHit())
                return failAction(L, "airborne");
            if (link->mGrabItemAcKeep.getActor() != nullptr)
                return failAction(L, "carrying");

            const bool wolf = daPy_py_c::checkNowWolf() != 0;
            const bool unequipFirst = !wolf && link->mEquipItem != dItemNo_NONE_e;
            faceActionTarget(L, 2, link);
            sActionHeld = hold;
            if (unequipFirst)
                link->procPreActionUnequipInit(daAlink_c::PROC_MOD_ACTION, nullptr);
            else
                link->procModActionInit();
            sActionOwner = owner;

            const daAlinkHIO_anm_c &scoop = daAlinkHIO_bottle_c0::m.mScoopAnm;
            const f32 speed = wolf ? daAlinkHIO_wlChain_c0::m.mDigAnm.mSpeed : scoop.mSpeed;
            const f32 startFrame = wolf ? api::wolfGatherAnim.startFrame : scoop.mStartFrame;
            const f32 endFrame = wolf ? api::wolfGatherAnim.endFrame : scoop.mEndFrame;
            lua_pushboolean(L, 1);
            lua_createtable(L, 0, 5);
            setBoolean(L, "hold", hold);
            setNumber(L, "grab", (actionGrabFrame() - startFrame) / speed / kFramesPerSecond);
            setNumber(L, "duration", (endFrame - startFrame) / speed / kFramesPerSecond);
            setBoolean(L, "starting", unequipFirst);
            setBoolean(L, "wolf", wolf);
            return 2;
        }

        int action(lua_State *L) {
            const daAlink_c *link = linkActor() ? daAlink_getAlinkActorClass() : nullptr;
            const bool running = link && actionRunning(link);
            if (!running && !(link && actionStarting(link))) {
                sActionOwner.clear();
                lua_pushnil(L);
                return 1;
            }
            const f32 frame = running ? link->mUnderFrameCtrl[0].getFrame() : 0.0f;
            const bool holding = running && actionHolding(link);
            const bool posed = daPy_py_c::checkNowWolf() || frame >= api::humanGatherGrabFrame;
            const bool grabbed = running && !holding && frame > actionGrabFrame();
            lua_createtable(L, 0, 3);
            lua_pushstring(L, "gather");
            lua_setfield(L, -2, "name");
            lua_pushstring(L, !running ? "starting" : holding && posed ? "holding" : grabbed ? "grabbed" : "windup");
            lua_setfield(L, -2, "phase");
            setNumber(L, "frame", frame);
            return 1;
        }

        int stopAction(lua_State *L) {
            daAlink_c *link = linkActor() ? daAlink_getAlinkActorClass() : nullptr;
            const bool active = link && (actionRunning(link) || actionStarting(link));
            if (active)
                stopLinkAction(link);
            lua_pushboolean(L, active);
            return 1;
        }

        int releaseAction(lua_State *L) {
            const daAlink_c *link = linkActor() ? daAlink_getAlinkActorClass() : nullptr;
            const bool held = sActionHeld && link && (actionHolding(link) || actionStarting(link));
            sActionHeld = false;
            lua_pushboolean(L, held);
            return 1;
        }

        int lockControl(lua_State *L) {
            luaL_checktype(L, 1, LUA_TBOOLEAN);
            const std::string &owner = activeModId();
            if (owner.empty())
                luaL_error(L, "Player.lockControl needs an active mod");
            if (lua_toboolean(L, 1))
                sControlLockers.insert(owner);
            else
                sControlLockers.erase(owner);
            return 0;
        }

        int setHealthFloor(lua_State *L) {
            constexpr const char *what = "Player.setHealthFloor";
            const int floor = lua_isnoneornil(L, 1) ? 0 : checkRange(L, 1, 0, kMaxHealthFloor, what);
            const std::string &owner = activeModId();
            if (owner.empty())
                luaL_error(L, "%s needs an active mod", what);
            if (floor > 0)
                sHealthFloors.insert_or_assign(owner, floor);
            else
                sHealthFloors.erase(owner);
            lua_pushboolean(L, 1);
            return 1;
        }
    }

    bool api::playerActionHeld() {
        return sActionHeld;
    }

    bool api::playerControlLocked() {
        return !sControlLockers.empty();
    }

    int api::flooredPlayerDamage(int damage) {
        if (sHealthFloors.empty())
            return damage;
        const int pending = static_cast<int>(dComIfGp_getItemLifeCount());
        const int life = std::min<int>(dComIfGs_getLife() + pending, dComIfGs_getMaxLifeGauge());
        return std::clamp(life - highestHealthFloor(), 0, damage);
    }

    void api::releasePlayer(std::string_view modId) {
        if (const auto it = sControlLockers.find(modId); it != sControlLockers.end())
            sControlLockers.erase(it);
        if (const auto it = sHealthFloors.find(modId); it != sHealthFloors.end())
            sHealthFloors.erase(it);
        if (sActionOwner == modId) {
            if (linkActor())
                stopLinkAction(daAlink_getAlinkActorClass());
            sActionOwner.clear();
        }
    }

    int openCouragePlayer(lua_State *L) {
        lua_createtable(L, 0, 34);
        lua::setFunction(L, "get_hearts", getHearts);
        lua::setFunction(L, "set_hearts", setHearts);
        lua::setFunction(L, "get_max_hearts", getMaxHearts);
        lua::setFunction(L, "set_max_hearts", setMaxHearts);
        lua::setFunction(L, "get_magic", getMagic);
        lua::setFunction(L, "set_magic", setMagic);
        lua::setFunction(L, "get_max_magic", getMaxMagic);
        lua::setFunction(L, "get_rupees", getRupees);
        lua::setFunction(L, "set_rupees", setRupees);
        lua::setFunction(L, "get_max_rupees", getMaxRupees);
        lua::setFunction(L, "get_position", getPosition);
        lua::setFunction(L, "place", place);
        lua::setFunction(L, "actor", actor);
        lua::setFunction(L, "attention", attention);
        lua::setFunction(L, "combat_state", combatState);
        lua::setFunction(L, "facing", facing);
        lua::setFunction(L, "horse", horse);
        lua::setFunction(L, "eye_gaze", eyeGaze);
        lua::setFunction(L, "context", context);
        lua::setFunction(L, "keys", keys);
        lua::setFunction(L, "wolf", wolf);
        lua::setFunction(L, "wolfAction", wolfAction);
        lua::setFunction(L, "lockControl", lockControl);
        lua::setFunction(L, "playAction", playAction);
        lua::setFunction(L, "action", action);
        lua::setFunction(L, "stopAction", stopAction);
        lua::setFunction(L, "releaseAction", releaseAction);
        lua::setFunction(L, "setHealthFloor", setHealthFloor);
        lua::setFunction(L, "head", head);
        lua::setFunction(L, "water", water);
        lua::setFunction(L, "holdMount", api::playerHoldMount);
        lua::setFunction(L, "releaseMount", api::playerReleaseMount);
        lua::setFunction(L, "holdWhistle", api::playerHoldWhistle);
        lua::setFunction(L, "releaseWhistle", api::playerReleaseWhistle);
        lua::setFunction(L, "holdFarTalk", api::playerHoldFarTalk);
        lua::setFunction(L, "releaseFarTalk", api::playerReleaseFarTalk);
        lua_setreadonly(L, -1, true);
        return 1;
    }
}
