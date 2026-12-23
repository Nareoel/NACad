#pragma once

#include <span>

#include <Eigen/Geometry>

#include "geom/core/Types.h"

namespace Geom {

// an empty box (the default) reports zero for min, max, center, sizes and diagonal length
class BoundingBox {
   public:
    void extend(const Vec3& point);
    void extend(const BoundingBox& other);

    bool isEmpty() const;
    Vec3 min() const;
    Vec3 max() const;
    Vec3 center() const;
    Vec3 sizes() const;
    Scalar diagonalLength() const;

   private:
    Eigen::AlignedBox<Scalar, 3> box_{};
};

BoundingBox boundingBox(std::span<const Vec3> points);

}  // namespace Geom
