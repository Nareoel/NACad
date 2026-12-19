#include "geom/indexed/SeamCut.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <array>
#include <vector>

namespace {

using IndexList = std::vector<Geom::Index>;

// faces of the flat sheet around its centre vertex 4: 0, 1, 3, 4, 6 and 7, a closed fan
constexpr Geom::Index cCentre = 4;

}  // namespace

TEST_CASE("SeamCutter finds the faces of an edge in ascending order") {
    const Geom::SeamCutter cutter(TestMeshes::flatSheet());
    CHECK(cutter.facesWithEdge(cCentre, 0) == IndexList{0, 1});
    CHECK(cutter.facesWithEdge(cCentre, 8) == IndexList{6, 7});
    CHECK(cutter.facesWithEdge(0, 8).empty());
}

TEST_CASE("splitVertex spreads the copy around a closed fan up to the blocked face") {
    Geom::SeamCutter cutter(TestMeshes::flatSheet());
    const std::array<Geom::Index, 1> start{0};
    const std::array<Geom::Index, 1> blocked{1};
    const Geom::Index copy = cutter.splitVertex(cCentre, start, blocked);
    CHECK(copy == 9);
    CHECK(cutter.facesWithEdge(cCentre, 0) == IndexList{1});
    CHECK(cutter.facesWithEdge(copy, 0) == IndexList{0});
    CHECK(cutter.facesWithEdge(copy, 8) == IndexList{6, 7});
    const auto mesh = cutter.takeMesh();
    REQUIRE(mesh.positions.size() == 10);
    CHECK(mesh.positions[9] == mesh.positions[cCentre]);
    CHECK(mesh.triangles[1] == Geom::Triangle{0, 3, 4});
    CHECK(mesh.triangles[4] == Geom::Triangle{3, 7, 9});
}

TEST_CASE("splitVertex without a blocked face moves the whole fan") {
    Geom::SeamCutter cutter(TestMeshes::flatSheet());
    const std::array<Geom::Index, 1> start{7};
    const Geom::Index copy = cutter.splitVertex(cCentre, start);
    CHECK(cutter.facesWithEdge(cCentre, 0).empty());
    CHECK(cutter.facesWithEdge(copy, 0) == IndexList{0, 1});
}

TEST_CASE("splitVertex returns the vertex itself when no start face uses it") {
    Geom::SeamCutter cutter(TestMeshes::flatSheet());
    const std::array<Geom::Index, 1> start{2};
    CHECK(cutter.splitVertex(cCentre, start, {}) == cCentre);
    CHECK(cutter.mesh().positions.size() == 9);
}

TEST_CASE("cutEdge splits both ends and reports the seam") {
    Geom::SeamCutter cutter(TestMeshes::triangleStrip(4));
    const std::array<Geom::Index, 1> start{2};
    const std::array<Geom::Index, 1> blocked{1};
    const auto seam = cutter.cutEdge(2, 3, start, blocked);
    CHECK(seam.original == std::array<Geom::Index, 2>{2, 3});
    CHECK(seam.copy == std::array<Geom::Index, 2>{6, 7});
    const auto& mesh = cutter.mesh();
    CHECK(mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 2}, {2, 1, 3}, {6, 7, 4}, {4, 7, 5}});
}

TEST_CASE("fan lists the faces around a vertex without splitting it") {
    Geom::SeamCutter cutter(TestMeshes::flatSheet());
    const std::array<Geom::Index, 1> start{0};
    CHECK(cutter.fan(cCentre, start) == IndexList{0, 1, 3, 4, 6, 7});
    const std::array<Geom::Index, 2> blocked{1, 6};
    CHECK(cutter.fan(cCentre, start, blocked) == IndexList{0, 3});
    // a corner vertex: start face 2 doesn't use vertex 0, face 1 does
    const std::array<Geom::Index, 2> mixedStart{2, 1};
    CHECK(cutter.fan(0, mixedStart) == IndexList{0, 1});
    CHECK(cutter.mesh().positions.size() == 9);
}

TEST_CASE("fan stops at edges with more than two faces") {
    // three faces on the edge 0-1 and a fourth face joined to the first across the edge 0-2
    const Geom::IndexedMesh mesh{{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0, 1, 0),
                                  Geom::Vec3(0, 0, 1), Geom::Vec3(0, -1, 0), Geom::Vec3(-1, 1, 0)},
                                 {{0, 1, 2}, {1, 0, 3}, {0, 1, 4}, {0, 2, 5}}};
    Geom::SeamCutter cutter(mesh);
    const std::array<Geom::Index, 1> start{0};
    CHECK(cutter.fan(0, start) == IndexList{0, 3});
    CHECK(cutter.fan(1, start) == IndexList{0});
    CHECK(cutter.facesWithEdge(0, 1) == IndexList{0, 1, 2});
}

TEST_CASE("fan keeps working after many calls") {
    Geom::SeamCutter cutter(TestMeshes::flatSheet());
    const std::array<Geom::Index, 1> start{0};
    for (int call = 0; call < 1000; ++call) {
        REQUIRE(cutter.fan(cCentre, start).size() == 6);
    }
}
