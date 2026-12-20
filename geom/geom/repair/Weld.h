#pragma once

#include <cstddef>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom::Repair {

struct WeldResult {
    IndexedMesh mesh;
    std::vector<Index> vertexMap;  // input vertex -> output vertex
    std::size_t weldedVertices{0};
    bool usedGrid{false};  // false when only bit-identical positions were merged
};

// merges each vertex into the earliest kept vertex within `epsilon` (distance <= epsilon) or keeps it; kept
// vertices stay in input order at their exact positions, so a cluster never drifts or chains beyond epsilon.
// The grid spans the vertices that faces use, so unused outliers can't coarsen it; an unused vertex too far
// out for int64 cell coordinates merges with bit-identical ones only. epsilon <= 0, or a grid too fine for
// int64 cell coordinates, merges bit-identical positions only (-0.0 == +0.0). NaN/infinite positions are
// never merged. Expects valid indices.
WeldResult weld(IndexedMesh mesh, Scalar epsilon);

}  // namespace Geom::Repair
