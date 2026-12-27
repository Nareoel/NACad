#pragma once

#include <cstddef>
#include <vector>

#include "geom/core/BoundingBox.h"
#include "geom/core/Types.h"

namespace Geom {

// triangle soup as produced by readers; may hold unwelded, non-manifold or inconsistently oriented input
struct IndexedMesh {
    std::vector<Vec3> positions;
    std::vector<Triangle> triangles;
    // compares values: NaN differs from itself, -0.0 equals +0.0
    bool operator==(const IndexedMesh&) const = default;
};

bool hasValidIndices(const IndexedMesh& mesh);

// checks every position, including ones no triangle references
bool hasFinitePositions(const IndexedMesh& mesh);

// whether a mesh with this many vertices and faces gets ids below cInvalidIndex for every half-edge and every
// vertex of the half-edge Mesh, bowtie copies included; Repair::repair() and buildMesh() reject larger input
bool fitsMeshIds(std::size_t vertexCount, std::size_t faceCount);

// covers all positions, including ones no triangle references
BoundingBox boundingBox(const IndexedMesh& mesh);

}  // namespace Geom
