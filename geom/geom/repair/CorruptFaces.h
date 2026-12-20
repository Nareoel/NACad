#pragma once

#include <cstddef>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom::Repair {

struct CorruptFacesResult {
    IndexedMesh mesh;
    std::vector<Index> faceMap;  // output face -> input face
    std::size_t facesWithBadIndex{0};
    std::size_t facesWithNonFiniteVertex{0};
};

// drops faces with an out-of-range index or a NaN/infinite corner (a bad index wins when both apply);
// positions are kept, so a non-finite vertex stays until unreferenced vertices are removed
CorruptFacesResult dropCorruptFaces(IndexedMesh mesh);

}  // namespace Geom::Repair
