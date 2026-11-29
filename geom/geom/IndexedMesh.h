#pragma once

#include <vector>

#include "geom/BoundingBox.h"
#include "geom/Types.h"

namespace Geom {

// triangle soup as produced by readers; may hold unwelded, non-manifold or inconsistently oriented input
struct IndexedMesh {
    std::vector<Vec3> positions;
    std::vector<Triangle> triangles;
};

bool hasValidIndices(const IndexedMesh& mesh);

// covers all positions, including ones no triangle references
BoundingBox boundingBox(const IndexedMesh& mesh);

}  // namespace Geom
