#include "cr/mod/api/grass_draw.hpp"

#include "cr/core/dol/table.inc"
#include "cr/interp/interp.hpp"

#include "JSystem/J3DGraphBase/J3DDrawBuffer.h"
#include "JSystem/J3DGraphBase/J3DShape.h"
#include "JSystem/J3DGraphBase/J3DSys.h"
#include "SSystem/SComponent/c_lib.h"
#include "d/actor/d_a_player.h"
#include "d/actor/d_grass.h"
#include "d/d_com_inf_game.h"
#include "d/d_kankyo.h"
#include "f_op/f_op_camera_mng.h"
#include "m_Do/m_Do_lib.h"
#include "m_Do/m_Do_mtx.h"

#include <dolphin/gf.h>
#include <dolphin/os.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace cr::mod::api {
    namespace {
        constexpr int kQuarterMaskCount = 16;
        constexpr int kPartListCount = kGrassPatternCount * kGrassQuarterCount * kQuarterMaskCount;
        constexpr int kTallShadeCount = 4;
        constexpr int kFirstPartList = kGrassPatternCount;
        constexpr int kFirstTallList = kFirstPartList + kPartListCount;
        constexpr int kListCount = kFirstTallList + kTallShadeCount;
        constexpr int kStubCount = kGrassPatternCount * kGrassSpotCount;
        constexpr int kMaxModelVertices = 40;
        constexpr int kMaxModelBytes = 0x100;
        constexpr int kStubCopies = 1 + kQuarterMaskCount / 2;
        constexpr int kColorsPerShade = 5;
        constexpr f32 kMinShade = 0.85f;

        constexpr f32 kTallHeight = 0.8f;
        constexpr f32 kStubDepth = 40.0f;
        constexpr f32 kTallDepth = 125.0f;
        constexpr f32 kFadeShare = 0.7f;
        constexpr f32 kMaxBladeHeight = 130.0f;
        constexpr f32 kCullMargin = 60.0f;
        constexpr f32 kVanillaFarScale = 1.6363636f;

        constexpr f32 kEyeClearStart = 110.0f;
        constexpr f32 kEyeClearEnd = 230.0f;
        constexpr f32 kEyeClearHeight = 300.0f;
        constexpr f32 kSceneClearStart = 70.0f;
        constexpr f32 kSceneClearEnd = 170.0f;
        constexpr f32 kSceneClearHeight = 200.0f;
        constexpr f32 kSceneBlendStep = 0.1f;

        constexpr s16 kNoGlow = 0;

        struct DisplayList {
            u32 start = 0;
            u32 size = 0;
        };

        struct Geometry {
            std::array<Vec, (kStubCount + 1) * kMaxModelVertices> positions;
            std::array<GXColor, kGrassShadeCount * kColorsPerShade> colors;
            alignas(32) std::array<u8, (kStubCount * kStubCopies + kTallShadeCount) * kMaxModelBytes> bytes;
            std::array<DisplayList, kListCount> lists;
            u32 positionCount = 0;
            u32 byteCount = 0;
        };

        struct Model {
            std::array<u8, kMaxModelBytes> bytes{};
            u32 size = 0;
        };

        Geometry sGeometry;

        void putShort(Model &model, u32 value) {
            model.bytes[model.size++] = static_cast<u8>(value >> 8);
            model.bytes[model.size++] = static_cast<u8>(value);
        }

        Model makeModel(const u8 *source, int shade, const GrassSpotLook &look) {
            const Vec *positions = grassBlades().mp_pos;
            const f32 angle = static_cast<f32>(look.turn) * 3.14159265f / 32768.0f;
            const f32 across = std::cos(angle) * look.scale;
            const f32 along = std::sin(angle) * look.scale;
            Model model;
            while (*source == (GX_DRAW_TRIANGLE_STRIP | GX_VTXFMT0)) {
                const int count = source[1] << 8 | source[2];
                model.bytes[model.size++] = *source;
                putShort(model, count);
                source += 3;
                for (int i = 0; i < count; i++, source += 4) {
                    const Vec &from = positions[source[0]];
                    Vec &to = sGeometry.positions[sGeometry.positionCount];
                    to.x = look.x + from.x * across + from.z * along;
                    to.y = from.y * look.scale;
                    to.z = look.z - from.x * along + from.z * across;
                    putShort(model, sGeometry.positionCount++);
                    model.bytes[model.size++] = 0;
                    model.bytes[model.size++] = static_cast<u8>(shade * kColorsPerShade + source[2]);
                    model.bytes[model.size++] = source[3];
                }
            }
            return model;
        }

        void beginList(int list) {
            sGeometry.lists[list].start = sGeometry.byteCount;
        }

        void addModel(const Model &model) {
            std::memcpy(&sGeometry.bytes[sGeometry.byteCount], model.bytes.data(), model.size);
            sGeometry.byteCount += model.size;
        }

        void endList(int list) {
            while (sGeometry.byteCount % 32 != 0)
                sGeometry.bytes[sGeometry.byteCount++] = GX_NOP;
            sGeometry.lists[list].size = sGeometry.byteCount - sGeometry.lists[list].start;
        }

        void makeColors() {
            const GXColor *colors = grassBlades().mp_colors;
            for (int shade = 0; shade < kGrassShadeCount; shade++) {
                const f32 light = std::lerp(kMinShade, 1.0f, static_cast<f32>(shade) / (kGrassShadeCount - 1));
                for (int i = 0; i < kColorsPerShade; i++) {
                    GXColor color = colors[i];
                    color.r = static_cast<u8>(color.r * light);
                    color.g = static_cast<u8>(color.g * light);
                    color.b = static_cast<u8>(color.b * light);
                    sGeometry.colors[shade * kColorsPerShade + i] = color;
                }
            }
        }

        int partMask(u16 spots, int quarter) {
            const int corner = spots >> (quarter % 2 * 2 + quarter / 2 * 8) & 0x33;
            return (corner & 3) | (corner >> 2 & 0xC);
        }

        int partList(int pattern, int quarter, int mask) {
            return kFirstPartList + (pattern * kGrassQuarterCount + quarter) * kQuarterMaskCount + mask;
        }

        int listOf(const GrassPatch &patch, int pattern) {
            if (patch.spots == kGrassAllSpots)
                return pattern;
            for (int quarter = 0; quarter < kGrassQuarterCount; quarter++) {
                if ((patch.spots & kGrassQuarterSpots[quarter]) != 0)
                    return partList(pattern, quarter, partMask(patch.spots, quarter));
            }
            return pattern;
        }

        void makePatternLists(int pattern, const GrassPattern &looks) {
            std::array<Model, kGrassSpotCount> stubs;
            for (int spot = 0; spot < kGrassSpotCount; spot++)
                stubs[spot] = makeModel(grassBlades().mp_Mkusa_9q_cDL, looks[spot].shade, looks[spot]);

            beginList(pattern);
            for (const Model &stub: stubs)
                addModel(stub);
            endList(pattern);

            for (int quarter = 0; quarter < kGrassQuarterCount; quarter++) {
                for (int mask = 1; mask < kQuarterMaskCount; mask++) {
                    const int list = partList(pattern, quarter, mask);
                    beginList(list);
                    for (int spot = 0; spot < kGrassSpotCount; spot++) {
                        const u16 bit = static_cast<u16>(1u << spot) & kGrassQuarterSpots[quarter];
                        if ((partMask(bit, quarter) & mask) != 0)
                            addModel(stubs[spot]);
                    }
                    endList(list);
                }
            }
        }

        f32 smoothStep(f32 from, f32 to, f32 value) {
            const f32 t = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        // d_grass.inc::dGrass_packet_c::draw
        s16 grassGlow() {
            const f32 daytime = g_env_light.getDaytime();
            if (daytime >= 90.0f && daytime < 135.0f)
                return static_cast<s16>(100.0f - 18.0f * (1.0f - (135.0f - daytime) / 45.0f));
            if (daytime >= 135.0f && daytime < 225.0f)
                return static_cast<s16>(82.0f - 25.0f * (1.0f - (225.0f - daytime) / 90.0f));
            if (daytime >= 225.0f && daytime < 270.0f)
                return static_cast<s16>(57.0f + 25.0f * (1.0f - (270.0f - daytime) / 45.0f));
            if (daytime >= 270.0f && daytime < 315.0f)
                return static_cast<s16>(82.0f + 18.0f * (1.0f - (315.0f - daytime) / 45.0f));
            return 100;
        }

        // d_grass.inc::dGrass_packet_c::draw
        // one tint per room, position noise replaced by its average
        GXColor grassAmbient(s16 tint, const dKy_tevstr_c &tevStr) {
            constexpr u8 kRoomComponent = 0x3E;
            constexpr f32 kRoomShare = 0.75f;
            constexpr f32 kTintShare = 0.97f;
            const auto component = [](int bits, u8 room, u8 background) {
                f32 value = static_cast<f32>((bits & 0x1F) * 2);
                if (daPy_py_c::checkNowWolfPowerUp())
                    value = std::min((value + 16.0f) * background / 255.0f * 4.0f, 255.0f);
                if (static_cast<u8>(value) == kRoomComponent)
                    return static_cast<u8>(room * kRoomShare);
                return static_cast<u8>(value * kTintShare);
            };
            const auto &background = g_env_light.bg_amb_col[0];
            GXColor ambient{};
            ambient.r = component(tint, tevStr.AmbCol.r, background.r);
            ambient.g = component(tint >> 5, tevStr.AmbCol.g, background.g);
            ambient.b = component(tint >> 10, tevStr.AmbCol.b, background.b);
            return ambient;
        }

        // d_grass.inc::dGrass_packet_c::draw
        int lightCount(int room) {
            int count = 6;
            if (dStage_roomDt_c *status = dComIfGp_roomControl_getStatusRoomDt(room))
                count = status->getLightVecInfoNum();
            if (dKy_SunMoon_Light_Check() && count < 2)
                count = 2;
            for (const auto &light: dKy_getEnvlight()->field_0x0c18) {
                if (light.field_0x26 == 1)
                    count++;
            }
            return count;
        }

        // d_grass.inc::dGrass_packet_c::draw
        GXColorS10 grassLight(dKy_tevstr_c &tevStr, s16 glow) {
            const f32 influence = g_env_light.grass_light_inf_rate * g_env_light.bg_light_influence;
            const f32 strength = influence + 0.5f * (1.0f - influence);
            const auto &color = tevStr.mLights[0].getLightInfo()->mColor;
            GXColorS10 light;
            light.r = static_cast<s16>(color.r * strength);
            light.g = static_cast<s16>(color.g * strength);
            light.b = static_cast<s16>(color.b * strength);
            light.a = glow;
            return light;
        }

        void loadGrassTexture() {
            static GXTexObj sTexture;
            static bool sReady = false;
            if (!sReady) {
                GXInitTexObj(&sTexture, l_M_kusa05_RGBATEX, 32, 32, GX_TF_RGB5A3, GX_REPEAT, GX_CLAMP, GX_FALSE);
                sReady = true;
            }
            GXLoadTexObj(&sTexture, GX_TEXMAP0);
        }
    }

    dGrass_packet_c &grassBlades() {
        static dGrass_packet_c sBlades;
        return sBlades;
    }

    void GrassPacket::rebuild(const GrassField &field) {
        hide();
        sGeometry.positionCount = 0;
        sGeometry.byteCount = 0;
        makeColors();
        for (int pattern = 0; pattern < kGrassPatternCount; pattern++)
            makePatternLists(pattern, field.patterns()[pattern]);

        const u32 tallPositions = sGeometry.positionCount;
        for (int shade = 0; shade < kTallShadeCount; shade++) {
            sGeometry.positionCount = tallPositions;
            const Model tall = makeModel(grassBlades().mp_Mkusa_9q_DL, shade * 2 + 1, GrassSpotLook{});
            beginList(kFirstTallList + shade);
            addModel(tall);
            endList(kFirstTallList + shade);
        }

        DCStoreRange(sGeometry.positions.data(), sizeof(sGeometry.positions));
        DCStoreRange(sGeometry.colors.data(), sizeof(sGeometry.colors));
        DCStoreRange(sGeometry.bytes.data(), sizeof(sGeometry.bytes));
    }

    void GrassPacket::hide() {
        patches_.clear();
        tufts_.clear();
        rooms_ = 0;
    }

    void GrassPacket::prepare(GrassField &field, const std::array<s16, kGrassRoomCount> &tints) {
        hide();
        tints_ = tints;
        const camera_process_class *view = dComIfGp_getCamera(0);
        if (view == nullptr)
            return;

        Camera camera;
        MTXCopy(view->view.viewMtx, camera.view);
        camera.eye = view->view.lookat.eye;
        camera.center = view->view.lookat.center;
        cLib_chaseF(&sceneBlend_, dComIfGp_event_runCheck() ? 1.0f : 0.0f, kSceneBlendStep);

        turnSways();
        mDoLib_clipper::changeFar(mDoLib_clipper::getFar() * kVanillaFarScale);
        for (const GrassCell &cell: field.cells()) {
            if (cell.stubs != 0 && dComIfGp_roomControl_checkStatusFlag(cell.room, 0x10))
                addCell(field, cell, camera);
        }
        mDoLib_clipper::resetFar();
        if (!patches_.empty())
            dComIfGd_getListPacket()->entryImm(this, 0);
    }

    void GrassPacket::addCell(const GrassField &field, const GrassCell &cell, const Camera &camera) {
        const f32 size = field.cellSize();
        const f32 cornerX = static_cast<f32>(cell.x) * size;
        const f32 cornerZ = static_cast<f32>(cell.z) * size;
        const f32 halfHeight = (cell.highest - cell.lowest + kMaxBladeHeight) * 0.5f;
        const cXyz middle(cornerX + size * 0.5f, cell.lowest + halfHeight, cornerZ + size * 0.5f);

        const f32 away = std::hypot(middle.x - camera.eye.x, middle.z - camera.eye.z);
        const f32 distance = field.settings().distance;
        const f32 age = static_cast<f32>(cell.grown) / kGrassGrowTicks;
        const f32 grown = age * (1.0f - smoothStep(distance * kFadeShare, distance, away));
        if (grown <= 0.0f)
            return;
        const f32 radius = std::hypot(size * 0.71f, halfHeight) + kCullMargin;
        if (mDoLib_clipper::clip(camera.view, middle, radius))
            return;

        rooms_ |= u64{1} << cell.room;
        const int pattern = grassPatternOf(cell);
        for (int i = 0; i < cell.patchCount; i++) {
            const GrassPatch &from = cell.patches[i];
            Patch &patch = patches_.emplace_back();
            MTXTrans(patch.world, cornerX, from.plane.height - kStubDepth * (1.0f - grown), cornerZ);
            patch.world[1][0] = from.plane.slopeX;
            patch.world[1][1] = from.tallness;
            patch.world[1][2] = from.plane.slopeZ;
            patch.list = static_cast<u16>(listOf(from, pattern));
            patch.room = static_cast<u8>(cell.room);
        }

        const GrassPattern &looks = field.pattern(cell);
        for (u32 left = cell.tall & ~cell.cut; left != 0; left &= left - 1) {
            const int spot = std::countr_zero(left);
            const GrassSpotLook &look = looks[spot];
            const f32 x = cornerX + look.x;
            const f32 z = cornerZ + look.z;
            const f32 shown = grown * clearance(camera, x, cell.heights[spot], z);
            if (shown <= 0.0f)
                continue;
            Tuft &tuft = tufts_.emplace_back();
            tuft.pos.set(x, cell.heights[spot] - kTallDepth * (1.0f - shown), z);
            tuft.width = look.scale;
            tuft.height = look.scale * kTallHeight;
            tuft.list = static_cast<u16>(kFirstTallList + look.shade % kTallShadeCount);
            tuft.room = static_cast<u8>(cell.room);
            tuft.sway = static_cast<u8>(cell.sways[spot]);
        }
    }

    f32 GrassPacket::clearance(const Camera &camera, f32 x, f32 y, f32 z) const {
        f32 clear = 1.0f;
        if (camera.eye.y - y < kEyeClearHeight)
            clear = smoothStep(kEyeClearStart, kEyeClearEnd, std::hypot(x - camera.eye.x, z - camera.eye.z));
        if (sceneBlend_ == 0.0f)
            return clear;

        const cXyz sight = camera.center - camera.eye;
        const f32 length = std::max(sight.x * sight.x + sight.z * sight.z, 1.0f);
        const f32 along = std::clamp(((x - camera.eye.x) * sight.x + (z - camera.eye.z) * sight.z) / length, 0.0f, 1.0f);
        if (camera.eye.y + sight.y * along - y > kSceneClearHeight)
            return clear;
        const f32 aside = std::hypot(camera.eye.x + sight.x * along - x, camera.eye.z + sight.z * along - z);
        return std::min(clear, std::lerp(1.0f, smoothStep(kSceneClearStart, kSceneClearEnd, aside), sceneBlend_));
    }

    void GrassPacket::turnSways() {
        lastSways_ = sways_;
        for (int i = 0; i < kGrassSwayCount; i++) {
            const dGrass_anm_c *sway = grassBlades().getAnm(i);
            mDoMtx_stack_c::YrotS(sway->m_angY);
            mDoMtx_stack_c::XrotM(sway->m_angX);
            mDoMtx_stack_c::YrotM(-sway->m_angY);
            MTXCopy(mDoMtx_stack_c::get(), sways_[i]);
        }
    }

    void GrassPacket::blendSways() {
        const f32 alpha = cr::interp::drawAlpha();
        for (int i = 0; i < kGrassSwayCount; i++) {
            for (int row = 0; row < 3; row++) {
                for (int column = 0; column < 3; column++)
                    drawnSways_[i][row][column] =
                        std::lerp(lastSways_[i][row][column], sways_[i][row][column], alpha);
            }
        }
    }

    void GrassPacket::beginDraw() {
        static GXVtxDescList sDescriptions[] = {
            {GX_VA_POS, GX_INDEX16}, {GX_VA_NRM, GX_INDEX8},  {GX_VA_CLR0, GX_INDEX8},
            {GX_VA_TEX0, GX_INDEX8}, {GX_VA_NULL, GX_NONE},
        };
        static GXVtxAttrFmtList sFormats[] = {
            {GX_VA_POS, GX_POS_XYZ, GX_F32, 0},   {GX_VA_NRM, GX_NRM_XYZ, GX_F32, 0},
            {GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0}, {GX_VA_TEX0, GX_TEX_ST, GX_F32, 0},
            {GX_VA_NULL, GX_TEX_ST, GX_S8, 0},
        };
        const dGrass_packet_c &blades = grassBlades();
        j3dSys.reinitGX();
        GXSetNumIndStages(0);
        dKy_setLight_again();
        GXClearVtxDesc();
        GXSetVtxDescv(sDescriptions);
        GXSetVtxAttrFmtv(GX_VTXFMT0, sFormats);
        GXSetArray(GX_VA_POS, sGeometry.positions.data(), sizeof(Vec));
        GXSetArray(GX_VA_NRM, blades.mp_normal, sizeof(Vec));
        GXSetArray(GX_VA_CLR0, sGeometry.colors.data(), sizeof(GXColor));
        GXSetArray(GX_VA_TEX0, blades.mp_texCoords, 8);
        GXLoadNrmMtxImm(j3dSys.getViewMtx(), 0);
    }

    // d_grass.inc::dGrass_packet_c::draw
    void GrassPacket::beginRoom(int room) {
        constexpr GXColorS10 kNoColor{0, 0, 0, 0};
        dKy_tevstr_c *tevStr = dComIfGp_roomControl_getTevStr(room);
        dGrass_packet_c &blades = grassBlades();
        loadGrassTexture();
        if (lightCount(room) <= 2)
            GXCallDisplayList(blades.mp_kusa9q_14_DL, blades.m_kusa9q_DL_14_size);
        else
            GXCallDisplayList(blades.mp_kusa9q_DL, blades.m_kusa9q_DL_size);
        GXSetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
        GFSetTevColorS10(GX_TEVREG2, kNoColor);
        dKy_Global_amb_set(tevStr);
        dKy_GfFog_tevstr_set(tevStr);
        dKy_setLight_nowroom_grass(tevStr->room_no, 0.0f);
        GXSetChanAmbColor(GX_COLOR0A0, grassAmbient(tints_[room], *tevStr));
    }

    void GrassPacket::drawList(int list) {
        const DisplayList &entry = sGeometry.lists[list];
        GXCallDisplayList(&sGeometry.bytes[entry.start], entry.size);
    }

    void GrassPacket::draw() {
        blendSways();
        beginDraw();
        for (u64 left = rooms_; left != 0; left &= left - 1) {
            const int room = std::countr_zero(left);
            dKy_tevstr_c &tevStr = *dComIfGp_roomControl_getTevStr(room);
            beginRoom(room);

            Mtx drawn;
            GFSetTevColorS10(GX_TEVREG1, grassLight(tevStr, kNoGlow));
            for (const Patch &patch: patches_) {
                if (patch.room != room)
                    continue;
                MTXConcat(j3dSys.getViewMtx(), patch.world, drawn);
                GXLoadPosMtxImm(drawn, 0);
                drawList(patch.list);
            }

            GFSetTevColorS10(GX_TEVREG1, grassLight(tevStr, grassGlow()));
            for (const Tuft &tuft: tufts_) {
                if (tuft.room != room)
                    continue;
                Mtx world;
                MTXCopy(drawnSways_[tuft.sway], world);
                for (int row = 0; row < 3; row++) {
                    world[row][0] *= tuft.width;
                    world[row][1] *= tuft.height;
                    world[row][2] *= tuft.width;
                }
                world[0][3] = tuft.pos.x;
                world[1][3] = tuft.pos.y;
                world[2][3] = tuft.pos.z;
                MTXConcat(j3dSys.getViewMtx(), world, drawn);
                GXLoadPosMtxImm(drawn, 0);
                drawList(tuft.list);
            }
        }
        J3DShape::resetVcdVatCache();
    }
}
