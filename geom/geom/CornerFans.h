#pragma once

#include <cstddef>
#include <vector>

#include "geom/EdgeTable.h"
#include "geom/IndexedMesh.h"
#include "geom/Types.h"

namespace Geom {

// a fan id per corner 3 f + k: two corners at the same vertex are in one fan when they are joined across
// edges with exactly two (distinct) faces. The id is the fan's smallest corner. `table` must be
// buildEdgeTable(mesh); expects valid indices.
std::vector<std::size_t> cornerFans(const IndexedMesh& mesh, const EdgeTable& table);

}  // namespace Geom
