#pragma once

#include <cstddef>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom::Repair {

struct DegenerateFacesResult {
    IndexedMesh mesh;
    std::vector<Index> faceMap;  // output face -> input face
    std::size_t repeatedIndexFaces{0};
    std::size_t zeroAreaFaces{0};
};

struct DuplicateFacesResult {
    IndexedMesh mesh;
    std::vector<Index> faceMap;  // output face -> input face
    std::size_t sameDuplicateFaces{0};
    std::size_t oppositeDuplicateFaces{0};
};

struct UnreferencedVerticesResult {
    IndexedMesh mesh;
    std::vector<Index> vertexMap;  // input vertex -> output vertex, cInvalidIndex if removed
    std::size_t unreferencedVertices{0};
};

// drops faces that repeat an index; faces with distinct indices and an exactly zero cross product (collinear
// corners) are kept, since dropping them would open cracks, and counted. Expects valid indices.
DegenerateFacesResult removeDegenerateFaces(IndexedMesh mesh);

// faces over the same three vertices: when all of them are wound the same way the first is kept, when both
// windings occur (a zero-thickness wall) all are dropped
DuplicateFacesResult removeDuplicateFaces(IndexedMesh mesh);

// renumbers the referenced vertices in first-use order and drops the rest. Expects valid indices.
UnreferencedVerticesResult removeUnreferencedVertices(IndexedMesh mesh);

}  // namespace Geom::Repair
