#pragma once

#include <array>
#include <cstdint>

#include <Eigen/Core>

namespace Geom {

using Scalar = double;
using Vec3 = Eigen::Matrix<Scalar, 3, 1>;
using Index = std::uint32_t;
using Triangle = std::array<Index, 3>;

}  // namespace Geom
