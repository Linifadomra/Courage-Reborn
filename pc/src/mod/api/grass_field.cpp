#include "cr/mod/api/grass_field.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace cr::mod::api {
    namespace {
        constexpr f32 kSpacing = 56.0f;
        constexpr f32 kJitter = 0.42f;
        constexpr f32 kMinScale = 0.7f;
        constexpr f32 kScaleRange = 0.3f;
        constexpr f32 kSteepUp = 0.68f;
        constexpr f32 kGentleUp = 0.86f;
        constexpr f32 kSkyHeight = 100000.0f;
        constexpr f32 kHeadroom = 200.0f;
        constexpr f32 kLayerStep = 20.0f;
        constexpr f32 kLevelChange = 400.0f;
        constexpr int kMaxLayers = 5;
        constexpr f32 kEdgeShare = 0.8f;
        constexpr f32 kEdgeTallness = 0.6f;
        constexpr f32 kPlaneTolerance = 7.0f;
        constexpr f32 kPlaneStiffness = 4.0f;
        constexpr f32 kMaxPlaneSlope = 1.1f;
        constexpr f32 kMeadowSize = 420.0f;
        constexpr f32 kMeadowStart = 0.42f;
        constexpr f32 kMeadowEnd = 0.72f;
        constexpr f32 kMeadowBoost = 2.2f;
        constexpr f32 kStrayShare = 0.12f;

        enum Salt : u32 {
            kPatternSalt = 1,
            kSlopeSalt,
            kEdgeSalt,
            kTallSalt,
            kSwaySalt,
            kMeadowSalt,
            kLookSalt,
        };

        u32 hashOf(int x, int z, u32 salt) {
            u32 hash = static_cast<u32>(x) * 0x8DA6B343u ^ static_cast<u32>(z) * 0xD8163841u ^ salt * 0xCB1AB31Fu;
            hash = (hash ^ hash >> 15) * 0x2C1B3C6Du;
            hash = (hash ^ hash >> 12) * 0x297A2D39u;
            return hash ^ hash >> 15;
        }

        f32 chanceOf(int x, int z, u32 salt) {
            return static_cast<f32>(hashOf(x, z, salt) >> 8) / 16777216.0f;
        }

        f32 spotChance(const GrassCell &cell, int spot, u32 salt) {
            return chanceOf(cell.x * kGrassSpotCount + spot, cell.z, salt);
        }

        f32 smoothStep(f32 from, f32 to, f32 value) {
            const f32 t = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        f32 meadowAt(f32 x, f32 z) {
            const f32 column = std::floor(x / kMeadowSize);
            const f32 row = std::floor(z / kMeadowSize);
            const f32 across = smoothStep(0.0f, 1.0f, x / kMeadowSize - column);
            const f32 along = smoothStep(0.0f, 1.0f, z / kMeadowSize - row);
            const int cellX = static_cast<int>(column);
            const int cellZ = static_cast<int>(row);
            const auto corner = [&](int x, int z) { return chanceOf(cellX + x, cellZ + z, kMeadowSalt); };
            const f32 north = std::lerp(corner(0, 0), corner(1, 0), across);
            const f32 south = std::lerp(corner(0, 1), corner(1, 1), across);
            return std::lerp(north, south, along);
        }

        f32 tallShareAt(f32 x, f32 z, f32 tall) {
            const f32 meadow = smoothStep(kMeadowStart, kMeadowEnd, meadowAt(x, z));
            return tall * (kStrayShare + (kMeadowBoost - kStrayShare) * meadow);
        }

        GrassPattern makePattern(int index, f32 spacing) {
            GrassPattern pattern;
            for (int spot = 0; spot < kGrassSpotCount; spot++) {
                const auto chance = [&](u32 step) { return chanceOf(index, spot, kLookSalt + step); };
                const f32 column = static_cast<f32>(spot % kGrassSpotsPerSide);
                const f32 row = static_cast<f32>(spot / kGrassSpotsPerSide);
                GrassSpotLook &look = pattern[spot];
                look.x = (column + 0.5f + (chance(0) * 2.0f - 1.0f) * kJitter) * spacing;
                look.z = (row + 0.5f + (chance(1) * 2.0f - 1.0f) * kJitter) * spacing;
                look.scale = kMinScale + chance(2) * kScaleRange;
                look.shade = static_cast<u8>(hashOf(index, spot, kLookSalt + 3) % kGrassShadeCount);
                look.turn = static_cast<s16>(hashOf(index, spot, kLookSalt + 4));
            }
            return pattern;
        }

        constexpr u16 bitOf(int spot) {
            return static_cast<u16>(1u << spot);
        }
    }

    int grassPatternOf(const GrassCell &cell) {
        return static_cast<int>(hashOf(cell.x, cell.z, kPatternSalt) % kGrassPatternCount);
    }

    void GrassField::configure(const GrassSettings &settings) {
        settings_ = settings;
        const f32 spacing = kSpacing / std::sqrt(settings.density);
        cellSize_ = spacing * kGrassSpotsPerSide;
        for (int i = 0; i < kGrassPatternCount; i++)
            patterns_[i] = makePattern(i, spacing);

        const int reach = static_cast<int>(std::ceil(settings.distance / cellSize_)) + 1;
        side_ = reach * 2 + 1;
        cells_.assign(static_cast<std::size_t>(side_) * side_, GrassCell{});

        order_.clear();
        for (int z = -reach; z <= reach; z++) {
            for (int x = -reach; x <= reach; x++) {
                if (x * x + z * z <= reach * reach)
                    order_.push_back({x, z});
            }
        }
        std::ranges::sort(order_, {}, [](const Offset &offset) { return offset.x * offset.x + offset.z * offset.z; });
        settled_ = false;
    }

    void GrassField::clear() {
        std::ranges::fill(cells_, GrassCell{});
        settled_ = false;
    }

    void GrassField::refresh() {
        epoch_++;
        settled_ = false;
    }

    bool GrassField::needsUpdate(f32 x, f32 z, f32 level) const {
        return !settled_ || std::fabs(level - level_) > kLevelChange ||
               static_cast<int>(std::floor(x / cellSize_)) != centerX_ ||
               static_cast<int>(std::floor(z / cellSize_)) != centerZ_;
    }

    void GrassField::update(GrassGroundReader &reader, f32 x, f32 z, f32 level, int cellBudget) {
        if (std::fabs(level - level_) > kLevelChange) {
            level_ = level;
            refresh();
        }
        centerX_ = static_cast<int>(std::floor(x / cellSize_));
        centerZ_ = static_cast<int>(std::floor(z / cellSize_));
        settled_ = true;
        for (const Offset &offset: order_) {
            const int cellX = centerX_ + offset.x;
            const int cellZ = centerZ_ + offset.z;
            if (isSampled(cellX, cellZ))
                continue;
            if (cellBudget-- == 0) {
                settled_ = false;
                break;
            }
            GrassCell &cell = cellAt(cellX, cellZ);
            if (cell.epoch == 0 || cell.x != cellX || cell.z != cellZ) {
                cell = GrassCell{};
                cell.x = cellX;
                cell.z = cellZ;
            }
            sample(cell, reader);
        }

        for (const Offset &offset: order_) {
            const int cellX = centerX_ + offset.x;
            const int cellZ = centerZ_ + offset.z;
            if (!isSampled(cellX, cellZ))
                break;
            GrassCell &cell = cellAt(cellX, cellZ);
            if (!cell.finished && hasNeighbours(cell))
                finish(cell);
        }
    }

    void GrassField::grow() {
        for (GrassCell &cell: cells_) {
            if (cell.stubs != 0 && cell.grown < kGrassGrowTicks)
                cell.grown++;
        }
    }

    GrassCell &GrassField::cellAt(int x, int z) {
        const int column = (x % side_ + side_) % side_;
        const int row = (z % side_ + side_) % side_;
        return cells_[static_cast<std::size_t>(row) * side_ + column];
    }

    bool GrassField::isSampled(int x, int z) {
        const GrassCell &cell = cellAt(x, z);
        return cell.epoch == epoch_ && cell.x == x && cell.z == z;
    }

    bool GrassField::hasNeighbours(const GrassCell &cell) {
        return isSampled(cell.x - 1, cell.z) && isSampled(cell.x + 1, cell.z) &&
               isSampled(cell.x, cell.z - 1) && isSampled(cell.x, cell.z + 1);
    }

    bool GrassField::isGrassSpot(const GrassCell &cell, int column, int row) {
        const int cellX = cell.x + (column < 0 ? -1 : column / kGrassSpotsPerSide);
        const int cellZ = cell.z + (row < 0 ? -1 : row / kGrassSpotsPerSide);
        const int spot = (row & 3) * kGrassSpotsPerSide + (column & 3);
        return (cellAt(cellX, cellZ).grass & bitOf(spot)) != 0;
    }

    bool GrassField::isEdge(const GrassCell &cell, int spot) {
        const int column = spot % kGrassSpotsPerSide;
        const int row = spot / kGrassSpotsPerSide;
        return !isGrassSpot(cell, column - 1, row) || !isGrassSpot(cell, column + 1, row) ||
               !isGrassSpot(cell, column, row - 1) || !isGrassSpot(cell, column, row + 1);
    }

    GrassGround GrassField::findGrass(GrassGroundReader &reader, f32 x, f32 z) const {
        GrassGround grass;
        f32 roof = kSkyHeight;
        for (int layer = 0; layer < kMaxLayers; layer++) {
            const GrassGround ground = reader.groundBelow(x, roof - kLayerStep, z);
            if (ground.kind == GroundKind::None || ground.kind == GroundKind::Water)
                break;
            const bool isCloser = grass.kind == GroundKind::None ||
                                  std::fabs(ground.height - level_) < std::fabs(grass.height - level_);
            if (ground.kind == GroundKind::Grass && roof - ground.height > kHeadroom && isCloser)
                grass = ground;
            if (grass.kind == GroundKind::Grass && ground.height <= level_)
                break;
            roof = ground.height;
        }
        return grass;
    }

    void GrassField::sample(GrassCell &cell, GrassGroundReader &reader) {
        const f32 cornerX = static_cast<f32>(cell.x) * cellSize_;
        const f32 cornerZ = static_cast<f32>(cell.z) * cellSize_;
        const GrassPattern &looks = pattern(cell);
        reader.enterCell(cornerX, cornerZ, cellSize_);

        cell.epoch = epoch_;
        cell.finished = false;
        cell.grass = 0;
        cell.open = 0;
        cell.level = 0;
        for (int spot = 0; spot < kGrassSpotCount; spot++) {
            const f32 x = cornerX + looks[spot].x;
            const f32 z = cornerZ + looks[spot].z;
            const GrassGround ground = findGrass(reader, x, z);
            if (ground.kind != GroundKind::Grass)
                continue;
            cell.grass |= bitOf(spot);
            cell.heights[spot] = ground.height;
            cell.room = ground.room;
            if (ground.up >= kGentleUp)
                cell.level |= bitOf(spot);
            if (smoothStep(kSteepUp, kGentleUp, ground.up) > spotChance(cell, spot, kSlopeSalt) && !reader.isTaken(x, z))
                cell.open |= bitOf(spot);
        }
    }

    void GrassField::finish(GrassCell &cell) {
        cell.finished = true;
        cell.stubs = 0;
        cell.patchCount = 0;
        cell.tall = 0;
        const f32 cornerX = static_cast<f32>(cell.x) * cellSize_;
        const f32 cornerZ = static_cast<f32>(cell.z) * cellSize_;
        const GrassPattern &looks = pattern(cell);
        u16 edges = 0;
        for (int spot = 0; spot < kGrassSpotCount; spot++) {
            const u16 bit = bitOf(spot);
            if ((cell.open & bit) == 0)
                continue;
            const bool edge = isEdge(cell, spot);
            if (edge && spotChance(cell, spot, kEdgeSalt) > kEdgeShare)
                continue;

            const f32 height = cell.heights[spot];
            cell.lowest = cell.stubs == 0 ? height : std::min(cell.lowest, height);
            cell.highest = cell.stubs == 0 ? height : std::max(cell.highest, height);
            cell.stubs |= bit;
            if (edge) {
                edges |= bit;
                continue;
            }

            const f32 tallShare = tallShareAt(cornerX + looks[spot].x, cornerZ + looks[spot].z, settings_.tall);
            if ((cell.level & bit) != 0 && spotChance(cell, spot, kTallSalt) < tallShare)
                cell.tall |= bit;
            if (cell.sways[spot] < kGrassIdleSways)
                cell.sways[spot] = static_cast<s8>(hashOf(cell.x * kGrassSpotCount + spot, cell.z, kSwaySalt) % kGrassIdleSways);
        }

        const u16 inner = cell.stubs & ~edges;
        GrassPlane plane;
        if (inner == kGrassAllSpots && fitPlane(cell, inner, plane)) {
            cell.patches[cell.patchCount++] = {inner, 1.0f, plane};
            return;
        }
        for (const u16 quarter: kGrassQuarterSpots) {
            addPatches(cell, inner & quarter, 1.0f);
            addPatches(cell, edges & quarter, kEdgeTallness);
        }
    }

    void GrassField::addPatches(GrassCell &cell, u16 spots, f32 tallness) {
        while (spots != 0) {
            u16 part = spots;
            GrassPlane plane;
            while (!fitPlane(cell, part, plane))
                part &= part - 1;
            cell.patches[cell.patchCount++] = {part, tallness, plane};
            spots &= ~part;
        }
    }

    bool GrassField::fitPlane(const GrassCell &cell, u16 spots, GrassPlane &plane) const {
        const GrassPattern &looks = pattern(cell);
        const f32 count = static_cast<f32>(std::popcount(spots));
        f32 meanX = 0.0f;
        f32 meanZ = 0.0f;
        f32 meanY = 0.0f;
        for (int spot = 0; spot < kGrassSpotCount; spot++) {
            if ((spots & bitOf(spot)) == 0)
                continue;
            meanX += looks[spot].x;
            meanZ += looks[spot].z;
            meanY += cell.heights[spot];
        }
        meanX /= count;
        meanZ /= count;
        meanY /= count;

        f32 xx = kPlaneStiffness;
        f32 xz = 0.0f;
        f32 zz = kPlaneStiffness;
        f32 xy = 0.0f;
        f32 zy = 0.0f;
        for (int spot = 0; spot < kGrassSpotCount; spot++) {
            if ((spots & bitOf(spot)) == 0)
                continue;
            const f32 x = looks[spot].x - meanX;
            const f32 z = looks[spot].z - meanZ;
            const f32 y = cell.heights[spot] - meanY;
            xx += x * x;
            xz += x * z;
            zz += z * z;
            xy += x * y;
            zy += z * y;
        }
        const f32 determinant = xx * zz - xz * xz;
        plane.slopeX = (xy * zz - zy * xz) / determinant;
        plane.slopeZ = (zy * xx - xy * xz) / determinant;
        if (std::hypot(plane.slopeX, plane.slopeZ) > kMaxPlaneSlope)
            return false;
        plane.height = meanY - plane.slopeX * meanX - plane.slopeZ * meanZ;

        for (int spot = 0; spot < kGrassSpotCount; spot++) {
            if ((spots & bitOf(spot)) == 0)
                continue;
            const f32 height = plane.height + plane.slopeX * looks[spot].x + plane.slopeZ * looks[spot].z;
            if (std::fabs(height - cell.heights[spot]) > kPlaneTolerance)
                return false;
        }
        return true;
    }
}
