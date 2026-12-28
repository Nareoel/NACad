#pragma once

#include <cstddef>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom::Repair {

struct WeldResult {
    IndexedMesh mesh;
    std::vector<Index> vertexMap;  ///< input vertex -> output vertex
    std::size_t weldedVertices{0};
    bool usedGrid{false};  ///< false when only bit-identical positions were merged
};

/// Merges each vertex into the earliest kept vertex within `epsilon` (distance <= epsilon), or keeps it.
///
/// Kept vertices stay in input order at their exact positions, so a cluster never drifts or chains beyond
/// epsilon. Special cases:
/// - Only bit-identical positions (-0.0 = +0.0) are merged when epsilon is <= 0 or NaN, or when the box of
///   the vertices that faces use is wider than 2^62 x epsilon.
/// - A vertex no face uses that is too far out for int64 grid cells merges with bit-identical ones only, so
///   such an outlier doesn't change how the others are welded.
/// - NaN and infinite positions are never merged.
///
/// \pre The indices are valid.
WeldResult weld(IndexedMesh mesh, Scalar epsilon);

}  // namespace Geom::Repair
