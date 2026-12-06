#include "geom/repair/CorruptFaces.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <cmath>
#include <limits>
#include <vector>

TEST_CASE("dropCorruptFaces drops a face with an out-of-range index") {
    const auto result = Geom::Repair::dropCorruptFaces(BrokenMeshes::badIndex());
    CHECK(result.facesWithBadIndex == 1);
    CHECK(result.facesWithNonFiniteVertex == 0);
    CHECK(result.faceMap == std::vector<Geom::Index>{0, 1, 2, 3});
    CHECK(result.mesh.triangles == TestMeshes::unitTetrahedron().triangles);
    CHECK(result.mesh.positions.size() == 4);
}

TEST_CASE("dropCorruptFaces drops a face on a NaN vertex and keeps the vertex") {
    const auto result = Geom::Repair::dropCorruptFaces(BrokenMeshes::nanVertex());
    CHECK(result.facesWithBadIndex == 0);
    CHECK(result.facesWithNonFiniteVertex == 1);
    CHECK(result.faceMap == std::vector<Geom::Index>{0, 1, 2, 3});
    CHECK(result.mesh.triangles == TestMeshes::unitTetrahedron().triangles);
    REQUIRE(result.mesh.positions.size() == 5);
    CHECK(std::isnan(result.mesh.positions[4].x()));
}

TEST_CASE("dropCorruptFaces counts a face with both defects as a bad index, and keeps face order") {
    auto mesh = BrokenMeshes::nanVertex();
    mesh.positions[3].z() = std::numeric_limits<double>::infinity();
    mesh.triangles.insert(mesh.triangles.begin(), {4, 9, 0});
    // faces: 0 bad + NaN, 1 (0,2,1), 2 (0,1,3) infinite, 3 (0,3,2) infinite, 4 (1,2,3) infinite, 5 NaN
    const auto result = Geom::Repair::dropCorruptFaces(mesh);
    CHECK(result.facesWithBadIndex == 1);
    CHECK(result.facesWithNonFiniteVertex == 4);
    CHECK(result.faceMap == std::vector<Geom::Index>{1});
    CHECK(result.mesh.triangles == std::vector<Geom::Triangle>{{0, 2, 1}});
}

TEST_CASE("dropCorruptFaces keeps a clean mesh and an unused NaN vertex as they are") {
    auto mesh = TestMeshes::unitCubeFan();
    mesh.positions.emplace_back(std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0);
    const auto result = Geom::Repair::dropCorruptFaces(mesh);
    CHECK(result.facesWithBadIndex == 0);
    CHECK(result.facesWithNonFiniteVertex == 0);
    CHECK(result.mesh.triangles == mesh.triangles);
    CHECK(result.mesh.positions.size() == 9);
    CHECK(result.faceMap.size() == 12);

    const auto empty = Geom::Repair::dropCorruptFaces({});
    CHECK(empty.mesh.positions.empty());
    CHECK(empty.mesh.triangles.empty());
    CHECK(empty.faceMap.empty());
}
