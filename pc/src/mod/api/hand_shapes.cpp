#include "cr/mod/api/hand_shapes.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <unordered_map>
#include <utility>

namespace cr::mod::api {
    namespace {
        constexpr int kUnmatched = -1;
        constexpr int kSharedTexcoord = -1;
        constexpr int kMinSharedNeighbours = 3;
        constexpr float kMinTexcoordMatches = 0.9f;

        constexpr u8 kPrimitiveMask = 0xF8;
        constexpr u8 kTriangles = 0x90;
        constexpr u8 kTriangleStrip = 0x98;
        constexpr u8 kTriangleFan = 0xA0;

        struct Mesh {
            std::vector<u16> positions;
            std::vector<u16> normals;
            std::vector<std::vector<int> > neighbours;
            std::unordered_map<u16, int> vertexOfTexcoord;
        };

        u16 readBigEndian(const u8 *bytes) {
            return static_cast<u16>(bytes[0] << 8 | bytes[1]);
        }

        bool contains(const std::vector<int> &list, int value) {
            return std::find(list.begin(), list.end(), value) != list.end();
        }

        void link(Mesh &mesh, int a, int b) {
            if (a == b)
                return;
            if (!contains(mesh.neighbours[a], b))
                mesh.neighbours[a].push_back(b);
            if (!contains(mesh.neighbours[b], a))
                mesh.neighbours[b].push_back(a);
        }

        void linkTriangle(Mesh &mesh, int a, int b, int c) {
            if (a == b || b == c || a == c)
                return;
            link(mesh, a, b);
            link(mesh, b, c);
            link(mesh, a, c);
        }

        void linkPrimitive(Mesh &mesh, u8 primitive, const std::vector<int> &corners) {
            const std::size_t step = primitive == kTriangles ? 3 : 1;
            for (std::size_t i = 2; i < corners.size(); i += step) {
                const int first = primitive == kTriangleFan ? corners[0] : corners[i - 2];
                linkTriangle(mesh, first, corners[i - 1], corners[i]);
            }
        }

        std::optional<Mesh> readMesh(const HandShapeSource &source, const HandVertexArrays &arrays) {
            Mesh mesh;
            std::unordered_map<u16, int> vertexOfPosition;
            std::size_t at = 0;
            while (at + 3 <= source.size && source.list[at] != 0) {
                const u8 primitive = source.list[at] & kPrimitiveMask;
                if (primitive != kTriangles && primitive != kTriangleStrip && primitive != kTriangleFan)
                    return std::nullopt;
                const std::size_t count = readBigEndian(source.list + at + 1);
                at += 3;
                if (at + count * source.stride > source.size)
                    return std::nullopt;

                std::vector<int> corners;
                for (std::size_t i = 0; i < count; i++, at += source.stride) {
                    const u8 *corner = source.list + at;
                    const u16 position = readBigEndian(corner + source.positionAt);
                    const u16 normal = readBigEndian(corner + source.normalAt);
                    const u16 texcoord = readBigEndian(corner + source.texcoordAt);
                    if (position >= arrays.positionCount || normal >= arrays.normalCount)
                        return std::nullopt;

                    const auto [known, isNew] = vertexOfPosition.try_emplace(position, static_cast<int>(mesh.positions.size()));
                    const int vertex = known->second;
                    if (isNew) {
                        mesh.positions.push_back(position);
                        mesh.normals.push_back(normal);
                        mesh.neighbours.emplace_back();
                    } else if (mesh.normals[vertex] != normal) {
                        return std::nullopt;
                    }

                    const auto [owner, isFirst] = mesh.vertexOfTexcoord.try_emplace(texcoord, vertex);
                    if (!isFirst && owner->second != vertex)
                        owner->second = kSharedTexcoord;
                    corners.push_back(vertex);
                }
                linkPrimitive(mesh, primitive, corners);
            }
            if (mesh.positions.empty())
                return std::nullopt;
            return mesh;
        }

        bool matchByTexcoord(const Mesh &from, const Mesh &to, std::vector<int> &matches, std::vector<bool> &taken) {
            std::size_t matched = 0;
            for (const auto &[texcoord, vertex]: from.vertexOfTexcoord) {
                const auto other = to.vertexOfTexcoord.find(texcoord);
                if (vertex == kSharedTexcoord || other == to.vertexOfTexcoord.end() || other->second == kSharedTexcoord)
                    continue;
                if (matches[vertex] == other->second)
                    continue;
                if (matches[vertex] != kUnmatched || taken[other->second])
                    return false;
                matches[vertex] = other->second;
                taken[other->second] = true;
                matched++;
            }
            return matched >= static_cast<std::size_t>(kMinTexcoordMatches * from.positions.size());
        }

        int sharedNeighbours(const Mesh &from, const Mesh &to, const std::vector<int> &matches, int vertex, int candidate) {
            return static_cast<int>(std::count_if(from.neighbours[vertex].begin(), from.neighbours[vertex].end(), [&](int neighbour) {
                return matches[neighbour] != kUnmatched && contains(to.neighbours[candidate], matches[neighbour]);
            }));
        }

