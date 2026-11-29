#include "geom/IndexedMesh.h"

#include <algorithm>

namespace Geom {

bool hasValidIndices(const IndexedMesh& mesh) {
    const auto count = mesh.positions.size();
    return std::ranges::all_of(mesh.triangles, [count](const Triangle& triangle) {
        return std::ranges::all_of(triangle, [count](Index index) { return index < count; });
    });
}

BoundingBox boundingBox(const IndexedMesh& mesh) {
    return boundingBox(std::span<const Vec3>(mesh.positions));
}

}  // namespace Geom
