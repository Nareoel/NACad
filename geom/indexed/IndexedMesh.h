#pragma once

#include <cstddef>
#include <vector>

#include "geom/core/BoundingBox.h"
#include "geom/core/Types.h"

namespace Geom {

/// A triangle soup as produced by readers.
///
/// It may hold unwelded, non-manifold or inconsistently oriented input, and even invalid indices.
struct IndexedMesh {
    std::vector<Vec3> positions;
    std::vector<Triangle> triangles;
    /// Compares values: NaN differs from itself, -0.0 equals +0.0.
    bool operator==(const IndexedMesh&) const = default;
};

/// Whether every triangle index is below `positions.size()`.
bool hasValidIndices(const IndexedMesh& mesh);

/// Whether no position is NaN or infinite, including ones no triangle references.
bool hasFinitePositions(const IndexedMesh& mesh);

/// Whether a mesh of this size fits the ids of the half-edge Mesh.
///
/// It does when every half-edge and every vertex gets an id below cInvalidIndex, counting the most copies
/// that splitting bowties could make (one per face corner). Repair::repair() and buildMesh() reject larger
/// input.
bool fitsMeshIds(std::size_t vertexCount, std::size_t faceCount);

/// The box around all positions, including ones no triangle references.
BoundingBox boundingBox(const IndexedMesh& mesh);

}  // namespace Geom
