#include "cr/mod/api/world_props.hpp"

#include "cr/core/frames/vdt.hpp"
#include "cr/interp/interp.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/game_api.hpp"
#include "cr/mod/hooks.hpp"
#include "cr/mod/host.hpp"
#include "cr/mod/overrides.hpp"
#include "cr/mod/registry.hpp"
#include "cr/mod/runtime.hpp"
#include "cr/utility/log.hpp"

#include "JSystem/J3DGraphAnimator/J3DModel.h"
#include "JSystem/J3DGraphAnimator/J3DModelData.h"
#include "JSystem/J3DGraphBase/J3DMaterial.h"
#include "JSystem/J3DGraphLoader/J3DModelLoader.h"
#include "JSystem/JKernel/JKRHeap.h"
#include "JSystem/JKernel/JKRSolidHeap.h"
#include "JSystem/JAudio2/JAUSoundTable.h"
#include "SSystem/SComponent/c_math.h"
#include "SSystem/SComponent/c_phase.h"
#include "SSystem/SComponent/c_xyz.h"
#include "d/d_bg_w.h"
#include "d/d_com_inf_game.h"
#include "d/d_kankyo.h"
#include "d/d_resorce.h"
#include "dolphin/dvd.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_manager.h"
#include "f_pc/f_pc_name.h"
#include "m_Do/m_Do_audio.h"
#include "m_Do/m_Do_ext.h"
#include "m_Do/m_Do_mtx.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

CR_FILENAME_LOGGER();

namespace cr::mod::api {
    namespace {
        constexpr std::size_t kMaxArcNameLength = 9;
        constexpr std::size_t kMaxProps = 256;
        constexpr int kMaxRoom = 63;
        constexpr int kFreeDelayTicks = 2;
        constexpr int kPhaseLoading = 1;
        constexpr int kTevTypeBgObject = 0x10;
        constexpr u32 kModelFlags = 0x80000;
        constexpr u32 kModelDifferedDlistFlags = 0x11000084;
        constexpr float kDegreesToAngle = 65536.0f / 360.0f;
        constexpr float kMinScale = 0.01f;
        constexpr float kMaxScale = 100.0f;
        constexpr float kMaxSwayDegrees = 30.0f;
        constexpr double kCalmWindPower = 0.3;
        constexpr double kGustTurnsPerTick = 16.0 * 525.0 / 65536.0;
        constexpr double kSlowGustRate = 325.0 / 525.0;
        constexpr double kPhaseTurnsPerUnitX = 1.0 / 710.0;
        constexpr double kPhaseTurnsPerUnitZ = 1.0 / 430.0;
        constexpr float kPushRadius = 60.0f;
        constexpr float kPushHeight = 100.0f;
        constexpr float kPushPerSway = 2.5f;
        constexpr float kMaxPushDegrees = 30.0f;
        constexpr double kPushKeptPerTick = 0.9;
        constexpr double kTicksPerSecond = 30.0;
        constexpr double kTwoPi = 6.283185307179586;
        constexpr double kMotionPhasePerProp = 0.61803398875;
        constexpr float kMaxSpinDegrees = 720.0f;
        constexpr float kMaxBob = 200.0f;
        constexpr float kMaxPulse = 0.5f;
        constexpr float kMinPeriod = 0.2f;
        constexpr float kMaxPeriod = 60.0f;
        constexpr float kDefaultPeriod = 2.4f;
        constexpr float kDefaultGlowPeriod = 1.8f;
        constexpr int kGlowKonst = 1;
        constexpr float kMaxHingeDegrees = 180.0f;
        constexpr float kDefaultHingePeriod = 7.0f;
        constexpr std::size_t kModelHeaderSize = 0x20;
        constexpr std::size_t kCollisionHeaderSize = 0x34;
        constexpr double kMaxMoveSeconds = 600.0;

        struct ModelFile {
            JKRSolidHeap *heap = nullptr;
            J3DModelData *data = nullptr;

            ~ModelFile() {
                if (heap)
                    mDoExt_destroySolidHeap(heap);
            }
        };

        struct Solid {
            JKRSolidHeap *heap = nullptr;
            dBgW *collision = nullptr;
            fpc_ProcID ownerId = fpcM_ERROR_PROCESS_ID_e;

            ~Solid() {
                if (registered())
                    dComIfG_Bgsp().Release(collision);
                if (heap)
                    mDoExt_destroySolidHeap(heap);
            }

            bool registered() const {
                if (!collision || !collision->ChkUsed())
                    return false;
                const int index = collision->GetId();
                return index >= 0 && index < 0x100 &&
                       dComIfG_Bgsp().m_chk_element[index].m_bgw_base_ptr == collision;
            }
        };

        enum class Ease { linear, in, out, smooth };

        struct Move {
            cXyz pos;
            s16 angleY = 0;
            double ticks = 0.0;
            double passed = 0.0;
            Ease ease = Ease::smooth;
        };

        struct Hinge {
            cXyz pos;
            s16 angleY = 0;
            f32 degrees = 0.0f;
            f32 period = kDefaultHingePeriod;
        };

