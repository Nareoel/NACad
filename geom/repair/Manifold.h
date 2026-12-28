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
    /// The edges that had more than two faces, sorted, in input indices. The vertices keep these indices in
    /// the output, but cutting another edge may leave no output edge between them.
    std::vector<std::array<Index, 2>> nonManifoldEdges;
    /// One per edge split off another, in first-occurrence order; `original` is the side of the lowest face.
    /// A seam may have only one end copied.
    std::vector<CutSeam> cutSeams;
};

/// Cuts the mesh so that every edge has at most two faces.
///
/// An edge with exactly two faces is never torn. The faces of an edge with more are split off one unit (one
/// or two faces) at a time, never the unit with the lowest face, until at most two faces are left. These may
/// still run along the edge the same way; orient() handles that. A unit split off gets a copy of one or both
/// end vertices. Copies are appended to the positions; input vertices keep their indices, but cutting another
/// edge may later move the remaining faces to a copy too.
///
/// \pre The indices are valid and no face repeats an index.
NonManifoldCutResult cutNonManifoldEdges(IndexedMesh mesh);

/// The number of edges with more than two faces.
///
/// \pre The indices are valid.
std::size_t countNonManifoldEdges(const IndexedMesh& mesh);

/// The vertices whose faces form more than one fan, ascending.
///
/// Faces are joined only across edges with exactly two faces, so these are the bowties and both ends of every
/// edge with more than two faces.
///
/// \pre The indices are valid.
std::vector<Index> findNonManifoldVertices(const IndexedMesh& mesh);

}  // namespace Geom::Repair
