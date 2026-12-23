#pragma once

#include <cstddef>
#include <cstdint>

#include "geom/mesh/Mesh.h"

namespace Geom {

std::size_t isolatedVertexCount(const Mesh& mesh);

// the Euler characteristic of the surface, V - E + F with isolated vertices left out (2 per closed sphere,
// 1 per disc); expects a valid mesh
std::int64_t eulerCharacteristic(const Mesh& mesh);

// expects a valid mesh
std::size_t boundaryLoopCount(const Mesh& mesh);

// connected pieces with faces; isolated vertices don't count. Expects a valid mesh.
std::size_t componentCount(const Mesh& mesh);

}  // namespace Geom