        struct Prop {
            int id = 0;
            std::string modId;
            std::string arcName;
            std::string modelName;
            int modelIndex = -1;
            std::string filePath;
            std::shared_ptr<ModelFile> file;
            fpc_ProcID sceneId = fpcM_ERROR_PROCESS_ID_e;
            int room = 0;
            cXyz pos;
            cXyz scale;
            s16 angleY = 0;
            f32 swayDegrees = 0.0f;
            f32 pushX = 0.0f;
            f32 pushZ = 0.0f;
            f32 spinDegrees = 0.0f;
            f32 bob = 0.0f;
            f32 pulse = 0.0f;
            f32 period = kDefaultPeriod;
            f32 glowPulse = 0.0f;
            f32 glowPeriod = kDefaultGlowPeriod;
            Hinge hinge;
            std::string collisionPath;
            std::unique_ptr<Solid> solid;
            bool solidWanted = false;
            bool solidFailed = false;
            std::optional<Move> move;
            request_of_phase_process_class phase{};
            dKy_tevstr_c tevStr{};
            J3DModel *model = nullptr;
            bool failed = false;
            int ticksUntilFree = kFreeDelayTicks;

            ~Prop() {
                if (model)
                    delete model;
                if (!arcName.empty())
                    dComIfG_resDelete(&phase, arcName.c_str());
            }
        };

        struct Wind {
            f32 x = 0.0f;
            f32 z = 0.0f;
            double strength = 0.0;
            double gustTurns = 0.0;
        };

        std::vector<std::unique_ptr<Prop> > sProps;
        std::vector<std::unique_ptr<Prop> > sRetired;
        std::map<std::string, std::weak_ptr<ModelFile> > sModelFiles;
        int sNextId = 1;
        double sGustTurns = 0.0;
        double sUndrawnTicks = 0.0;
        double sMotionSeconds = 0.0;

        void *modelResource(const Prop &prop) {
            if (prop.modelIndex >= 0)
                return dComIfG_getObjectRes(prop.arcName.c_str(), prop.modelIndex);
            return dComIfG_getObjectRes(prop.arcName.c_str(), prop.modelName.c_str());
        }

        void failLoad(Prop &prop, const char *reason) {
            prop.failed = true;
            LOG_WARN("world prop {} of mod {}: {} ({})", prop.id, prop.modId, reason,
                     prop.filePath.empty() ? prop.arcName + ".arc" : prop.filePath);
        }

        bool isModelFile(const std::vector<std::uint8_t> &bytes) {
            if (bytes.size() < kModelHeaderSize)
                return false;
            u32 magic[2];
            std::memcpy(magic, bytes.data(), sizeof(magic));
            return magic[0] == 'J3D2' && (magic[1] == 'bmd3' || magic[1] == 'bdl4');
        }

        std::shared_ptr<ModelFile> loadModelFile(const std::string &path) {
            if (const auto cached = sModelFiles.find(path); cached != sModelFiles.end()) {
                if (std::shared_ptr<ModelFile> file = cached->second.lock())
                    return file;
            }

            const overrides::Bytes bytes = overrides::readModFile(std::filesystem::path(std::u8string(path.begin(), path.end())));
            if (!bytes || !isModelFile(*bytes))
                return {};

            auto file = std::make_shared<ModelFile>();
            file->heap = mDoExt_createSolidHeapFromGameToCurrent(0, 0);
            if (!file->heap)
                return {};
            if (void *buffer = JKRAllocFromHeap(file->heap, static_cast<u32>(bytes->size()), 32)) {
                std::memcpy(buffer, bytes->data(), bytes->size());
                file->data = dRes_info_c::loaderBasicBmd('BMDR', buffer);
            }
            mDoExt_restoreCurrentHeap();
            mDoExt_adjustSolidHeap(file->heap);
            if (!file->data)
                return {};

            sModelFiles[path] = file;
            return file;
        }

        void finishLoad(Prop &prop, J3DModelData *data) {
            J3DModel *model = data ? mDoExt_J3DModel__create(data, kModelFlags, kModelDifferedDlistFlags) : nullptr;
            if (!model) {
                failLoad(prop, "the model was not found or could not be created");
                return;
            }
            dKy_tevstr_init(&prop.tevStr, static_cast<s8>(prop.room), 0xFF);
            prop.model = model;
        }

        void stepLoad(Prop &prop) {
            if (!prop.filePath.empty()) {
                prop.file = loadModelFile(prop.filePath);
                if (prop.file)
                    finishLoad(prop, prop.file->data);
                else
                    failLoad(prop, "the file is missing or not a J3D bmd3 or bdl4 model");
                return;
            }

            const int state = dComIfG_resLoad(&prop.phase, prop.arcName.c_str());
            if (state == cPhs_ERROR_e) {
                failLoad(prop, "the archive could not be loaded");
                return;
            }
            if (state != cPhs_COMPLEATE_e)
                return;

            finishLoad(prop, static_cast<J3DModelData *>(modelResource(prop)));
        }

        void *judgeRoomGround(void *candidate, void *room) {
            fopAc_ac_c *actor = static_cast<fopAc_ac_c *>(candidate);
            if (!fopAc_IsActor(actor) || fopAcM_GetName(actor) != fpcNm_BG_e)
                return nullptr;
            return static_cast<int>(fopAcM_GetParam(actor)) == *static_cast<int *>(room) ? actor : nullptr;
        }

        fopAc_ac_c *roomGround(int room) {
            return static_cast<fopAc_ac_c *>(fopAcIt_Judge(judgeRoomGround, &room));
        }

