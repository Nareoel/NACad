#include "geom/core/BoundingBox.h"

namespace Geom {

void BoundingBox::extend(const Vec3& point) { box_.extend(point); }

void BoundingBox::extend(const BoundingBox& other) {
    if (!other.isEmpty()) {
        box_.extend(other.box_);
    }
}

bool BoundingBox::isEmpty() const { return box_.isEmpty(); }

Vec3 BoundingBox::min() const { return isEmpty() ? Vec3::Zero() : Vec3(box_.min()); }

Vec3 BoundingBox::max() const { return isEmpty() ? Vec3::Zero() : Vec3(box_.max()); }

Vec3 BoundingBox::center() const { return isEmpty() ? Vec3::Zero() : Vec3(box_.center()); }

Vec3 BoundingBox::sizes() const { return isEmpty() ? Vec3::Zero() : Vec3(box_.sizes()); }

Scalar BoundingBox::diagonalLength() const { return isEmpty() ? Scalar{0} : box_.diagonal().norm(); }

BoundingBox boundingBox(std::span<const Vec3> points) {
    BoundingBox box;
    for (const auto& point : points) {
        box.extend(point);
    }
    return box;
}

}  // namespace Geom
