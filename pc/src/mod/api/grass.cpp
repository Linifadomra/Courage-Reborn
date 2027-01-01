#include "cr/mod/api/grass.hpp"

#include "cr/mod/api/grass_draw.hpp"
#include "cr/mod/api/grass_field.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/lua_util.hpp"

#include "SSystem/SComponent/c_m3d_g_pla.h"
#include "d/actor/d_a_grass.h"
#include "d/actor/d_flower.h"
#include "d/actor/d_grass.h"
#include "d/d_bg_s.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_bg_w_base.h"
#include "d/d_com_inf_game.h"
#include "d/d_kankyo.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_op/f_op_camera_mng.h"
#include "f_op/f_op_overlap_mng.h"
#include "f_pc/f_pc_manager.h"
#include "f_pc/f_pc_name.h"

#include <lua.h>
#include <lualib.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <string>

namespace cr::mod::api {
    namespace {
        constexpr u32 kGrassGround = 4;
        constexpr u8 kGrassSound = 4;
        constexpr u32 kWaterGround = 7;

        constexpr int kCellsPerTick = 16;
        constexpr int kCellsPerLoadingTick = 128;
        constexpr int kSecondLookTicks = 90;

        constexpr f32 kPlantClearance = 45.0f;
        constexpr f32 kObjectClearance = 70.0f;
        constexpr int kMaxObjects = 512;
        constexpr int kMaxObstacles = 96;

        constexpr f32 kHitReach = 700.0f;
        constexpr f32 kHitRadius = 40.0f;
        constexpr f32 kHitHeight = 120.0f;
        constexpr u8 kTouchAndCut = 11;
        constexpr u8 kTouchOnly = 10;
        constexpr u8 kNoDrop = 0xFF;
        constexpr u16 kCutParticle = 0x89D7;

        constexpr double kMinDensity = 0.25;
        constexpr double kMaxDensity = 2.0;
        constexpr double kMinDistance = 1000.0;
        constexpr double kMaxDistance = 5000.0;
        constexpr double kMaxTall = 0.4;

        struct Obstacle {
            f32 x;
            f32 z;
            f32 radius;
        };

        std::string sOwner;
        GrassSettings sSettings;
        bool sCuttable = true;
        bool sRebuild = false;

        GrassField sField;
        GrassPacket sPacket;
        std::array<s16, kGrassRoomCount> sTints{};
        fpc_ProcID sSceneId = fpcM_ERROR_PROCESS_ID_e;
        bool sOutdoors = false;
        u64 sGroundMark = 0;
        int sSecondLook = 0;
        bool sHitsDone = false;
        bool sCutting = false;

        std::array<Obstacle, kMaxObjects> sObjects;
        int sObjectCount = 0;

        int collectObject(void *process, void *) {
            auto *actor = static_cast<fopAc_ac_c *>(process);
            const u8 group = fopAcM_GetGroup(actor);
            const bool isPlaced = group == fopAc_ACTOR_e || group == fopAc_ENV_e;
            const bool isStill = actor->home.pos.x == actor->current.pos.x && actor->home.pos.z == actor->current.pos.z;
            if (isPlaced && isStill && fopAcM_GetName(actor) != fpcNm_GRASS_e && sObjectCount < kMaxObjects)
                sObjects[sObjectCount++] = {actor->current.pos.x, actor->current.pos.z, kObjectClearance};
            return 1;
        }

        class StageGround : public GrassGroundReader {
        public:
            StageGround() {
                sObjectCount = 0;
                fopAcIt_Executor(collectObject, nullptr);
            }

            void enterCell(f32 x, f32 z, f32 size) override {
                count_ = 0;
                const auto keep = [&](const Obstacle &obstacle) {
                    const bool isNear = obstacle.x > x - obstacle.radius && obstacle.x < x + size + obstacle.radius &&
                                        obstacle.z > z - obstacle.radius && obstacle.z < z + size + obstacle.radius;
                    if (isNear && count_ < kMaxObstacles)
                        obstacles_[count_++] = obstacle;
                };
                for (int i = 0; i < sObjectCount; i++)
                    keep(sObjects[i]);
                if (dGrass_packet_c *grass = daGrass_c::getGrass()) {
                    for (const dGrass_data_c &tuft: grass->m_data) {
                        if (tuft.m_state != 0)
                            keep({tuft.m_pos.x, tuft.m_pos.z, kPlantClearance});
                    }
                }
                if (dFlower_packet_c *flowers = daGrass_c::getFlower()) {
                    for (const dFlower_data_c &flower: flowers->m_data) {
                        if (flower.m_state != 0)
                            keep({flower.m_pos.x, flower.m_pos.z, kPlantClearance});
                    }
                }
            }

