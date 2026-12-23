#include "geom/indexed/IndexedMesh.h"

#include <algorithm>
#include <cstdint>

namespace Geom {

bool hasValidIndices(const IndexedMesh& mesh) {
    const auto count = mesh.positions.size();
    return std::ranges::all_of(mesh.triangles, [count](const Triangle& triangle) {
        return std::ranges::all_of(triangle, [count](Index index) { return index < count; });
    });
}

bool hasFinitePositions(const IndexedMesh& mesh) {
    return std::ranges::all_of(mesh.positions, [](const Vec3& position) { return position.allFinite(); });
}

bool fitsMeshIds(std::size_t vertexCount, std::size_t faceCount) {
    // a face adds at most three half-edge pairs, and at most three vertex copies (one per corner)
    constexpr auto cLimit = std::uint64_t{cInvalidIndex};
    const auto vertices = std::uint64_t{vertexCount};
    const auto faces = std::uint64_t{faceCount};
    return vertices < cLimit && faces <= (cLimit - 1) / 6 && vertices + 3 * faces < cLimit;
}

BoundingBox boundingBox(const IndexedMesh& mesh) {
    return boundingBox(std::span<const Vec3>(mesh.positions));
}

}  // namespace Geom
