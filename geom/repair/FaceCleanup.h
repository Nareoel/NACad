#pragma once

#include <cstddef>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom::Repair {

struct DegenerateFacesResult {
    IndexedMesh mesh;
    std::vector<Index> faceMap;         ///< output face -> input face
    std::size_t repeatedIndexFaces{0};  ///< dropped
    std::size_t zeroAreaFaces{0};       ///< kept
};

struct DuplicateFacesResult {
    IndexedMesh mesh;
    std::vector<Index> faceMap;             ///< output face -> input face
    std::size_t sameDuplicateFaces{0};      ///< dropped: repeats of a face that was kept
    std::size_t oppositeDuplicateFaces{0};  ///< dropped: every face of a group with both windings
};

struct UnreferencedVerticesResult {
    IndexedMesh mesh;
    std::vector<Index> vertexMap;  ///< input vertex -> output vertex, cInvalidIndex if removed
    std::size_t unreferencedVertices{0};
};

/// Drops faces that repeat an index.
///
/// Faces with distinct indices and an exactly zero cross product (collinear corners) are only counted:
/// dropping them would open cracks.
///
/// \pre The indices are valid.
DegenerateFacesResult removeDegenerateFaces(IndexedMesh mesh);

/// Drops duplicates among the faces over the same three vertices.
///
/// When all of them are wound the same way the first is kept; when both windings occur (a zero-thickness
/// wall) all are dropped.
DuplicateFacesResult removeDuplicateFaces(IndexedMesh mesh);

/// Drops the vertices no face uses and renumbers the others in first-use order.
///
/// \pre The indices are valid.
UnreferencedVerticesResult removeUnreferencedVertices(IndexedMesh mesh);

}  // namespace Geom::Repair
