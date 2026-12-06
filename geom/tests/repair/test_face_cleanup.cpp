#include "geom/repair/FaceCleanup.h"
#include "geom/repair/Weld.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <vector>

namespace {

using IndexList = std::vector<Geom::Index>;
using TriangleList = std::vector<Geom::Triangle>;

}  // namespace

TEST_CASE("removeDegenerateFaces drops a face with a repeated index") {
    const auto result = Geom::Repair::removeDegenerateFaces(BrokenMeshes::repeatedIndexFace());
    CHECK(result.repeatedIndexFaces == 1);
    CHECK(result.zeroAreaFaces == 0);
    CHECK(result.faceMap == IndexList{0});
    CHECK(result.mesh.triangles == TriangleList{{0, 1, 2}});
    CHECK(result.mesh.positions.size() == 3);
}

TEST_CASE("removeDegenerateFaces drops every kind of repeated index") {
    const Geom::IndexedMesh mesh{BrokenMeshes::unitSquarePositions(),
                                 {{0, 0, 1}, {0, 1, 0}, {1, 0, 0}, {2, 2, 2}, {1, 3, 2}}};
    const auto result = Geom::Repair::removeDegenerateFaces(mesh);
    CHECK(result.repeatedIndexFaces == 4);
    CHECK(result.faceMap == IndexList{4});
}

TEST_CASE("removeDegenerateFaces keeps a collinear face and counts it") {
    const auto mesh = BrokenMeshes::collinearFace();
    const auto result = Geom::Repair::removeDegenerateFaces(mesh);
    CHECK(result.repeatedIndexFaces == 0);
    CHECK(result.zeroAreaFaces == 1);
    CHECK(result.faceMap == IndexList{0, 1});
    CHECK(result.mesh.triangles == mesh.triangles);
}

TEST_CASE("a short edge welded away becomes a repeated index and is dropped") {
    const auto welded = Geom::Repair::weld(BrokenMeshes::shortEdgeTriangle(), BrokenMeshes::cWeldEpsilon);
    const auto result = Geom::Repair::removeDegenerateFaces(welded.mesh);
    CHECK(result.repeatedIndexFaces == 1);
    CHECK(result.faceMap == IndexList{0});
    CHECK(result.mesh.triangles == TriangleList{{0, 1, 2}});
}

TEST_CASE("removeDuplicateFaces keeps the first of same-winding copies") {
    const auto result = Geom::Repair::removeDuplicateFaces(BrokenMeshes::sameDuplicates());
    CHECK(result.sameDuplicateFaces == 1);
    CHECK(result.oppositeDuplicateFaces == 0);
    CHECK(result.faceMap == IndexList{0, 2});
    CHECK(result.mesh.triangles == TriangleList{{0, 1, 2}, {1, 3, 2}});
}

TEST_CASE("removeDuplicateFaces drops both sides of an opposite-winding pair") {
    const auto result = Geom::Repair::removeDuplicateFaces(BrokenMeshes::oppositeDuplicates());
    CHECK(result.sameDuplicateFaces == 0);
    CHECK(result.oppositeDuplicateFaces == 2);
    CHECK(result.faceMap == IndexList{2});
    CHECK(result.mesh.triangles == TriangleList{{1, 3, 2}});
}

TEST_CASE("removeDuplicateFaces drops every copy of a group with both windings") {
    const auto result = Geom::Repair::removeDuplicateFaces(BrokenMeshes::mixedDuplicates());
    CHECK(result.sameDuplicateFaces == 0);
    CHECK(result.oppositeDuplicateFaces == 3);
    CHECK(result.faceMap == IndexList{3});
}

TEST_CASE("removeDuplicateFaces handles interleaved groups in input order") {
    // group {0, 2, 4}: one winding; group {1, 3}: both windings
    const Geom::IndexedMesh mesh{BrokenMeshes::unitSquarePositions(),
                                 {{0, 1, 2}, {1, 3, 2}, {2, 0, 1}, {1, 2, 3}, {0, 1, 2}}};
    const auto result = Geom::Repair::removeDuplicateFaces(mesh);
    CHECK(result.sameDuplicateFaces == 2);
    CHECK(result.oppositeDuplicateFaces == 2);
    CHECK(result.faceMap == IndexList{0});
    CHECK(result.mesh.triangles == TriangleList{{0, 1, 2}});
}

TEST_CASE("removeDuplicateFaces leaves a mesh without duplicates unchanged") {
    const auto cube = TestMeshes::unitCubeFan();
    const auto result = Geom::Repair::removeDuplicateFaces(cube);
    CHECK(result.sameDuplicateFaces == 0);
    CHECK(result.oppositeDuplicateFaces == 0);
    CHECK(result.mesh.triangles == cube.triangles);
    CHECK(result.faceMap.size() == 12);
    CHECK(Geom::Repair::removeDuplicateFaces({}).faceMap.empty());
}

TEST_CASE("removeUnreferencedVertices renumbers in first-use order") {
    const auto result = Geom::Repair::removeUnreferencedVertices(BrokenMeshes::tetWithStrayVertex());
    CHECK(result.unreferencedVertices == 1);
    CHECK(result.vertexMap == IndexList{Geom::cInvalidIndex, 0, 2, 1, 3});
    CHECK(result.mesh.triangles == TriangleList{{0, 1, 2}, {0, 2, 3}, {0, 3, 1}, {2, 1, 3}});
    const auto tet = TestMeshes::unitTetrahedron();
    CHECK(result.mesh.positions ==
          std::vector<Geom::Vec3>{tet.positions[0], tet.positions[2], tet.positions[1], tet.positions[3]});
}

TEST_CASE("removeUnreferencedVertices removes every vertex of a mesh without faces") {
    const auto result = Geom::Repair::removeUnreferencedVertices(BrokenMeshes::chain());
    CHECK(result.unreferencedVertices == 3);
    CHECK(result.vertexMap == IndexList(3, Geom::cInvalidIndex));
    CHECK(result.mesh.positions.empty());

    const auto empty = Geom::Repair::removeUnreferencedVertices({});
    CHECK(empty.unreferencedVertices == 0);
    CHECK(empty.vertexMap.empty());
}
