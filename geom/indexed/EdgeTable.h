#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom {

/// The edges of a mesh and the faces of every edge, in compressed rows.
///
/// The faces of edge `e` are `edgeFaceList[edgeFaceOffsets[e] .. edgeFaceOffsets[e + 1])`, see facesOf(). For
/// example, a square made of the two triangles `f0 = {0,1,2}` and `f1 = {0,2,3}`:
///
/// \code{.unparsed}
/// 3 ---- 2       edges            = { {0,1}, {1,2}, {0,2}, {2,3}, {0,3} }
/// |  f1 / |                           e0     e1     e2     e3     e4
/// |   /   |      edgeFaceOffsets  = { 0, 1, 2, 4, 5, 6 }
/// | / f0  |      edgeFaceList     = { 0 | 0 | 0, 1 | 1 | 1 }
/// 0 ---- 1                            e0  e1  e2     e3  e4
///                faceEdges        = { {e0, e1, e2}, {e2, e3, e4} }
/// \endcode
///
/// `e2 = {0,2}` is the diagonal: `facesOf(2) = edgeFaceList[2 .. 4) = {0, 1}`. Every other edge is on the
/// boundary and has one face. `faceEdges[0][2] = e2` is f0's edge from corner 2 (vertex 2) back to corner 0
/// (vertex 0), stored as `{0,2}` because the smaller index comes first.
struct EdgeTable {
    std::vector<std::array<Index, 2>> edges;      ///< smaller index first, in first-occurrence order
    std::vector<std::size_t> edgeFaceOffsets;     ///< edges.size() + 1 entries (they reach 3F)
    std::vector<Index> edgeFaceList;              ///< per edge its faces, ascending
    std::vector<std::array<Index, 3>> faceEdges;  ///< per face, the edge from corner k to corner k + 1

    /// The number of edges as an Index, so edge loops can run with Index.
    ///
    /// buildEdgeTable() only asserts that the count fits; callers check fitsMeshIds() first.
    Index edgeCount() const { return static_cast<Index>(edges.size()); }
    /// The faces of one edge, ascending.
    ///
    /// A face that repeats an index can appear more than once.
    std::span<const Index> facesOf(Index edge) const;
};

/// Builds the edge table of a mesh.
///
/// \pre The indices are valid, and the face and edge counts are below cInvalidIndex (asserted): an unwelded
///     soup must have fewer than `cInvalidIndex / 3` faces.
EdgeTable buildEdgeTable(const IndexedMesh& mesh);

}  // namespace Geom
