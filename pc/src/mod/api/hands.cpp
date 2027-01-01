#include "cr/mod/api/hands.hpp"

#include "cr/interp/interp.hpp"
#include "cr/mod/api/hand_shapes.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/game_api.hpp"
#include "cr/mod/lua_util.hpp"

#include "JSystem/J3DGraphAnimator/J3DModel.h"
#include "JSystem/J3DGraphAnimator/J3DModelData.h"
#include "JSystem/J3DGraphBase/J3DMaterial.h"
#include "JSystem/J3DGraphBase/J3DShape.h"
#include "JSystem/J3DGraphBase/J3DShapeDraw.h"
#include "JSystem/J3DGraphBase/J3DVertex.h"

#include <dolphin/os.h>
#include <lua.h>
#include <lualib.h>

#include <array>
#include <cmath>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

namespace cr::mod::api {
    namespace {
        constexpr int kLeft = 0;
        constexpr int kRight = 1;
        constexpr int kNoHandShape = -1;
        constexpr u8 kCutsceneHand = 0xFB;
        constexpr std::array<int, 2> kRestingShapes{4, 10};

        struct Hold {
            std::string owner;
            HandWeights weights{};
        };

        std::array<std::optional<Hold>, 2> sHolds;
        std::array<int, 2> sGameShapes{kNoHandShape, kNoHandShape};
        HandShapes sShapes;
        bool sShapesRead = false;
        std::vector<f32> sPositions;
        std::vector<s16> sNormals;

        int checkSide(lua_State *L, int index) {
            const char *side = luaL_checkstring(L, index);
            if (std::strcmp(side, "left") == 0)
                return kLeft;
            if (std::strcmp(side, "right") == 0)
                return kRight;
            luaL_error(L, "Courage.Hands: side must be \"left\" or \"right\", got \"%s\"", side);
            return kLeft;
        }

        HandWeights checkWeights(lua_State *L, int index) {
            luaL_checktype(L, index, LUA_TTABLE);
            HandWeights weights{};
            float total = 0.0f;
            lua_pushnil(L);
            while (lua_next(L, index) != 0) {
                const double shape = lua_type(L, -2) == LUA_TNUMBER ? lua_tonumber(L, -2) : -1.0;
                if (shape < 0.0 || shape >= kHandShapeCount || shape != std::floor(shape))
                    luaL_error(L, "Courage.Hands: shapes are whole numbers from 0 to %d", kHandShapeCount - 1);
                const double weight = lua_type(L, -1) == LUA_TNUMBER ? lua_tonumber(L, -1) : -1.0;
                if (!std::isfinite(weight) || weight < 0.0)
                    luaL_error(L, "Courage.Hands: the weight of shape %d must be a number of 0 or more", static_cast<int>(shape));
                weights[static_cast<int>(shape)] = static_cast<float>(weight);
                total += static_cast<float>(weight);
                lua_pop(L, 1);
            }
            if (!std::isfinite(total) || total <= 0.0f)
                luaL_error(L, "Courage.Hands: at least one shape needs a weight above 0");
            for (float &weight: weights)
                weight /= total;
            return weights;
        }

        const std::string &checkOwner(lua_State *L, const char *what) {
            const std::string &owner = activeModId();
            if (owner.empty())
                luaL_error(L, "Courage.Hands: %s needs an active mod", what);
            return owner;
        }

        int handsBlend(lua_State *L) {
            const int side = checkSide(L, 1);
            const HandWeights weights = checkWeights(L, 2);
            const std::string &owner = checkOwner(L, "blend");
            const bool isFree = !sHolds[side] || sHolds[side]->owner == owner;
            if (isFree)
                sHolds[side] = Hold{owner, weights};
            lua_pushboolean(L, isFree);
            return 1;
        }

        int handsRelease(lua_State *L) {
            const int side = checkSide(L, 1);
            if (sHolds[side] && sHolds[side]->owner == checkOwner(L, "release"))
                sHolds[side].reset();
            return 0;
        }

        int handsGameShape(lua_State *L) {
            const int shape = sGameShapes[checkSide(L, 1)];
            if (shape == kNoHandShape)
                lua_pushnil(L);
            else
                lua_pushinteger(L, shape);
            return 1;
        }

        void releaseHolds() {
            for (std::optional<Hold> &hold: sHolds)
                hold.reset();
        }

        std::optional<HandShapeSource> shapeSource(J3DShape *shape) {
            if (shape->getMtxGroupNum() != 1)
                return std::nullopt;

            HandShapeSource source;
            bool hasPosition = false;
            bool hasNormal = false;
            bool hasTexcoord = false;
            for (const GXVtxDescList *attribute = shape->getVtxDesc(); attribute->attr != GX_VA_NULL; attribute++) {
                if (attribute->type == GX_NONE)
                    continue;
                if (attribute->type != GX_INDEX16)
                    return std::nullopt;
                if (attribute->attr == GX_VA_POS) {
                    source.positionAt = source.stride;
                    hasPosition = true;
                } else if (attribute->attr == GX_VA_NRM) {
                    source.normalAt = source.stride;
                    hasNormal = true;
                } else if (attribute->attr == GX_VA_TEX0) {
                    source.texcoordAt = source.stride;
                    hasTexcoord = true;
                }
                source.stride += sizeof(u16);
            }
            if (!hasPosition || !hasNormal || !hasTexcoord)
                return std::nullopt;

            source.list = shape->getShapeDraw(0)->getDisplayList();
            source.size = shape->getShapeDraw(0)->getDisplayListSize();
            return source;
        }