            GrassGround groundBelow(f32 x, f32 y, f32 z) override {
                dBgS &collision = dComIfG_Bgsp();
                cXyz from(x, y, z);
                check_.SetPos(&from);
                GrassGround ground;
                ground.height = collision.GroundCross(&check_);
                if (ground.height == -G_CM3D_F_INF)
                    return ground;
                ground.kind = GroundKind::Other;
                const u32 code = collision.GetPolyAtt0(check_);
                const bool isMoving = collision.ChkMoveBG(check_);
                if (code == kWaterGround)
                    ground.kind = GroundKind::Water;
                if (code != kGrassGround || dKy_pol_sound_get(&check_) != kGrassSound || isMoving)
                    return ground;
                cM3dGPla plane;
                collision.GetTriPla(check_, &plane);
                ground.up = plane.mNormal.y;
                ground.room = collision.GetRoomId(check_);
                if (ground.room >= 0 && ground.room < kGrassRoomCount)
                    ground.kind = GroundKind::Grass;
                return ground;
            }

            bool isTaken(f32 x, f32 z) const override {
                for (int i = 0; i < count_; i++) {
                    const Obstacle &obstacle = obstacles_[i];
                    if (std::hypot(obstacle.x - x, obstacle.z - z) < obstacle.radius)
                        return true;
                }
                return false;
            }

        private:
            dBgS_ObjGndChk_All check_;
            std::array<Obstacle, kMaxObstacles> obstacles_;
            int count_ = 0;
        };

        u64 markGround() {
            u64 mark = 0;
            const auto add = [&](u64 value) { mark = (mark ^ value) * 0x100000001B3u; };
            for (const cBgS_ChkElm &element: dComIfG_Bgsp().m_chk_element) {
                const dBgW_Base *ground = element.m_bgw_base_ptr;
                if (element.ChkUsed() && ground != nullptr && !ground->ChkNotReady() && !ground->ChkMoveBg())
                    add(element.m_actor_id + 1);
            }
            if (const dGrass_packet_c *grass = daGrass_c::getGrass())
                add(grass->m_dataNum);
            if (const dFlower_packet_c *flowers = daGrass_c::getFlower())
                add(flowers->m_dataNum);
            return mark;
        }

        s16 tintOf(const dGrass_data_c *tuft) {
            int count = 0;
            int roomTinted = 0;
            int red = 0;
            int green = 0;
            int blue = 0;
            for (; tuft != nullptr; tuft = tuft->mp_next) {
                count++;
                roomTinted += tuft->m_addCol == kGrassRoomTint;
                red += tuft->m_addCol & 0x1F;
                green += tuft->m_addCol >> 5 & 0x1F;
                blue += tuft->m_addCol >> 10 & 0x1F;
            }
            if (roomTinted * 2 >= count)
                return kGrassRoomTint;
            return static_cast<s16>(red / count | green / count << 5 | blue / count << 10);
        }

        void readTints() {
            sTints.fill(kGrassRoomTint);
            if (dGrass_packet_c *grass = daGrass_c::getGrass()) {
                for (int room = 0; room < kGrassRoomCount; room++)
                    sTints[room] = tintOf(grass->m_room[room].getData());
            }
        }

        bool growsGrass(const char *stage) {
            constexpr const char *kFieldPrefix = "F_SP";
            constexpr const char *kTitleStage = "F_SP102";
            return std::strncmp(stage, kFieldPrefix, std::strlen(kFieldPrefix)) == 0 && std::strcmp(stage, kTitleStage) != 0;
        }

