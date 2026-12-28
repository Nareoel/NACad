#pragma once

#include <cstddef>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom::Repair {

struct CorruptFacesResult {
    IndexedMesh mesh;
    std::vector<Index> faceMap;  ///< output face -> input face
    std::size_t facesWithBadIndex{0};
    std::size_t facesWithNonFiniteVertex{0};
};

/// Drops faces with an out-of-range index or a NaN or infinite corner.
///
/// A face with both counts as one with a bad index. Positions are kept, so a non-finite vertex stays until
/// removeUnreferencedVertices().
CorruptFacesResult dropCorruptFaces(IndexedMesh mesh);

}  // namespace Geom::Repair