        void placeVertices(cBgD_t &shape, const Prop &prop) {
            const double angle = prop.angleY / kDegreesToAngle * kTwoPi / 360.0;
            const f32 sine = static_cast<f32>(std::sin(angle));
            const f32 cosine = static_cast<f32>(std::cos(angle));
            for (int i = 0; i < shape.m_v_num; ++i) {
                cBgD_Vtx_t &vertex = shape.m_v_tbl[i];
                const f32 x = vertex.x * prop.scale.x;
                const f32 z = vertex.z * prop.scale.z;
                vertex.x = prop.pos.x + x * cosine + z * sine;
                vertex.y = prop.pos.y + vertex.y * prop.scale.y;
                vertex.z = prop.pos.z - x * sine + z * cosine;
            }
        }

        dBgW *buildCollision(JKRSolidHeap *heap, const std::vector<std::uint8_t> &bytes, const Prop &prop) {
            void *buffer = JKRAllocFromHeap(heap, static_cast<u32>(bytes.size()), 32);
            if (!buffer)
                return nullptr;
            std::memcpy(buffer, bytes.data(), bytes.size());
            cBgD_t *shape = static_cast<cBgD_t *>(cBgS::ConvDzb(buffer));
            placeVertices(*shape, prop);
            dBgW *collision = JKR_NEW dBgW();
            if (!collision || collision->Set(shape, cBgW::GLOBAL_e, nullptr))
                return nullptr;
            collision->SetPriority(dBgW_Base::PRIORITY_0);
            collision->SetRoomId(prop.room);
            return collision;
        }

        void makeSolid(Prop &prop, fopAc_ac_c *owner) {
            const std::filesystem::path path(std::u8string(prop.collisionPath.begin(), prop.collisionPath.end()));
            const overrides::Bytes bytes = overrides::readModFile(path);
            auto solid = std::make_unique<Solid>();
            if (bytes && bytes->size() >= kCollisionHeaderSize) {
                solid->heap = mDoExt_createSolidHeapFromGameToCurrent(0, 0);
                if (solid->heap) {
                    solid->collision = buildCollision(solid->heap, *bytes, prop);
                    mDoExt_restoreCurrentHeap();
                    mDoExt_adjustSolidHeap(solid->heap);
                }
            }
            if (!solid->collision || dComIfG_Bgsp().Regist(solid->collision, owner)) {
                prop.solidFailed = true;
                LOG_WARN("world prop {} of mod {}: the collision could not be loaded ({})", prop.id, prop.modId,
                         prop.collisionPath);
                return;
            }
            solid->ownerId = fopAcM_GetID(owner);
            prop.solid = std::move(solid);
        }

        void updateSolid(Prop &prop) {
            if (prop.solid && (!prop.solidWanted || !fopAcM_SearchByID(prop.solid->ownerId)))
                prop.solid.reset();
            if (!prop.solidWanted || prop.solid || prop.solidFailed || prop.collisionPath.empty())
                return;
            if (fopAc_ac_c *owner = roomGround(prop.room))
                makeSolid(prop, owner);
        }

        void finishMove(Prop &prop) {
            if (!prop.move || prop.move->passed < prop.move->ticks)
                return;
            prop.pos = prop.move->pos;
            prop.angleY = prop.move->angleY;
            prop.move.reset();
            prop.solid.reset();
        }

        double easedPart(const Move &move, double undrawnTicks) {
            const double part = std::clamp((move.passed - undrawnTicks) / move.ticks, 0.0, 1.0);
            switch (move.ease) {
                case Ease::in:
                    return part * part;
                case Ease::out:
                    return part * (2.0 - part);
                case Ease::smooth:
                    return part * part * (3.0 - 2.0 * part);
                default:
                    return part;
            }
        }

        cXyz drawnPosition(const Prop &prop, double undrawnTicks) {
            if (!prop.move)
                return prop.pos;
            const f32 part = static_cast<f32>(easedPart(*prop.move, undrawnTicks));
            const cXyz &goal = prop.move->pos;
            return cXyz(prop.pos.x + (goal.x - prop.pos.x) * part, prop.pos.y + (goal.y - prop.pos.y) * part,
                        prop.pos.z + (goal.z - prop.pos.z) * part);
        }

        s16 drawnAngle(const Prop &prop, double undrawnTicks) {
            if (!prop.move)
                return prop.angleY;
            const s16 turn = static_cast<s16>(prop.move->angleY - prop.angleY);
            return static_cast<s16>(prop.angleY + static_cast<int>(turn * easedPart(*prop.move, undrawnTicks)));
        }

        void retire(std::size_t index) {
            sProps[index]->solid.reset();
            sRetired.push_back(std::move(sProps[index]));
            sProps.erase(sProps.begin() + static_cast<std::ptrdiff_t>(index));
        }

        bool finishPendingLoad(Prop &prop) {
            if (prop.failed || prop.phase.id != kPhaseLoading)
                return true;
            if (dComIfG_resLoad(&prop.phase, prop.arcName.c_str()) == cPhs_ERROR_e)
                prop.failed = true;
            return false;
        }

        void freeRetired() {
            const bool ticked = cr::interp::ticksThisDraw() > 0;
            for (std::size_t i = 0; i < sRetired.size();) {
                Prop &prop = *sRetired[i];
                if (finishPendingLoad(prop) && ticked)
                    --prop.ticksUntilFree;
                if (prop.ticksUntilFree <= 0)
                    sRetired.erase(sRetired.begin() + static_cast<std::ptrdiff_t>(i));
                else
                    ++i;
            }
        }

