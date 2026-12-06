#pragma once

#include <array>
#include <vector>

#include "geom/IndexedMesh.h"
#include "geom/Types.h"

namespace Geom {

struct EdgeTable {
    std::vector<std::array<Index, 2>> edges;      // smaller index first, in first-occurrence order
    std::vector<std::vector<Index>> edgeFaces;    // the faces of each edge, ascending
    std::vector<std::array<Index, 3>> faceEdges;  // per face, the edge from corner k to corner k + 1
};

// expects valid indices
EdgeTable buildEdgeTable(const IndexedMesh& mesh);

}  // namespace Geom
