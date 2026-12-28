#pragma once

#include <array>
#include <cstdint>
#include <limits>

#include <Eigen/Core>

namespace Geom {

/// The number type used everywhere in `geom/`.
using Scalar = double;
using Vec2 = Eigen::Matrix<Scalar, 2, 1>;
using Vec3 = Eigen::Matrix<Scalar, 3, 1>;
using Index = std::uint32_t;
using Triangle = std::array<Index, 3>;

/// Stands for "no element", e.g. for a removed vertex in an index map.
constexpr Index cInvalidIndex = std::numeric_limits<Index>::max();

}  // namespace Geom
