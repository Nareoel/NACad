#include "geom/indexed/EdgeTable.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <unordered_map>

namespace Geom {

namespace {

std::uint64_t sEdgeKey(Index a, Index b) { return (std::uint64_t{a} << 32) | b; }

}  // namespace

std::span<const Index> EdgeTable::facesOf(Index edge) const {
    assert(edge + std::size_t{1} < edgeFaceOffsets.size());
    return std::span(edgeFaceList)
        .subspan(edgeFaceOffsets[edge], edgeFaceOffsets[edge + 1] - edgeFaceOffsets[edge]);
}

EdgeTable buildEdgeTable(const IndexedMesh& mesh) {
    assert(mesh.triangles.size() < cInvalidIndex);
    EdgeTable table;
    table.faceEdges.reserve(mesh.triangles.size());
    // a closed mesh has 3F / 2 edges; reserving that avoids rehashing, which dominates the build time
    const std::size_t expectedEdges = 3 * mesh.triangles.size() / 2 + 1;
    table.edges.reserve(expectedEdges);
    table.edgeFaceOffsets.reserve(expectedEdges + 1);
    // counts first, shifted by one so the prefix sum turns them into offsets
    table.edgeFaceOffsets.push_back(0);
    std::unordered_map<std::uint64_t, Index> edgeOfKey;
    edgeOfKey.reserve(expectedEdges);
    for (const Triangle& triangle : mesh.triangles) {
        std::array<Index, 3> edges{};
        for (int corner = 0; corner < 3; ++corner) {
            const Index a = std::min(triangle[corner], triangle[(corner + 1) % 3]);
            const Index b = std::max(triangle[corner], triangle[(corner + 1) % 3]);
            const auto [it, inserted] =
                edgeOfKey.try_emplace(sEdgeKey(a, b), static_cast<Index>(table.edges.size()));
            if (inserted) {
                assert(table.edges.size() < cInvalidIndex);
                table.edges.push_back({a, b});
                table.edgeFaceOffsets.push_back(0);
            }
            ++table.edgeFaceOffsets[it->second + 1];
            edges[corner] = it->second;
        }
        table.faceEdges.push_back(edges);
    }
    for (std::size_t edge = 1; edge < table.edgeFaceOffsets.size(); ++edge) {
        table.edgeFaceOffsets[edge] += table.edgeFaceOffsets[edge - 1];
    }

    // filled in face order, so every edge's faces stay ascending
    table.edgeFaceList.resize(table.edgeFaceOffsets.back());
    std::vector<std::size_t> cursor(table.edgeFaceOffsets.begin(), table.edgeFaceOffsets.end() - 1);
    for (std::size_t face = 0; face < table.faceEdges.size(); ++face) {
        for (const Index edge : table.faceEdges[face]) {
            table.edgeFaceList[cursor[edge]++] = static_cast<Index>(face);
        }
    }
    return table;
}

}  // namespace Geom
