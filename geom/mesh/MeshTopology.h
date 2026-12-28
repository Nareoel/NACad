#pragma once

#include <cstddef>
#include <cstdint>

#include "geom/mesh/Mesh.h"

namespace Geom {

/// The number of live vertices without edges.
std::size_t isolatedVertexCount(const Mesh& mesh);

/// The Euler characteristic V - E + F of the surface: 2 per closed sphere, 1 per disc.
///
/// Only live elements count, and isolated vertices are left out.
///
/// \pre The mesh passes validate().
std::int64_t eulerCharacteristic(const Mesh& mesh);

/// The number of loops of boundary half-edges.
///
/// \pre The mesh passes validate().
std::size_t boundaryLoopCount(const Mesh& mesh);

/// The number of connected pieces with faces; isolated vertices don't count.
///
/// \pre The mesh passes validate().
std::size_t componentCount(const Mesh& mesh);

}  // namespace Geom
