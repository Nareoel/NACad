#include "geom/indexed/CornerFans.h"
#include "geom/indexed/EdgeTable.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <cstddef>
#include <vector>

namespace {

using IndexList = std::vector<std::size_t>;

IndexList sFans(const Geom::IndexedMesh& mesh) { return Geom::cornerFans(mesh, Geom::buildEdgeTable(mesh)); }

}  // namespace

TEST_CASE("cornerFans gives every vertex of a closed tetrahedron one fan, named by its smallest corner") {
    // faces (0, 2, 1), (0, 1, 3), (0, 3, 2), (1, 2, 3): vertex 0 = corners 0, 3, 6; vertex 2 = 1, 8, 10;
    // vertex 1 = 2, 4, 9; vertex 3 = 5, 7, 11
    CHECK(sFans(TestMeshes::unitTetrahedron()) == IndexList{0, 1, 2, 0, 2, 5, 0, 5, 1, 2, 1, 5});
}

TEST_CASE("cornerFans joins corners across an edge with two faces only") {
    // faces (0, 1, 2) and (2, 1, 3) share the edge 1-2
    CHECK(sFans(TestMeshes::triangleStrip(2)) == IndexList{0, 1, 2, 2, 1, 5});
}

TEST_CASE("cornerFans keeps the two triangles of a bowtie apart") {
    // vertex 0 is corner 0 and corner 3: two fans
    CHECK(sFans(BrokenMeshes::bowtie()) == IndexList{0, 1, 2, 3, 4, 5});
}

TEST_CASE("cornerFans keeps two closed fans at one vertex apart") {
    // vertex 0 is corners 0, 3, 6 of the first tetrahedron and 12, 15, 18 of the second; each tetrahedron is
    // closed around it, so there are two fans and no gap between them
    const auto fans = sFans(BrokenMeshes::twoTetsSharingVertex());
    REQUIRE(fans.size() == 24);
    CHECK(IndexList{fans[0], fans[3], fans[6]} == IndexList{0, 0, 0});
    CHECK(IndexList{fans[12], fans[15], fans[18]} == IndexList{12, 12, 12});
}

TEST_CASE("cornerFans doesn't join across an edge with three faces") {
    // every edge of the fin has one face or three, so each of the 9 corners is a fan of its own, and both
    // ends of the fin edge 0-1 have three fans
    CHECK(sFans(BrokenMeshes::fin()) == IndexList{0, 1, 2, 3, 4, 5, 6, 7, 8});
}

TEST_CASE("cornerFans of an empty mesh is empty") { CHECK(sFans({}).empty()); }
