#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom {

// the faces of every edge in compressed rows: the faces of edge e are
// edgeFaceList[edgeFaceOffsets[e] .. edgeFaceOffsets[e + 1])
struct EdgeTable {
    std::vector<std::array<Index, 2>> edges;      // smaller index first, in first-occurrence order
    std::vector<std::size_t> edgeFaceOffsets;     // edges.size() + 1 entries (they reach 3F)
    std::vector<Index> edgeFaceList;              // per edge its faces, ascending
    std::vector<std::array<Index, 3>> faceEdges;  // per face, the edge from corner k to corner k + 1

    std::span<const Index> facesOf(Index edge) const;
};

// expects valid indices; edge and face ids are Index, so an unwelded soup must have fewer than
// cInvalidIndex / 3 faces (the face and edge counts are asserted)
EdgeTable buildEdgeTable(const IndexedMesh& mesh);

}  // namespace Geom
