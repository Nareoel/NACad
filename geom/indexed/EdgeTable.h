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
//
// example: a square made of two triangles, f0 = {0,1,2} and f1 = {0,2,3}:
//
//   3 ---- 2       edges            = { {0,1}, {1,2}, {0,2}, {2,3}, {0,3} }
//   |  f1 / |                           e0     e1     e2     e3     e4
//   |   /   |      edgeFaceOffsets  = { 0, 1, 2, 4, 5, 6 }
//   | / f0  |      edgeFaceList     = { 0 | 0 | 0, 1 | 1 | 1 }
//   0 ---- 1                            e0  e1  e2     e3  e4
//                  faceEdges        = { {e0, e1, e2}, {e2, e3, e4} }
//
// e2 = {0,2} is the diagonal: facesOf(2) = edgeFaceList[2 .. 4) = {0, 1}; every other edge is on
// the boundary and has one face. faceEdges[0][2] = e2 is f0's edge from corner 2 (vertex 2) back
// to corner 0 (vertex 0), stored as {0,2} because the smaller index comes first.
struct EdgeTable {
    std::vector<std::array<Index, 2>> edges;      // smaller index first, in first-occurrence order
    std::vector<std::size_t> edgeFaceOffsets;     // edges.size() + 1 entries (they reach 3F)
    std::vector<Index> edgeFaceList;              // per edge its faces, ascending
    std::vector<std::array<Index, 3>> faceEdges;  // per face, the edge from corner k to corner k + 1

    // edges.size() as an Index; buildEdgeTable() only asserts that it fits, callers check fitsMeshIds() first
    Index edgeCount() const { return static_cast<Index>(edges.size()); }
    // the faces of one edge, ascending; in the square above facesOf(2) = {0, 1} (the diagonal is in
    // both faces) and facesOf(0) = {0} (the bottom edge is only in f0)
    std::span<const Index> facesOf(Index edge) const;
};

// expects valid indices; edge and face ids are Index, so an unwelded soup must have fewer than
// cInvalidIndex / 3 faces (the face and edge counts are asserted)
EdgeTable buildEdgeTable(const IndexedMesh& mesh);

}  // namespace Geom