        fpc_ProcID playSceneId() {
            base_process_class *scene = fpcM_SearchByName(static_cast<s16>(fpcNm_PLAY_SCENE_e));
            return scene ? scene->id : fpcM_ERROR_PROCESS_ID_e;
        }

        double placeTurns(const Prop &prop) {
            return prop.pos.x * kPhaseTurnsPerUnitX + prop.pos.z * kPhaseTurnsPerUnitZ;
        }

        std::vector<J3DGXColor> dimGlow(const Prop &prop, double motionSeconds) {
            const double wave = 0.5 + 0.5 * std::sin(kTwoPi * (motionSeconds / prop.glowPeriod + placeTurns(prop)));
            const double level = 1.0 - prop.glowPulse * (1.0 - wave);
            std::vector<J3DGXColor> fullColors;
            J3DModelData *data = prop.model->getModelData();
            for (u16 i = 0; i < data->getMaterialNum(); ++i) {
                J3DMaterial *material = data->getMaterialNodePointer(i);
                const J3DGXColor *konst = material->getTevKColor(kGlowKonst);
                const J3DGXColor full = konst ? *konst : J3DGXColor(GXColor{0, 0, 0, 0});
                const J3DGXColor dimmed(GXColor{static_cast<u8>(full.r * level), static_cast<u8>(full.g * level),
                                                static_cast<u8>(full.b * level), full.a});
                fullColors.push_back(full);
                material->setTevKColor(kGlowKonst, &dimmed);
            }
            return fullColors;
        }

        void restoreGlow(const Prop &prop, const std::vector<J3DGXColor> &fullColors) {
            J3DModelData *data = prop.model->getModelData();
            for (u16 i = 0; i < data->getMaterialNum(); ++i)
                data->getMaterialNodePointer(i)->setTevKColor(kGlowKonst, &fullColors[i]);
        }

        void updateModel(const Prop &prop, double motionSeconds) {
            if (prop.glowPulse <= 0.0f) {
                mDoExt_modelUpdateDL(prop.model);
                return;
            }
            const std::vector<J3DGXColor> fullColors = dimGlow(prop, motionSeconds);
            mDoExt_modelUpdateDL(prop.model);
            restoreGlow(prop, fullColors);
        }

        void swingHinge(const Prop &prop, const cXyz &scale, double motionSeconds) {
            const Hinge &hinge = prop.hinge;
            const double wave = 0.5 - 0.5 * std::cos(kTwoPi * (motionSeconds / hinge.period + placeTurns(prop)));
            const double eased = wave * wave * (3.0 - 2.0 * wave);
            const cXyz pivot(hinge.pos.x * scale.x, hinge.pos.y * scale.y, hinge.pos.z * scale.z);
            mDoMtx_stack_c::transM(pivot.x, pivot.y, pivot.z);
            mDoMtx_stack_c::YrotM(hinge.angleY);
            mDoMtx_stack_c::XrotM(static_cast<s16>(static_cast<int>(hinge.degrees * eased * kDegreesToAngle)));
            mDoMtx_stack_c::YrotM(static_cast<s16>(-hinge.angleY));
            mDoMtx_stack_c::transM(-pivot.x, -pivot.y, -pivot.z);
        }

        Wind advanceWind(double passedTicks, double undrawnTicks) {
            const double power = std::clamp<double>(dKyw_get_wind_pow(), kCalmWindPower, 1.0);
            const double turnsPerTick = kGustTurnsPerTick * power * power;
            sGustTurns += passedTicks * turnsPerTick;

            const cXyz &direction = *dKyw_get_wind_vec();
            return {direction.x, direction.z, std::sqrt(power), sGustTurns - undrawnTicks * turnsPerTick};
        }

        f32 windLean(const Prop &prop, const Wind &wind) {
            const double turns = wind.gustTurns + placeTurns(prop);
            const double gust = 1.7 + std::sin(kTwoPi * turns) + 0.7 * std::sin(kTwoPi * turns * kSlowGustRate);
            return static_cast<f32>(prop.swayDegrees * wind.strength * gust / 3.4);
        }

        void pushByPlayer(Prop &prop, double drawnTicks) {
            f32 targetX = 0.0f;
            f32 targetZ = 0.0f;
            if (const fopAc_ac_c *player = dComIfGp_getPlayer(0)) {
                const f32 awayX = prop.pos.x - player->current.pos.x;
                const f32 awayZ = prop.pos.z - player->current.pos.z;
                const f32 distance = std::hypot(awayX, awayZ);
                const f32 height = std::abs(prop.pos.y - player->current.pos.y);
                if (distance > 0.0f && distance < kPushRadius && height < kPushHeight) {
                    const f32 strongest = std::min(prop.swayDegrees * kPushPerSway, kMaxPushDegrees);
                    const f32 degrees = strongest * (1.0f - distance / kPushRadius);
                    targetX = degrees * awayX / distance;
                    targetZ = degrees * awayZ / distance;
                }
            }

            const f32 kept = static_cast<f32>(std::pow(kPushKeptPerTick, drawnTicks));
            prop.pushX = targetX + (prop.pushX - targetX) * kept;
            prop.pushZ = targetZ + (prop.pushZ - targetZ) * kept;
        }

