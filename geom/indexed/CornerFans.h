#pragma once

#include <cstddef>
#include <vector>

#include "geom/indexed/EdgeTable.h"
#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom {

/// Groups the face corners around every vertex into fans.
///
/// Two corners at the same vertex are in one fan when they are joined across edges with exactly two
/// (distinct) faces.
///
/// \pre `table` is buildEdgeTable(mesh), and the indices are valid.
/// \return Per corner `3 f + k` the id of its fan, which is the fan's smallest corner.
std::vector<std::size_t> cornerFans(const IndexedMesh& mesh, const EdgeTable& table);

}  // namespace Geom
