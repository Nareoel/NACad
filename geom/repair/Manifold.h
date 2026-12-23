#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/indexed/SeamCut.h"
#include "geom/core/Types.h"

namespace Geom::Repair {

struct NonManifoldCutResult {
    IndexedMesh mesh;
    // the edges that had more than two faces, sorted; every one of them is cut down to at most two
    std::vector<std::array<Index, 2>> nonManifoldEdges;
    // one per edge split off another, in first-occurrence order; `original` is the side of the lowest face
    std::vector<CutSeam> cutSeams;
};

// on every edge with more than two faces, groups the faces into sheets: faces joined around either end of the
// edge through edges with exactly two faces. A sheet holding more than two faces of the edge is regrouped by
// its fans around the smaller end a alone, each holding at most two of them. A group with a single face on
// the edge pairs with the next such group that runs along the edge in the opposite direction. The unit (group
// or pair of groups) with the lowest face keeps the edge; every other one gets a copy of a, and of b too when
// its fans around b hold no other face of the edge, so a two-face edge is never torn. Afterwards every edge
// has at most two faces. Each edge split off another one is recorded as a seam; a seam may have only one end
// copied. Expects valid indices and no repeated index within a face.
NonManifoldCutResult cutNonManifoldEdges(IndexedMesh mesh);

// the number of edges with more than two faces. Expects valid indices.
std::size_t countNonManifoldEdges(const IndexedMesh& mesh);

// vertices whose faces form more than one fan when faces are joined only across edges with exactly two faces
// (bowties, and both ends of an edge with more than two faces), ascending. Expects valid indices.
std::vector<Index> findNonManifoldVertices(const IndexedMesh& mesh);

}  // namespace Geom::Repair
