#pragma once

#include <vector>

#include "geom/core/BoundingBox.h"
#include "geom/core/Types.h"

namespace Geom {

// triangle soup as produced by readers; may hold unwelded, non-manifold or inconsistently oriented input
struct IndexedMesh {
    std::vector<Vec3> positions;
    std::vector<Triangle> triangles;
};

bool hasValidIndices(const IndexedMesh& mesh);

// checks every position, including ones no triangle references
bool hasFinitePositions(const IndexedMesh& mesh);

// covers all positions, including ones no triangle references
BoundingBox boundingBox(const IndexedMesh& mesh);

}  // namespace Geom