        void readShapes(J3DModelData *data) {
            sShapesRead = true;
            const J3DVertexData &vertices = data->getVertexData();
            if (data->getMaterialNum() < kHandShapeCount || vertices.getVtxPosType() != GX_F32 || vertices.getVtxNrmType() != GX_S16)
                return;

            std::array<HandShapeSource, kHandShapeCount> sources;
            for (int i = 0; i < kHandShapeCount; i++) {
                const std::optional<HandShapeSource> source = shapeSource(data->getMaterialNodePointer(static_cast<u16>(i))->getShape());
                if (!source)
                    return;
                sources[i] = *source;
            }

            const HandVertexArrays arrays{
                static_cast<const f32 *>(vertices.getVtxPosArray()),
                static_cast<const s16 *>(vertices.getVtxNrmArray()),
                vertices.getVtxNum(),
                vertices.getNrmNum(),
            };
            sShapes.match(sources, arrays);
        }

        int heaviestShape(int side, const HandWeights &weights) {
            const int first = side == kLeft ? 0 : kFirstRightHandShape;
            const int last = side == kLeft ? kFirstRightHandShape : kHandShapeCount;
            int heaviest = sGameShapes[side] != kNoHandShape ? sGameShapes[side] : kRestingShapes[side];
            float most = 0.0f;
            for (int shape = first; shape < last; shape++) {
                if (weights[shape] > most) {
                    most = weights[shape];
                    heaviest = shape;
                }
            }
            return heaviest;
        }

        void copyGameVertices(const J3DVertexData &vertices) {
            const auto *positions = static_cast<const f32 *>(vertices.getVtxPosArray());
            const auto *normals = static_cast<const s16 *>(vertices.getVtxNrmArray());
            sPositions.assign(positions, positions + vertices.getVtxNum() * 3);
            sNormals.assign(normals, normals + vertices.getNrmNum() * 3);
        }

        void blendHand(const J3DVertexData &vertices, int side, const HandWeights &weights, int drawnShape) {
            const auto *positions = static_cast<const f32 *>(vertices.getVtxPosArray());
            const auto *normals = static_cast<const s16 *>(vertices.getVtxNrmArray());
            const f32 unit = static_cast<f32>(1 << vertices.getVtxNrmFrac());
            const int first = side == kLeft ? 0 : kFirstRightHandShape;
            const int last = side == kLeft ? kFirstRightHandShape : kHandShapeCount;
            for (int shape = first; shape < last; shape++)
                sShapes.blendPositions(shape, weights, positions, sPositions.data());
            sShapes.blendNormals(drawnShape, weights, normals, unit, sNormals.data());
        }

        void useBlendedVertices(J3DModel *hands) {
            DCStoreRange(sPositions.data(), static_cast<u32>(sPositions.size() * sizeof(f32)));
            DCStoreRange(sNormals.data(), static_cast<u32>(sNormals.size() * sizeof(s16)));
            hands->getVertexBuffer()->setCurrentVtxPos(sPositions.data());
            hands->getVertexBuffer()->setCurrentVtxNrm(sNormals.data());
            interp::trackModelVertices(hands);
        }
    }

    void poseLinkHands(J3DModel *hands, u8 &leftShape, u8 &rightShape) {
        const std::array<u8 *, 2> drawnShapes{&leftShape, &rightShape};
        for (int side = kLeft; side <= kRight; side++)
            sGameShapes[side] = *drawnShapes[side] < kHandShapeCount ? *drawnShapes[side] : kNoHandShape;

        const bool posesLeft = sHolds[kLeft] && leftShape != kCutsceneHand;
        const bool posesRight = sHolds[kRight] && rightShape != kCutsceneHand;
        if (!posesLeft && !posesRight)
            return;

        if (!sShapesRead)
            readShapes(hands->getModelData());

        const J3DVertexData &vertices = hands->getModelData()->getVertexData();
        if (sShapes.matched())
            copyGameVertices(vertices);

        for (int side = kLeft; side <= kRight; side++) {
            if (!(side == kLeft ? posesLeft : posesRight))
                continue;
            const HandWeights &weights = sHolds[side]->weights;
            const int drawnShape = heaviestShape(side, weights);
            *drawnShapes[side] = static_cast<u8>(drawnShape);
            if (sShapes.matched())
                blendHand(vertices, side, weights, drawnShape);
        }

        if (sShapes.matched())
            useBlendedVertices(hands);
    }

    void forgetLinkHands() {
        releaseHolds();
        sGameShapes.fill(kNoHandShape);
        sShapes = HandShapes{};
        sShapesRead = false;
    }

    HandManager &HandManager::instance() {
        static HandManager sInstance;
        return sInstance;
    }

    void HandManager::onModUnload(std::string_view modId) {
        for (std::optional<Hold> &hold: sHolds) {
            if (hold && hold->owner == modId)
                hold.reset();
        }
    }

    void HandManager::onShutdown() {
        releaseHolds();
    }

    void HandManager::onUpdate() {
        if (!inPlayScene())
            releaseHolds();
    }

    int openCourageHands(lua_State *L) {
        lua_createtable(L, 0, 3);
        lua::setFunction(L, "blend", handsBlend);
        lua::setFunction(L, "release", handsRelease);
        lua::setFunction(L, "gameShape", handsGameShape);
        lua_setreadonly(L, -1, true);
        return 1;
    }
}
