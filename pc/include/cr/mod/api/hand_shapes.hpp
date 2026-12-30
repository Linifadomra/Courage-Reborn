#pragma once

#include <dolphin/types.h>

#include <array>
#include <cstddef>
#include <vector>

namespace cr::mod::api {
    inline constexpr int kHandShapeCount = 11;
    inline constexpr int kFirstRightHandShape = 5;

    using HandWeights = std::array<float, kHandShapeCount>;

    struct HandShapeSource {
        const u8 *list = nullptr;
        std::size_t size = 0;
        std::size_t stride = 0;
        std::size_t positionAt = 0;
        std::size_t normalAt = 0;
        std::size_t texcoordAt = 0;
    };

    struct HandVertexArrays {
        const f32 *positions = nullptr;
        const s16 *normals = nullptr;
        std::size_t positionCount = 0;
        std::size_t normalCount = 0;
    };

    bool isRightHandShape(int shape);

    class HandShapes {
    public:
        bool match(const std::array<HandShapeSource, kHandShapeCount> &sources, const HandVertexArrays &arrays);

        bool matched() const { return matched_; }

        void blendPositions(int shape, const HandWeights &weights, const f32 *source, f32 *out) const;

        void blendNormals(int shape, const HandWeights &weights, const s16 *source, f32 unit, s16 *out) const;

    private:
        struct Vertex {
            u16 position;
            u16 normal;
        };

        std::array<std::vector<Vertex>, kHandShapeCount> vertices_;
        std::array<std::array<std::vector<int>, kHandShapeCount>, kHandShapeCount> matches_;
        bool matched_ = false;
    };
}