        void leanProp(const Prop &prop, const Wind &wind) {
            const f32 lean = windLean(prop, wind);
            const f32 leanX = wind.x * lean + prop.pushX;
            const f32 leanZ = wind.z * lean + prop.pushZ;
            const s16 direction = cM_atan2s(leanX, leanZ);
            mDoMtx_stack_c::YrotM(direction);
            mDoMtx_stack_c::XrotM(static_cast<s16>(std::hypot(leanX, leanZ) * kDegreesToAngle));
            mDoMtx_stack_c::YrotM(static_cast<s16>(-direction));
        }

        void drawProps() {
            if (sProps.empty())
                return;

            const double passedTicks = DELTA_TIME * cr::interp::ticksThisDraw();
            const double undrawnTicks = (1.0f - cr::interp::drawAlpha()) * DELTA_TIME;
            const double drawnTicks = std::max(passedTicks + sUndrawnTicks - undrawnTicks, 0.0);
            sUndrawnTicks = undrawnTicks;
            const Wind wind = advanceWind(passedTicks, undrawnTicks);
            sMotionSeconds += passedTicks / kTicksPerSecond;
            const double motionSeconds = sMotionSeconds - undrawnTicks / kTicksPerSecond;

            dComIfGd_setList();
            for (const std::unique_ptr<Prop> &entry: sProps) {
                Prop &prop = *entry;
                if (prop.move)
                    prop.move->passed += passedTicks;
                if (!prop.model || !dComIfGp_roomControl_checkRoomDisp(prop.room))
                    continue;

                const double wave = std::sin(kTwoPi * (motionSeconds / prop.period + prop.id * kMotionPhasePerProp));
                const double spin = std::fmod(motionSeconds * prop.spinDegrees, 360.0) * kDegreesToAngle;
                cXyz position = drawnPosition(prop, undrawnTicks);
                const s16 angleY = drawnAngle(prop, undrawnTicks);
                mDoMtx_stack_c::transS(position.x, position.y + static_cast<f32>(prop.bob * wave), position.z);
                if (prop.swayDegrees > 0.0f) {
                    pushByPlayer(prop, drawnTicks);
                    leanProp(prop, wind);
                }
                mDoMtx_stack_c::YrotM(static_cast<s16>(angleY + static_cast<int>(spin)));
                const f32 grow = 1.0f + static_cast<f32>(prop.pulse * wave);
                const cXyz scale(prop.scale.x * grow, prop.scale.y * grow, prop.scale.z * grow);
                if (prop.hinge.degrees != 0.0f)
                    swingHinge(prop, scale, motionSeconds);
                prop.model->setBaseScale(scale);
                prop.model->setBaseTRMtx(mDoMtx_stack_c::get());

                g_env_light.settingTevStruct(kTevTypeBgObject, &position, &prop.tevStr);
                g_env_light.setLightTevColorType_MAJI(prop.model, &prop.tevStr);
                updateModel(prop, motionSeconds);
            }
        }

