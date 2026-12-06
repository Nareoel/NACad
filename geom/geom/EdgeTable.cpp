#include "geom/EdgeTable.h"

#include <algorithm>
#include <cstdint>
#include <unordered_map>

namespace Geom {

namespace {

std::uint64_t sEdgeKey(Index a, Index b) { return (std::uint64_t{a} << 32) | b; }

}  // namespace

EdgeTable buildEdgeTable(const IndexedMesh& mesh) {
    EdgeTable table;
    table.faceEdges.reserve(mesh.triangles.size());
    std::unordered_map<std::uint64_t, Index> edgeOfKey;
    for (std::size_t face = 0; face < mesh.triangles.size(); ++face) {
        const Triangle& triangle = mesh.triangles[face];
        std::array<Index, 3> edges{};
        for (int corner = 0; corner < 3; ++corner) {
            const Index a = std::min(triangle[corner], triangle[(corner + 1) % 3]);
            const Index b = std::max(triangle[corner], triangle[(corner + 1) % 3]);
            const auto [it, inserted] =
                edgeOfKey.try_emplace(sEdgeKey(a, b), static_cast<Index>(table.edges.size()));
            if (inserted) {
                table.edges.push_back({a, b});
                table.edgeFaces.emplace_back();
            }
            table.edgeFaces[it->second].push_back(static_cast<Index>(face));
            edges[corner] = it->second;
        }
        table.faceEdges.push_back(edges);
    }
    return table;
}

}  // namespace Geom