        void matchByNeighbours(const Mesh &from, const Mesh &to, std::vector<int> &matches, std::vector<bool> &taken) {
            for (;;) {
                int mostShared = kMinSharedNeighbours - 1;
                int bestVertex = kUnmatched;
                int bestCandidate = kUnmatched;
                for (int vertex = 0; vertex < static_cast<int>(matches.size()); vertex++) {
                    if (matches[vertex] != kUnmatched)
                        continue;
                    for (int candidate = 0; candidate < static_cast<int>(taken.size()); candidate++) {
                        if (taken[candidate])
                            continue;
                        const int shared = sharedNeighbours(from, to, matches, vertex, candidate);
                        if (shared > mostShared) {
                            mostShared = shared;
                            bestVertex = vertex;
                            bestCandidate = candidate;
                        }
                    }
                }
                if (bestVertex == kUnmatched)
                    return;
                matches[bestVertex] = bestCandidate;
                taken[bestCandidate] = true;
            }
        }

        float distanceSquared(const f32 *a, const f32 *b) {
            const float x = a[0] - b[0];
            const float y = a[1] - b[1];
            const float z = a[2] - b[2];
            return x * x + y * y + z * z;
        }

        bool matchExtraVertices(const Mesh &from, const f32 *positions, std::vector<int> &matches) {
            const std::vector<int> found = matches;
            for (std::size_t vertex = 0; vertex < matches.size(); vertex++) {
                if (matches[vertex] != kUnmatched)
                    continue;
                float nearest = std::numeric_limits<float>::max();
                for (int neighbour: from.neighbours[vertex]) {
                    if (found[neighbour] == kUnmatched)
                        continue;
                    const float distance = distanceSquared(positions + from.positions[vertex] * 3, positions + from.positions[neighbour] * 3);
                    if (distance < nearest) {
                        nearest = distance;
                        matches[vertex] = found[neighbour];
                    }
                }
                if (matches[vertex] == kUnmatched)
                    return false;
            }
            return true;
        }

        std::optional<std::vector<int> > matchVertices(const Mesh &from, const Mesh &to, const f32 *positions) {
            std::vector<int> matches(from.positions.size(), kUnmatched);
            std::vector<bool> taken(to.positions.size(), false);
            if (!matchByTexcoord(from, to, matches, taken))
                return std::nullopt;
            matchByNeighbours(from, to, matches, taken);
            if (!matchExtraVertices(from, positions, matches))
                return std::nullopt;
            return matches;
        }
    }

    bool isRightHandShape(int shape) {
        return shape >= kFirstRightHandShape;
    }

    bool HandShapes::match(const std::array<HandShapeSource, kHandShapeCount> &sources, const HandVertexArrays &arrays) {
        matched_ = false;

        std::vector<Mesh> meshes;
        for (const HandShapeSource &source: sources) {
            std::optional<Mesh> mesh = readMesh(source, arrays);
            if (!mesh)
                return false;
            meshes.push_back(std::move(*mesh));
        }

        for (int from = 0; from < kHandShapeCount; from++) {
            vertices_[from].clear();
            for (std::size_t i = 0; i < meshes[from].positions.size(); i++)
                vertices_[from].push_back({meshes[from].positions[i], meshes[from].normals[i]});

            for (int to = 0; to < kHandShapeCount; to++) {
                std::optional<std::vector<int> > matches = matchVertices(meshes[from], meshes[to], arrays.positions);
                if (!matches)
                    return false;
                matches_[from][to] = std::move(*matches);
            }
        }

        matched_ = true;
        return true;
    }

    void HandShapes::blendPositions(int shape, const HandWeights &weights, const f32 *source, f32 *out) const {
        for (std::size_t i = 0; i < vertices_[shape].size(); i++) {
            f32 sum[3] = {0.0f, 0.0f, 0.0f};
            for (int other = 0; other < kHandShapeCount; other++) {
                if (weights[other] <= 0.0f)
                    continue;
                const f32 *position = source + vertices_[other][matches_[shape][other][i]].position * 3;
                const f32 mirror = isRightHandShape(shape) == isRightHandShape(other) ? 1.0f : -1.0f;
                sum[0] += position[0] * weights[other];
                sum[1] += position[1] * weights[other];
                sum[2] += position[2] * weights[other] * mirror;
            }
            std::copy_n(sum, 3, out + vertices_[shape][i].position * 3);
        }
    }

    void HandShapes::blendNormals(int shape, const HandWeights &weights, const s16 *source, f32 unit, s16 *out) const {
        for (std::size_t i = 0; i < vertices_[shape].size(); i++) {
            f32 sum[3] = {0.0f, 0.0f, 0.0f};
            for (int other = 0; other < kHandShapeCount; other++) {
                if (weights[other] <= 0.0f)
                    continue;
                const s16 *normal = source + vertices_[other][matches_[shape][other][i]].normal * 3;
                const f32 mirror = isRightHandShape(shape) == isRightHandShape(other) ? 1.0f : -1.0f;
                sum[0] += normal[0] * weights[other];
                sum[1] += normal[1] * weights[other];
                sum[2] += normal[2] * weights[other] * mirror;
            }

            const f32 length = std::sqrt(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);
            if (length <= 0.0f)
                continue;
            for (int axis = 0; axis < 3; axis++) {
                const f32 value = std::round(sum[axis] * unit / length);
                out[vertices_[shape][i].normal * 3 + axis] = static_cast<s16>(std::clamp(value, -32768.0f, 32767.0f));
            }
        }
    }
}