        double positionField(lua_State *L, int index, const char *name, int arrayIndex, const char *what) {
            lua_getfield(L, index, name);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                lua_rawgeti(L, index, arrayIndex);
            }
            if (!lua_isnumber(L, -1))
                luaL_error(L, "%s: a position needs numeric x, y and z", what);
            const double value = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(value))
                luaL_error(L, "%s: position values must be finite", what);
            return value;
        }

        bool validArcName(std::string_view name) {
            if (name.empty() || name.size() > kMaxArcNameLength)
                return false;
            return std::all_of(name.begin(), name.end(), [](char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
            });
        }

        bool arcExists(const std::string &name) {
            char path[48];
            std::snprintf(path, sizeof(path), "/res/Object/%s.arc", name.c_str());
            return DVDConvertPathToEntrynum(path) >= 0 || overrides::load(path) != nullptr;
        }

        bool isModelName(std::string_view name) {
            return name.ends_with(".bmd") || name.ends_with(".bdl");
        }

        int defaultRoom() {
            if (const fopAc_ac_c *player = dComIfGp_getPlayer(0))
                return fopAcM_GetRoomNo(player);
            return dComIfGp_roomControl_getStayNo();
        }

        double optionalNumber(lua_State *L, int tableIndex, const char *field, double fallback, const char *what) {
            lua_getfield(L, tableIndex, field);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                return fallback;
            }
            if (!lua_isnumber(L, -1))
                luaL_error(L, "%s: '%s' must be a number", what, field);
            const double value = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(value))
                luaL_error(L, "%s: '%s' must be finite", what, field);
            return value;
        }

        bool wrongStage(lua_State *L, int tableIndex, const char *what) {
            lua_getfield(L, tableIndex, "stage");
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                return false;
            }
            if (!lua_isstring(L, -1))
                luaL_error(L, "%s: 'stage' must be a string", what);
            const std::string wanted = lua_tostring(L, -1);
            lua_pop(L, 1);
            const char *current = dComIfGp_getStartStageName();
            return !current || wanted != current;
        }

        std::filesystem::path modDirOf(const std::string &modId) {
            if (const auto record = registry::find(modId); record && !record->dir.empty())
                return record->dir;
            return host().modDir(modId);
        }

        bool readModPath(lua_State *L, int tableIndex, const char *field, const std::string &modId, std::string &path,
                         const char *what) {
            lua_getfield(L, tableIndex, field);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                return false;
            }
            if (!lua_isstring(L, -1))
                luaL_error(L, "%s: '%s' must be a path inside the mod folder, such as \"models/plant.bmd\"", what, field);
            std::string text = lua_tostring(L, -1);
            lua_pop(L, 1);
            std::replace(text.begin(), text.end(), '\\', '/');

            const std::filesystem::path relative(std::u8string(text.begin(), text.end()));
            const bool escapes = std::any_of(relative.begin(), relative.end(), [](const std::filesystem::path &part) {
                return part == "..";
            });
            if (text.empty() || relative.is_absolute() || relative.has_root_name() || text.front() == '/' || escapes)
                luaL_error(L, "%s: %s '%s' must be a relative path without '..'", what, field, text.c_str());

            const std::filesystem::path dir = modDirOf(modId);
            if (dir.empty())
                luaL_error(L, "%s: the folder of the active mod is unknown", what);
            const std::filesystem::path full = (dir / relative).lexically_normal();
            std::error_code ec;
            if (!std::filesystem::is_regular_file(full, ec))
                luaL_error(L, "%s: %s '%s' does not exist in the mod folder", what, field, text.c_str());

            const std::u8string generic = full.generic_u8string();
            path.assign(generic.begin(), generic.end());
            return true;
        }

        bool readModelFile(lua_State *L, int tableIndex, Prop &prop, const char *what) {
            if (!readModPath(L, tableIndex, "file", prop.modId, prop.filePath, what))
                return false;
            if (!isModelName(prop.filePath))
                luaL_error(L, "%s: file '%s' must be a .bmd or .bdl model", what, prop.filePath.c_str());
            return true;
        }

        bool readFlag(lua_State *L, int tableIndex, const char *field, bool fallback) {
            lua_getfield(L, tableIndex, field);
            const bool value = lua_isnil(L, -1) ? fallback : lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            return value;
        }

        void readCollision(lua_State *L, int tableIndex, Prop &prop, const char *what) {
            if (!readModPath(L, tableIndex, "collision", prop.modId, prop.collisionPath, what))
                return;
            if (!prop.collisionPath.ends_with(".dzb"))
                luaL_error(L, "%s: collision '%s' must be a .dzb file", what, prop.collisionPath.c_str());
            prop.solidWanted = readFlag(L, tableIndex, "solid", true);
        }

        Ease readEase(lua_State *L, int tableIndex, const char *what) {
            lua_getfield(L, tableIndex, "ease");
            const std::string name = lua_isstring(L, -1) ? lua_tostring(L, -1) : "smooth";
            lua_pop(L, 1);
            if (name == "linear")
                return Ease::linear;
            if (name == "in")
                return Ease::in;
            if (name == "out")
                return Ease::out;
            if (name != "smooth")
                luaL_error(L, "%s: ease '%s' must be linear, in, out or smooth", what, name.c_str());
            return Ease::smooth;
        }

        Prop *ownProp(lua_State *L, int id, const char *what) {
            for (const std::unique_ptr<Prop> &prop: sProps) {
                if (prop->id != id)
                    continue;
                if (prop->modId != activeModId())
                    luaL_error(L, "%s: prop %d belongs to another mod", what, id);
                return prop.get();
            }
            return nullptr;
        }

        void readArchiveModel(lua_State *L, int tableIndex, Prop &prop, const char *what) {
            lua_getfield(L, tableIndex, "arc");
            if (!lua_isstring(L, -1))
                luaL_error(L, "%s: needs 'file' (a model in the mod folder) or 'arc' and 'model' (a game model)", what);
            prop.arcName = lua_tostring(L, -1);
            lua_pop(L, 1);
            if (!validArcName(prop.arcName))
                luaL_error(L, "%s: archive name '%s' must be 1 to %d letters, digits or underscores", what,
                           prop.arcName.c_str(), static_cast<int>(kMaxArcNameLength));
            if (!arcExists(prop.arcName))
                luaL_error(L, "%s: /res/Object/%s.arc does not exist", what, prop.arcName.c_str());

            lua_getfield(L, tableIndex, "model");
            if (lua_type(L, -1) == LUA_TNUMBER) {
                const double index = lua_tonumber(L, -1);
                if (!(index >= 0.0 && index <= 65535.0))
                    luaL_error(L, "%s: model index %g is out of range", what, index);
                prop.modelIndex = static_cast<int>(index);
            } else if (lua_type(L, -1) == LUA_TSTRING) {
                prop.modelName = lua_tostring(L, -1);
                if (!isModelName(prop.modelName))
                    luaL_error(L, "%s: model '%s' must be a .bmd or .bdl file of the archive", what,
                               prop.modelName.c_str());
            } else {
                luaL_error(L, "%s: 'model' must be a file name such as \"pumpkin.bmd\" or a resource index", what);
            }
            lua_pop(L, 1);
        }

        void readModel(lua_State *L, int tableIndex, Prop &prop, const char *what) {
            if (!readModelFile(L, tableIndex, prop, what))
                readArchiveModel(L, tableIndex, prop, what);
        }

        void readHinge(lua_State *L, int tableIndex, Hinge &hinge, const char *what) {
            lua_getfield(L, tableIndex, "hinge");
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                return;
            }
            if (!lua_istable(L, -1))
                luaL_error(L, "%s: 'hinge' must be a table with pos, rotY, degrees and period", what);
            const int hingeIndex = lua_gettop(L);
            lua_getfield(L, hingeIndex, "pos");
            hinge.pos = checkWorldPosition(L, lua_gettop(L), what);
            lua_pop(L, 1);

            const double rotY = optionalNumber(L, hingeIndex, "rotY", 0.0, what);
            const double degrees = optionalNumber(L, hingeIndex, "degrees", 0.0, what);
            if (std::abs(degrees) > kMaxHingeDegrees)
                luaL_error(L, "%s: hinge degrees %g is out of range (-%g..%g)", what, degrees, kMaxHingeDegrees,
                           kMaxHingeDegrees);
            const double period = optionalNumber(L, hingeIndex, "period", kDefaultHingePeriod, what);
            if (period < kMinPeriod || period > kMaxPeriod)
                luaL_error(L, "%s: hinge period %g is out of range (%g..%g seconds)", what, period, kMinPeriod,
                           kMaxPeriod);
            hinge.angleY = static_cast<s16>(static_cast<int>(std::fmod(rotY, 360.0) * kDegreesToAngle));
            hinge.degrees = static_cast<f32>(degrees);
            hinge.period = static_cast<f32>(period);
            lua_pop(L, 1);
        }
    }

    WorldPropManager &WorldPropManager::instance() {
        static WorldPropManager sInstance;
        return sInstance;
    }

    void WorldPropManager::install() {
        hooks::sceneDraw = drawProps;
    }

    void WorldPropManager::onModUnload(std::string_view modId) {
        for (std::size_t i = 0; i < sProps.size();) {
            if (sProps[i]->modId == modId)
                retire(i);
            else
                ++i;
        }
    }

    void WorldPropManager::onShutdown() {
        hooks::sceneDraw = nullptr;
        sProps.clear();
        sRetired.clear();
        sModelFiles.clear();
    }

    void WorldPropManager::onUpdate() {
        if (!gameReady())
            return;

        freeRetired();
        if (sProps.empty())
            return;

        const fpc_ProcID sceneId = playSceneId();
        for (std::size_t i = 0; i < sProps.size();) {
            Prop &prop = *sProps[i];
            if (prop.sceneId != sceneId) {
                retire(i);
                continue;
            }
            if (!prop.model && !prop.failed)
                stepLoad(prop);
            finishMove(prop);
            updateSolid(prop);
            ++i;
        }
    }

    cXyz checkWorldPosition(lua_State *L, int index, const char *what) {
        luaL_checktype(L, index, LUA_TTABLE);
        cXyz position;
        position.x = static_cast<f32>(positionField(L, index, "x", 1, what));
        position.y = static_cast<f32>(positionField(L, index, "y", 2, what));
        position.z = static_cast<f32>(positionField(L, index, "z", 3, what));
        return position;
    }

    int spawnWorldProp(lua_State *L) {
        constexpr const char *what = "World.spawnProp";
        requireGameReady(L, what);
        luaL_checktype(L, 1, LUA_TTABLE);

        const std::string &owner = activeModId();
        if (owner.empty())
            luaL_error(L, "%s needs an active mod", what);
        if (sProps.size() >= kMaxProps)
            luaL_error(L, "%s: too many props (limit %d)", what, static_cast<int>(kMaxProps));

        auto prop = std::make_unique<Prop>();
        prop->modId = owner;
        readModel(L, 1, *prop, what);
        readCollision(L, 1, *prop, what);

        lua_getfield(L, 1, "pos");
        prop->pos = checkWorldPosition(L, lua_gettop(L), what);
        lua_pop(L, 1);

        const double rotY = optionalNumber(L, 1, "rotY", 0.0, what);
        const double scale = optionalNumber(L, 1, "scale", 1.0, what);
        if (scale < kMinScale || scale > kMaxScale)
            luaL_error(L, "%s: scale %g is out of range (%g..%g)", what, scale, kMinScale, kMaxScale);
        const double sway = optionalNumber(L, 1, "sway", 0.0, what);
        if (sway < 0.0 || sway > kMaxSwayDegrees)
            luaL_error(L, "%s: sway %g is out of range (0..%g degrees)", what, sway, kMaxSwayDegrees);
        prop->swayDegrees = static_cast<f32>(sway);
        const double spin = optionalNumber(L, 1, "spin", 0.0, what);
        if (std::abs(spin) > kMaxSpinDegrees)
            luaL_error(L, "%s: spin %g is out of range (-%g..%g degrees per second)", what, spin, kMaxSpinDegrees,
                       kMaxSpinDegrees);
        const double bob = optionalNumber(L, 1, "bob", 0.0, what);
        if (bob < 0.0 || bob > kMaxBob)
            luaL_error(L, "%s: bob %g is out of range (0..%g)", what, bob, kMaxBob);
        const double pulse = optionalNumber(L, 1, "pulse", 0.0, what);
        if (pulse < 0.0 || pulse > kMaxPulse)
            luaL_error(L, "%s: pulse %g is out of range (0..%g)", what, pulse, kMaxPulse);
        const double period = optionalNumber(L, 1, "period", kDefaultPeriod, what);
        if (period < kMinPeriod || period > kMaxPeriod)
            luaL_error(L, "%s: period %g is out of range (%g..%g seconds)", what, period, kMinPeriod, kMaxPeriod);
        const double glowPulse = optionalNumber(L, 1, "glowPulse", 0.0, what);
        if (glowPulse < 0.0 || glowPulse > 1.0)
            luaL_error(L, "%s: glowPulse %g is out of range (0..1)", what, glowPulse);
        const double glowPeriod = optionalNumber(L, 1, "glowPeriod", kDefaultGlowPeriod, what);
        if (glowPeriod < kMinPeriod || glowPeriod > kMaxPeriod)
            luaL_error(L, "%s: glowPeriod %g is out of range (%g..%g seconds)", what, glowPeriod, kMinPeriod,
                       kMaxPeriod);
        readHinge(L, 1, prop->hinge, what);
        prop->glowPulse = static_cast<f32>(glowPulse);
        prop->glowPeriod = static_cast<f32>(glowPeriod);
        prop->spinDegrees = static_cast<f32>(spin);
        prop->bob = static_cast<f32>(bob);
        prop->pulse = static_cast<f32>(pulse);
        prop->period = static_cast<f32>(period);
        prop->angleY = static_cast<s16>(static_cast<int>(std::fmod(rotY, 360.0) * kDegreesToAngle));
        prop->scale.set(static_cast<f32>(scale), static_cast<f32>(scale), static_cast<f32>(scale));

        if (!inPlayScene() || wrongStage(L, 1, what)) {
            lua_pushnil(L);
            return 1;
        }

        const double room = optionalNumber(L, 1, "room", defaultRoom(), what);
        if (!(room >= 0.0 && room <= kMaxRoom))
            luaL_error(L, "%s: room %g is out of range (0..%d)", what, room, kMaxRoom);
        prop->room = static_cast<int>(room);
        prop->sceneId = playSceneId();
        prop->id = sNextId++;

        lua_pushinteger(L, prop->id);
        sProps.push_back(std::move(prop));
        return 1;
    }

    int moveWorldProp(lua_State *L) {
        constexpr const char *what = "World.moveProp";
        const int id = luaL_checkinteger(L, 1);
        luaL_checktype(L, 2, LUA_TTABLE);
        Prop *prop = ownProp(L, id, what);
        if (!prop) {
            lua_pushboolean(L, 0);
            return 1;
        }

        Move move;
        move.pos = prop->move ? prop->move->pos : prop->pos;
        move.angleY = prop->move ? prop->move->angleY : prop->angleY;
        lua_getfield(L, 2, "pos");
        if (!lua_isnil(L, -1))
            move.pos = checkWorldPosition(L, lua_gettop(L), what);
        lua_pop(L, 1);
        lua_getfield(L, 2, "rotY");
        const bool turns = !lua_isnil(L, -1);
        lua_pop(L, 1);
        if (turns)
            move.angleY = static_cast<s16>(
                static_cast<int>(std::fmod(optionalNumber(L, 2, "rotY", 0.0, what), 360.0) * kDegreesToAngle));
        const double scale = optionalNumber(L, 2, "scale", prop->scale.x, what);
        const double scaleY = optionalNumber(L, 2, "scaleY", scale == prop->scale.x ? prop->scale.y : scale, what);
        if (!(scale >= kMinScale && scale <= kMaxScale && scaleY >= kMinScale && scaleY <= kMaxScale))
            luaL_error(L, "%s: scale and scaleY must be %g to %g", what, kMinScale, kMaxScale);
        const double seconds = optionalNumber(L, 2, "seconds", 0.0, what);
        if (seconds < 0.0 || seconds > kMaxMoveSeconds)
            luaL_error(L, "%s: seconds %g is out of range (0..%g)", what, seconds, kMaxMoveSeconds);
        move.ticks = seconds * kTicksPerSecond;
        move.ease = readEase(L, 2, what);
        prop->scale.set(static_cast<f32>(scale), static_cast<f32>(scaleY), static_cast<f32>(scale));
        const bool solid = readFlag(L, 2, "solid", prop->solidWanted);

        if (prop->move) {
            const cXyz position = drawnPosition(*prop, 0.0);
            const s16 angleY = drawnAngle(*prop, 0.0);
            prop->pos = position;
            prop->angleY = angleY;
        }
        prop->move = move;
        prop->solidWanted = solid && !prop->collisionPath.empty();
        finishMove(*prop);
        lua_pushboolean(L, 1);
        return 1;
    }

    int despawnWorldProp(lua_State *L) {
        const int id = luaL_checkinteger(L, 1);
        const std::string &owner = activeModId();
        for (std::size_t i = 0; i < sProps.size(); ++i) {
            if (sProps[i]->id != id)
                continue;
            if (sProps[i]->modId != owner)
                luaL_error(L, "World.despawnProp: prop %d belongs to another mod", id);
            retire(i);
            lua_pushboolean(L, 1);
            return 1;
        }
        lua_pushboolean(L, 0);
        return 1;
    }

    int playWorldSound(lua_State *L) {
        constexpr const char *what = "World.playSound";
        requireGameReady(L, what);
        const double id = luaL_checknumber(L, 1);
        if (!(id >= 0.0 && id <= 4294967295.0) || std::floor(id) != id)
            luaL_error(L, "%s: %g is not a sound id", what, id);
        const cXyz position = checkWorldPosition(L, 2, what);
        if (!inPlayScene()) {
            lua_pushboolean(L, 0);
            return 1;
        }

        const u32 soundId = static_cast<u32>(id);
        const JAUSoundTable *sounds = JASGlobalInstance<JAUSoundTable>::getInstance();
        if (!sounds || !sounds->getData(JAISoundID(soundId))) {
            lua_pushboolean(L, 0);
            return 1;
        }
        mDoAud_seStart(soundId, &position, 0, dComIfGp_getReverb(defaultRoom()));
        lua_pushboolean(L, 1);
        return 1;
    }
}
