#pragma once

#include "cr/mod/api/grass_field.hpp"

#include "JSystem/J3DGraphBase/J3DPacket.h"
#include "SSystem/SComponent/c_xyz.h"

#include <array>
#include <vector>

class dGrass_packet_c;

namespace cr::mod::api {
    constexpr int kGrassSwayCount = 112;
    constexpr int kGrassRoomCount = 64;
    constexpr s16 kGrassRoomTint = 0x7FFF;

    dGrass_packet_c &grassBlades();

    class GrassPacket : public J3DPacket {
    public:
        void rebuild(const GrassField &field);

        void hide();

        void prepare(GrassField &field, const std::array<s16, kGrassRoomCount> &tints);

        void draw() override;

    private:
        struct Patch {
            Mtx world;
            u16 list;
            u8 room;
        };

        struct Tuft {
            cXyz pos;
            f32 width;
            f32 height;
            u16 list;
            u8 room;
            u8 sway;
        };

        struct Camera {
            Mtx view;
            cXyz eye;
            cXyz center;
        };

        void addCell(const GrassField &field, const GrassCell &cell, const Camera &camera);

        f32 clearance(const Camera &camera, f32 x, f32 y, f32 z) const;

        void turnSways();

        void blendSways();

        void beginDraw();

        void beginRoom(int room);

        void drawList(int list);

        std::vector<Patch> patches_;
        std::vector<Tuft> tufts_;
        std::array<s16, kGrassRoomCount> tints_{};
        u64 rooms_ = 0;
        f32 sceneBlend_ = 0.0f;
        std::array<Mtx, kGrassSwayCount> sways_{};
        std::array<Mtx, kGrassSwayCount> lastSways_{};
        std::array<Mtx, kGrassSwayCount> drawnSways_{};
    };
}
