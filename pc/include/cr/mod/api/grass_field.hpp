#pragma once

#include "dolphin/types.h"

#include <array>
#include <vector>

namespace cr::mod::api {
    constexpr int kGrassSpotsPerSide = 4;
    constexpr int kGrassSpotCount = kGrassSpotsPerSide * kGrassSpotsPerSide;
    constexpr int kGrassQuarterCount = 4;
    constexpr int kGrassPatternCount = 8;
    constexpr int kGrassMaxPatches = 16;
    constexpr int kGrassShadeCount = 8;
    constexpr int kGrassGrowTicks = 10;
    constexpr u16 kGrassAllSpots = 0xFFFF;
    constexpr int kGrassIdleSways = 16;

    struct GrassSettings {
        f32 density = 1.0f;
        f32 distance = 2500.0f;
        f32 tall = 0.1f;

        bool operator==(const GrassSettings &) const = default;
    };

    enum class GroundKind {
        None,
        Grass,
        Water,
        Other,
    };

    struct GrassGround {
        GroundKind kind = GroundKind::None;
        f32 height = 0.0f;
        f32 up = 0.0f;
        int room = 0;
    };

    class GrassGroundReader {
    public:
        virtual ~GrassGroundReader() = default;

        virtual void enterCell(f32 x, f32 z, f32 size) = 0;

        virtual GrassGround groundBelow(f32 x, f32 y, f32 z) = 0;

        virtual bool isTaken(f32 x, f32 z) const = 0;
    };

    struct GrassSpotLook {
        f32 x = 0.0f;
        f32 z = 0.0f;
        f32 scale = 1.0f;
        s16 turn = 0;
        u8 shade = 0;
    };

    using GrassPattern = std::array<GrassSpotLook, kGrassSpotCount>;

    struct GrassPlane {
        f32 height = 0.0f;
        f32 slopeX = 0.0f;
        f32 slopeZ = 0.0f;
    };

    struct GrassPatch {
        u16 spots = 0;
        f32 tallness = 1.0f;
        GrassPlane plane;
    };

    struct GrassCell {
        int x = 0;
        int z = 0;
        u32 epoch = 0;
        int room = 0;
        bool finished = false;
        u8 patchCount = 0;
        u8 grown = 0;
        u16 grass = 0;
        u16 open = 0;
        u16 level = 0;
        u16 stubs = 0;
        u16 tall = 0;
        u16 cut = 0;
        f32 lowest = 0.0f;
        f32 highest = 0.0f;
        std::array<GrassPatch, kGrassMaxPatches> patches{};
        std::array<f32, kGrassSpotCount> heights{};
        std::array<s8, kGrassSpotCount> sways{};
    };

    constexpr std::array<u16, kGrassQuarterCount> kGrassQuarterSpots{0x0033, 0x00CC, 0x3300, 0xCC00};

    int grassPatternOf(const GrassCell &cell);

    class GrassField {
    public:
        void configure(const GrassSettings &settings);

        void clear();

        void refresh();

        void update(GrassGroundReader &reader, f32 x, f32 z, f32 level, int cellBudget);

        void grow();

        bool needsUpdate(f32 x, f32 z, f32 level) const;

        f32 cellSize() const {
            return cellSize_;
        }

        const GrassSettings &settings() const {
            return settings_;
        }

        const GrassPattern &pattern(const GrassCell &cell) const {
            return patterns_[grassPatternOf(cell)];
        }

        const std::array<GrassPattern, kGrassPatternCount> &patterns() const {
            return patterns_;
        }

        std::vector<GrassCell> &cells() {
            return cells_;
        }

    private:
        GrassCell &cellAt(int x, int z);

        bool isSampled(int x, int z);

        bool hasNeighbours(const GrassCell &cell);

        bool isGrassSpot(const GrassCell &cell, int column, int row);

        bool isEdge(const GrassCell &cell, int spot);

        GrassGround findGrass(GrassGroundReader &reader, f32 x, f32 z) const;

        void sample(GrassCell &cell, GrassGroundReader &reader);

        void finish(GrassCell &cell);

        void addPatches(GrassCell &cell, u16 spots, f32 tallness);

        bool fitPlane(const GrassCell &cell, u16 spots, GrassPlane &plane) const;

        struct Offset {
            int x;
            int z;
        };

        GrassSettings settings_;
        f32 cellSize_ = 0.0f;
        int side_ = 0;
        u32 epoch_ = 1;
        f32 level_ = 0.0f;
        bool settled_ = false;
        int centerX_ = 0;
        int centerZ_ = 0;
        std::array<GrassPattern, kGrassPatternCount> patterns_{};
        std::vector<GrassCell> cells_;
        std::vector<Offset> order_;
    };
}