        void watchStage() {
            const base_process_class *scene = fpcM_SearchByName(static_cast<s16>(fpcNm_PLAY_SCENE_e));
            const fpc_ProcID sceneId = scene != nullptr ? scene->id : fpcM_ERROR_PROCESS_ID_e;
            if (sRebuild) {
                sField.configure(sSettings);
                sPacket.rebuild(sField);
                sRebuild = false;
            }
            if (sceneId != sSceneId) {
                sSceneId = sceneId;
                sOutdoors = growsGrass(dComIfGp_getStartStageName());
                sField.clear();
                sGroundMark = 0;
            }

            const u64 mark = markGround();
            const bool isChanged = mark != sGroundMark;
            const bool isSecondLook = sSecondLook > 0 && --sSecondLook == 0;
            if (isChanged)
                sSecondLook = kSecondLookTicks;
            if (isChanged || isSecondLook) {
                sGroundMark = mark;
                sField.refresh();
                readTints();
            }
        }

        void moveBlades() {
            dGrass_packet_c *grass = daGrass_c::getGrass();
            if (grass == nullptr) {
                grassBlades().calc();
                return;
            }
            for (int i = 0; i < kGrassIdleSways; i++) {
                grassBlades().getAnm(i)->m_angX = grass->getAnm(i)->m_angX;
                grassBlades().getAnm(i)->m_angY = grass->getAnm(i)->m_angY;
            }
        }

        class BorrowedGrass {
        public:
            BorrowedGrass() : grass_(daGrass_c::m_grass) {
                daGrass_c::m_grass = &grassBlades();
                sCutting = true;
            }

            ~BorrowedGrass() {
                daGrass_c::m_grass = grass_;
                sCutting = false;
            }

            BorrowedGrass(const BorrowedGrass &) = delete;

            BorrowedGrass &operator=(const BorrowedGrass &) = delete;

        private:
            dGrass_packet_c *grass_;
        };

        void hitTuft(GrassCell &cell, int spot, const cXyz &pos) {
            dGrass_data_c tuft;
            tuft.field_0x02 = cell.sways[spot];
            tuft.m_tableNo = kNoDrop;
            tuft.m_itemBitNo = kNoDrop;
            tuft.m_addCol = sTints[cell.room];
            tuft.m_pos = pos;
            tuft.hitCheck(cell.room, kCutParticle);
            if (tuft.field_0x02 < 0) {
                cell.cut |= static_cast<u16>(1u << spot);
                tuft.field_0x02 = 0;
            }
            cell.sways[spot] = tuft.field_0x02;
        }

        void hitTallGrass(const cXyz &link) {
            std::array<bool, kGrassSwayCount> used{};
            const BorrowedGrass borrowed;
            dComIfG_Ccsp()->SetMassAttr(kHitRadius, kHitHeight, sCuttable ? kTouchAndCut : kTouchOnly, 0);
            for (GrassCell &cell: sField.cells()) {
                const u32 tall = cell.tall & ~cell.cut;
                if (tall == 0)
                    continue;
                const f32 cornerX = static_cast<f32>(cell.x) * sField.cellSize();
                const f32 cornerZ = static_cast<f32>(cell.z) * sField.cellSize();
                const GrassPattern &looks = sField.pattern(cell);
                for (u32 left = tall; left != 0; left &= left - 1) {
                    const int spot = std::countr_zero(left);
                    const cXyz pos(cornerX + looks[spot].x, cell.heights[spot], cornerZ + looks[spot].z);
                    if (std::fabs(pos.x - link.x) < kHitReach && std::fabs(pos.z - link.z) < kHitReach)
                        hitTuft(cell, spot, pos);
                    else
                        cell.sways[spot] &= kGrassIdleSways - 1;
                    used[cell.sways[spot]] = true;
                }
            }
            for (int sway = kGrassIdleSways; sway < kGrassSwayCount; sway++) {
                if (!used[sway])
                    grassBlades().deleteAnm(sway);
            }
        }

        bool isFieldReady() {
            return !sOwner.empty() && !sRebuild && sOutdoors;
        }

        double checkSetting(lua_State *L, const char *field, double fallback, double lowest, double highest) {
            lua_getfield(L, 1, field);
            const bool isMissing = lua_isnil(L, -1);
            if (!isMissing && lua_type(L, -1) != LUA_TNUMBER)
                luaL_error(L, "Courage.Grass: '%s' must be a number", field);
            const double value = isMissing ? fallback : lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!(value >= lowest && value <= highest))
                luaL_error(L, "Courage.Grass: '%s' must be between %g and %g", field, lowest, highest);
            return value;
        }

