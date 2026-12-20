#include "geom/core/BoundingBox.h"
#include "geom/indexed/IndexedMesh.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <cmath>
#include <vector>

namespace {

void sCheckVec(const Geom::Vec3& actual, const Geom::Vec3& expected) {
    for (int i = 0; i < 3; ++i) {
        CAPTURE(i);
        CHECK(actual[i] == doctest::Approx(expected[i]).epsilon(1e-12));
    }
}

}  // namespace

TEST_CASE("default bounding box is empty and its queries are zero") {
    const Geom::BoundingBox box;
    CHECK(box.isEmpty());
    CHECK(box.min() == Geom::Vec3::Zero());
    CHECK(box.max() == Geom::Vec3::Zero());
    CHECK(box.center() == Geom::Vec3::Zero());
    CHECK(box.sizes() == Geom::Vec3::Zero());
    CHECK(box.diagonalLength() == 0.0);
}

TEST_CASE("bounding box of one point is that point") {
    Geom::BoundingBox box;
    const Geom::Vec3 point(1.5, -2.0, 3.25);
    box.extend(point);
    CHECK_FALSE(box.isEmpty());
    CHECK(box.min() == point);
    CHECK(box.max() == point);
    CHECK(box.center() == point);
    CHECK(box.sizes() == Geom::Vec3::Zero());
    CHECK(box.diagonalLength() == 0.0);
}

TEST_CASE("bounding box grows when extended by points") {
    Geom::BoundingBox box;
    box.extend(Geom::Vec3(1, 2, 3));
    box.extend(Geom::Vec3(-1, 5, 0));
    box.extend(Geom::Vec3(0, 0, 4));
    sCheckVec(box.min(), Geom::Vec3(-1, 0, 0));
    sCheckVec(box.max(), Geom::Vec3(1, 5, 4));
    sCheckVec(box.center(), Geom::Vec3(0, 2.5, 2));
    sCheckVec(box.sizes(), Geom::Vec3(2, 5, 4));
    CHECK(box.diagonalLength() == doctest::Approx(std::sqrt(45.0)).epsilon(1e-12));
}

TEST_CASE("bounding box extended by another box covers both") {
    Geom::BoundingBox a;
    a.extend(Geom::Vec3(0, 0, 0));
    a.extend(Geom::Vec3(1, 1, 1));
    Geom::BoundingBox b;
    b.extend(Geom::Vec3(2, -1, 0.5));

    a.extend(b);
    sCheckVec(a.min(), Geom::Vec3(0, -1, 0));
    sCheckVec(a.max(), Geom::Vec3(2, 1, 1));

    Geom::BoundingBox empty;
    empty.extend(b);
    CHECK(empty.min() == b.min());
    CHECK(empty.max() == b.max());
}

TEST_CASE("extending by an empty box changes nothing") {
    Geom::BoundingBox box;
    box.extend(Geom::Vec3(1, 2, 3));
    box.extend(Geom::Vec3(4, 5, 6));
    box.extend(Geom::BoundingBox{});
    sCheckVec(box.min(), Geom::Vec3(1, 2, 3));
    sCheckVec(box.max(), Geom::Vec3(4, 5, 6));

    Geom::BoundingBox empty;
    empty.extend(Geom::BoundingBox{});
    CHECK(empty.isEmpty());
}

TEST_CASE("bounding box of an empty point span is empty") {
    const std::vector<Geom::Vec3> points;
    const auto box = Geom::boundingBox(points);
    CHECK(box.isEmpty());
    CHECK(box.diagonalLength() == 0.0);
}

TEST_CASE("bounding boxes of the test meshes") {
    SUBCASE("unit tetrahedron spans [0, 1]^3") {
        const auto box = Geom::boundingBox(TestMeshes::unitTetrahedron());
        sCheckVec(box.min(), Geom::Vec3(0, 0, 0));
        sCheckVec(box.max(), Geom::Vec3(1, 1, 1));
    }
    SUBCASE("regular tetrahedron spans [-1, 1]^3") {
        const auto box = Geom::boundingBox(TestMeshes::regularTetrahedron());
        sCheckVec(box.min(), Geom::Vec3(-1, -1, -1));
        sCheckVec(box.max(), Geom::Vec3(1, 1, 1));
        sCheckVec(box.center(), Geom::Vec3(0, 0, 0));
        CHECK(box.diagonalLength() == doctest::Approx(2.0 * std::sqrt(3.0)).epsilon(1e-12));
    }
    SUBCASE("unit cube spans [0, 1]^3 with center 1/2 and diagonal sqrt(3)") {
        const auto box = Geom::boundingBox(TestMeshes::unitCubeFan());
        sCheckVec(box.min(), Geom::Vec3(0, 0, 0));
        sCheckVec(box.max(), Geom::Vec3(1, 1, 1));
        sCheckVec(box.center(), Geom::Vec3(0.5, 0.5, 0.5));
        sCheckVec(box.sizes(), Geom::Vec3(1, 1, 1));
        CHECK(box.diagonalLength() == doctest::Approx(std::sqrt(3.0)).epsilon(1e-12));
    }
}
