#include "geom/indexed/CornerFans.h"
#include "geom/core/DisjointSets.h"

#include <algorithm>
#include <cstddef>

namespace Geom {

namespace {

std::size_t sCorner(const IndexedMesh& mesh, Index face, Index vertex) {
    const Triangle& triangle = mesh.triangles[face];
    const auto corner = static_cast<std::size_t>(std::ranges::find(triangle, vertex) - triangle.begin());
    return std::size_t{3} * face + corner;
}

}  // namespace

std::vector<std::size_t> cornerFans(const IndexedMesh& mesh, const EdgeTable& table) {
    const std::size_t cornerCount = std::size_t{3} * mesh.triangles.size();
    DisjointSets corners(cornerCount);
    for (std::size_t edge = 0; edge < table.edges.size(); ++edge) {
        const auto faces = table.facesOf(static_cast<Index>(edge));
        if (faces.size() != 2 || faces[0] == faces[1]) {
            continue;
        }
        for (const Index vertex : table.edges[edge]) {
            corners.unite(sCorner(mesh, faces[0], vertex), sCorner(mesh, faces[1], vertex));
        }
    }
    std::vector<std::size_t> fans(cornerCount);
    for (std::size_t corner = 0; corner < cornerCount; ++corner) {
        fans[corner] = corners.find(corner);
    }
    return fans;
}

}  // namespace Geom