        bool checkFlag(lua_State *L, const char *field, bool fallback) {
            lua_getfield(L, 1, field);
            const bool isMissing = lua_isnil(L, -1);
            if (!isMissing && !lua_isboolean(L, -1))
                luaL_error(L, "Courage.Grass: '%s' must be true or false", field);
            const bool value = isMissing ? fallback : lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            return value;
        }

        void checkOwner(lua_State *L, const char *what) {
            const std::string &modId = activeModId();
            if (modId.empty())
                luaL_error(L, "%s needs an active mod", what);
            if (!sOwner.empty() && sOwner != modId)
                luaL_error(L, "%s: the grass field belongs to the mod \"%s\"", what, sOwner.c_str());
        }

        void stopField() {
            sOwner.clear();
            sField.clear();
            sPacket.hide();
            sSceneId = fpcM_ERROR_PROCESS_ID_e;
        }

        int grassEnable(lua_State *L) {
            checkOwner(L, "Courage.Grass.enable");
            if (lua_isnoneornil(L, 1)) {
                lua_settop(L, 0);
                lua_createtable(L, 0, 0);
            }
            luaL_checktype(L, 1, LUA_TTABLE);

            constexpr GrassSettings kDefaults;
            GrassSettings settings;
            settings.density = static_cast<f32>(checkSetting(L, "density", kDefaults.density, kMinDensity, kMaxDensity));
            settings.distance = static_cast<f32>(checkSetting(L, "distance", kDefaults.distance, kMinDistance, kMaxDistance));
            settings.tall = static_cast<f32>(checkSetting(L, "tall", kDefaults.tall, 0.0, kMaxTall));
            const bool isCuttable = checkFlag(L, "cuttable", true);

            sRebuild = sRebuild || sOwner.empty() || settings != sSettings;
            sSettings = settings;
            sCuttable = isCuttable;
            sOwner = activeModId();
            return 0;
        }

        int grassDisable(lua_State *L) {
            checkOwner(L, "Courage.Grass.disable");
            stopField();
            return 0;
        }

        int grassCount(lua_State *L) {
            int tufts = 0;
            int tall = 0;
            if (isFieldReady()) {
                for (const GrassCell &cell: sField.cells()) {
                    tufts += std::popcount(cell.stubs);
                    tall += std::popcount(static_cast<u16>(cell.tall & ~cell.cut));
                }
            }
            lua_pushinteger(L, tufts);
            lua_pushinteger(L, tall);
            return 2;
        }
    }

    void hitGrassField() {
        const fopAc_ac_c *link = dComIfGp_getPlayer(0);
        if (!isFieldReady() || link == nullptr)
            return;
        moveBlades();
        hitTallGrass(link->current.pos);
        sHitsDone = true;
    }

    void drawGrassField() {
        if (sOwner.empty())
            return;
        watchStage();
        const camera_process_class *camera = dComIfGp_getCamera(0);
        if (!sOutdoors || camera == nullptr)
            return;

        if (!sHitsDone && !dComIfGp_isPauseFlag()) {
            dComIfG_Ccsp()->PrepareMass();
            hitGrassField();
        }
        sHitsDone = false;

        const cXyz &eye = camera->view.lookat.eye;
        const fopAc_ac_c *link = dComIfGp_getPlayer(0);
        const f32 level = link != nullptr ? link->current.pos.y : eye.y;
        if (sField.needsUpdate(eye.x, eye.z, level)) {
            StageGround ground;
            sField.update(ground, eye.x, eye.z, level, fopOvlpM_IsPeek() ? kCellsPerLoadingTick : kCellsPerTick);
        }
        sField.grow();
        sPacket.prepare(sField, sTints);
    }

    bool isCuttingGrassField() {
        return sCutting;
    }

    GrassManager &GrassManager::instance() {
        static GrassManager sInstance;
        return sInstance;
    }

    void GrassManager::onModUnload(std::string_view modId) {
        if (sOwner == modId)
            stopField();
    }

    void GrassManager::onShutdown() {
        stopField();
    }

    int openCourageGrass(lua_State *L) {
        lua_createtable(L, 0, 3);
        lua::setFunction(L, "enable", grassEnable);
        lua::setFunction(L, "disable", grassDisable);
        lua::setFunction(L, "count", grassCount);
        lua_setreadonly(L, -1, true);
        return 1;
    }
}
