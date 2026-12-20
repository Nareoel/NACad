#include "geom/indexed/IndexedMesh.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <cstddef>
#include <limits>

TEST_CASE("hasValidIndices accepts the test meshes and the empty mesh") {
    CHECK(Geom::hasValidIndices(TestMeshes::unitTetrahedron()));
    CHECK(Geom::hasValidIndices(TestMeshes::regularTetrahedron()));
    CHECK(Geom::hasValidIndices(TestMeshes::unitCubeFan()));
    CHECK(Geom::hasValidIndices(TestMeshes::unitCubeSymmetric()));
    CHECK(Geom::hasValidIndices(Geom::IndexedMesh{}));

    const Geom::IndexedMesh pointsOnly{{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0)}, {}};
    CHECK(Geom::hasValidIndices(pointsOnly));
}

TEST_CASE("hasValidIndices rejects an index equal to the vertex count") {
    for (int corner = 0; corner < 3; ++corner) {
        CAPTURE(corner);
        auto mesh = TestMeshes::unitTetrahedron();
        mesh.triangles.back()[corner] = static_cast<Geom::Index>(mesh.positions.size());
        CHECK_FALSE(Geom::hasValidIndices(mesh));
    }

    const Geom::IndexedMesh noPositions{{}, {{0, 0, 0}}};
    CHECK_FALSE(Geom::hasValidIndices(noPositions));
}

TEST_CASE("bounding box of an indexed mesh includes unreferenced vertices") {
    auto mesh = TestMeshes::unitTetrahedron();
    mesh.positions.emplace_back(-2.0, 3.0, 0.5);
    const auto box = Geom::boundingBox(mesh);
    CHECK(box.min() == Geom::Vec3(-2, 0, 0));
    CHECK(box.max() == Geom::Vec3(1, 3, 1));
}

TEST_CASE("bounding box of an empty indexed mesh is empty") {
    CHECK(Geom::boundingBox(Geom::IndexedMesh{}).isEmpty());
}

TEST_CASE("hasFinitePositions rejects NaN and infinite coordinates, used or not") {
    CHECK(Geom::hasFinitePositions(TestMeshes::unitCubeFan()));
    CHECK(Geom::hasFinitePositions(Geom::IndexedMesh{}));
    for (const double bad :
         {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
          -std::numeric_limits<double>::infinity()}) {
        auto mesh = TestMeshes::unitTetrahedron();
        mesh.positions.emplace_back(0.0, bad, 0.0);
        CHECK_FALSE(Geom::hasFinitePositions(mesh));
    }
}

TEST_CASE("fitsMeshIds keeps every half-edge and vertex id below cInvalidIndex at its boundary values") {
    constexpr std::size_t cLimit = Geom::cInvalidIndex;
    CHECK(Geom::fitsMeshIds(0, 0));
    CHECK(Geom::fitsMeshIds(cLimit - 1, 0));
    CHECK(!Geom::fitsMeshIds(cLimit, 0));
    // 6 x 715827882 = 4294967292 half-edges at most
    CHECK(Geom::fitsMeshIds(0, 715827882));
    CHECK(!Geom::fitsMeshIds(0, 715827883));
    CHECK(!Geom::fitsMeshIds(0, std::numeric_limits<std::size_t>::max()));
    // every corner may become a vertex copy
    CHECK(Geom::fitsMeshIds(cLimit - 301, 100));
    CHECK(!Geom::fitsMeshIds(cLimit - 300, 100));
}
