#include "geom/repair/CorruptFaces.h"

#include <algorithm>
#include <utility>

namespace Geom::Repair {

CorruptFacesResult dropCorruptFaces(IndexedMesh mesh) {
    CorruptFacesResult result;
    const auto vertexCount = mesh.positions.size();
    std::vector<Triangle> kept;
    kept.reserve(mesh.triangles.size());
    for (std::size_t face = 0; face < mesh.triangles.size(); ++face) {
        const Triangle& triangle = mesh.triangles[face];
        if (!std::ranges::all_of(triangle, [vertexCount](Index index) { return index < vertexCount; })) {
            ++result.facesWithBadIndex;
            continue;
        }
        if (!std::ranges::all_of(triangle,
                                 [&mesh](Index index) { return mesh.positions[index].allFinite(); })) {
            ++result.facesWithNonFiniteVertex;
            continue;
        }
        kept.push_back(triangle);
        result.faceMap.push_back(static_cast<Index>(face));
    }
    mesh.triangles = std::move(kept);
    result.mesh = std::move(mesh);
    return result;
}

}  // namespace Geom::Repair
