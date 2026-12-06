#include "geom/repair/Weld.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <cmath>
#include <limits>
#include <vector>

namespace {

using IndexList = std::vector<Geom::Index>;

constexpr double cEps = BrokenMeshes::cWeldEpsilon;

}  // namespace

TEST_CASE("weld joins the unwelded triangle pair") {
    const auto result = Geom::Repair::weld(BrokenMeshes::unweldedTrianglePair(), cEps);
    CHECK(result.weldedVertices == 2);
    CHECK(result.vertexMap == IndexList{0, 1, 2, 1, 3, 2});
    CHECK(result.mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 2}, {1, 3, 2}});
    CHECK(result.mesh.positions == std::vector<Geom::Vec3>{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0),
                                                           Geom::Vec3(0, 1, 0), Geom::Vec3(1, 1, 0)});
}

TEST_CASE("weld merges at and under epsilon, but not one ulp over it") {
    const double atEpsilon = 1.0 + cEps;
    const auto at = Geom::Repair::weld(BrokenMeshes::pointsOnX({1.0, atEpsilon}), cEps);
    CHECK(at.vertexMap == IndexList{0, 0});
    CHECK(at.weldedVertices == 1);

    const auto under = Geom::Repair::weld(BrokenMeshes::pointsOnX({1.0, 1.0 + cEps / 2.0}), cEps);
    CHECK(under.vertexMap == IndexList{0, 0});

    const double justOver = std::nextafter(atEpsilon, 2.0);
    const auto over = Geom::Repair::weld(BrokenMeshes::pointsOnX({1.0, justOver}), cEps);
    CHECK(over.vertexMap == IndexList{0, 1});
    CHECK(over.weldedVertices == 0);
    CHECK(over.mesh.positions[1].x() == justOver);
}

TEST_CASE("weld merges close points on both sides of a cell boundary and across a cell corner") {
    for (const auto& mesh : {BrokenMeshes::cellBoundaryPair(), BrokenMeshes::cornerCellPair()}) {
        const auto result = Geom::Repair::weld(mesh, cEps);
        CHECK(result.vertexMap == IndexList{0, 1, 1});
        REQUIRE(result.mesh.positions.size() == 2);
        // the representative keeps its exact position
        CHECK(result.mesh.positions[1] == mesh.positions[1]);
    }
}

TEST_CASE("weld keeps the first representative, so a chain of close points doesn't collapse") {
    const auto result = Geom::Repair::weld(BrokenMeshes::chain(), cEps);
    CHECK(result.vertexMap == IndexList{0, 0, 1});
    CHECK(result.weldedVertices == 1);
    CHECK(result.mesh.positions[1].x() == 1.5 * cEps);
}

TEST_CASE("weld picks the earliest representative within epsilon, wherever its cell is") {
    // vertex 2 is 0.75 eps from both earlier vertices; vertex 0 sits in the later-scanned cell
    const auto result = Geom::Repair::weld(BrokenMeshes::pointsOnX({1.5 * cEps, 0.0, 0.75 * cEps}), cEps);
    CHECK(result.vertexMap == IndexList{0, 1, 0});
}

TEST_CASE("weld remaps triangles so a short edge becomes a repeated index") {
    const auto result = Geom::Repair::weld(BrokenMeshes::shortEdgeTriangle(), cEps);
    CHECK(result.vertexMap == IndexList{0, 1, 2, 1});
    CHECK(result.mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 2}, {1, 1, 2}});
}

TEST_CASE("weld with epsilon 0 or below merges bit-identical positions only, and -0.0 equals +0.0") {
    const auto mesh = BrokenMeshes::points({Geom::Vec3(1, 0, 0), Geom::Vec3(1, 0, 0),
                                            Geom::Vec3(std::nextafter(1.0, 2.0), 0, 0), Geom::Vec3(0, 0, 0),
                                            Geom::Vec3(-0.0, 0, -0.0)});
    for (const double epsilon : {0.0, -1.0, std::numeric_limits<double>::quiet_NaN()}) {
        CAPTURE(epsilon);
        const auto result = Geom::Repair::weld(mesh, epsilon);
        CHECK(result.vertexMap == IndexList{0, 0, 1, 2, 2});
        CHECK(result.weldedVertices == 2);
        CHECK_FALSE(result.usedGrid);
    }
    const auto grid = Geom::Repair::weld(mesh, cEps);
    CHECK(grid.vertexMap == IndexList{0, 0, 0, 1, 1});
    CHECK(grid.usedGrid);
}

TEST_CASE("weld falls back to exact merging when the grid would overflow int64 cell coordinates") {
    const double tiny = 0x1p-30;
    // the far point makes the box of the used vertices 2^40 / 2^-30 = 2^70 cells wide, beyond the 2^62 limit
    auto wideMesh = BrokenMeshes::pointsOnX({0.0, 0x1p40, 1.0, 1.0 + 0x1p-31, 1.0});
    wideMesh.triangles = {{0, 1, 2}, {2, 3, 4}};
    const auto wide = Geom::Repair::weld(wideMesh, tiny);
    CHECK(wide.vertexMap == IndexList{0, 1, 2, 3, 2});
    CHECK_FALSE(wide.usedGrid);

    auto narrowMesh = BrokenMeshes::pointsOnX({0.0, 1.0, 1.0 + 0x1p-31, 1.0});
    narrowMesh.triangles = {{0, 1, 2}, {1, 2, 3}};
    const auto narrow = Geom::Repair::weld(narrowMesh, tiny);
    CHECK(narrow.vertexMap == IndexList{0, 1, 1, 1});
    CHECK(narrow.usedGrid);

    const double huge = std::numeric_limits<double>::max();
    auto overflowingMesh = BrokenMeshes::pointsOnX({-huge, huge, huge, 0.0});
    overflowingMesh.triangles = {{0, 1, 3}, {1, 2, 3}};
    const auto overflowingBox = Geom::Repair::weld(overflowingMesh, 1.0);
    CHECK(overflowingBox.vertexMap == IndexList{0, 1, 1, 2});
    CHECK_FALSE(overflowingBox.usedGrid);
}

TEST_CASE("weld spans the grid over used vertices only, so an unused outlier doesn't disable it") {
    // regression: the unused vertex at 1e14 made the grid too fine and switched to exact merging, so the
    // corners 1e-9 apart stayed unwelded
    const auto withOutlier = Geom::Repair::weld(BrokenMeshes::unweldedPairWithFarVertex(), 1e-6);
    auto mesh = BrokenMeshes::unweldedPairWithFarVertex();
    mesh.positions.pop_back();
    const auto without = Geom::Repair::weld(mesh, 1e-6);
    CHECK(without.vertexMap == IndexList{0, 1, 2, 1, 3, 2});
    CHECK(withOutlier.vertexMap == IndexList{0, 1, 2, 1, 3, 2, 4});
    CHECK(withOutlier.mesh.triangles == without.mesh.triangles);
    CHECK(withOutlier.weldedVertices == 2);
}

TEST_CASE("weld merges unused vertices beyond the grid with bit-identical ones only") {
    const double huge = std::numeric_limits<double>::max();
    // no faces, so the grid sits at the origin and +-huge / eps lies far outside the int64 cells
    const auto result =
        Geom::Repair::weld(BrokenMeshes::pointsOnX({-huge, huge, huge, 0.0, 0.5 * cEps}), cEps);
    CHECK(result.vertexMap == IndexList{0, 1, 1, 2, 2});
    CHECK(result.usedGrid);
}

TEST_CASE("weld never merges NaN or infinite positions") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const auto mesh =
        BrokenMeshes::points({Geom::Vec3(nan, 0, 0), Geom::Vec3(nan, 0, 0), Geom::Vec3(0, inf, 0),
                              Geom::Vec3(0, inf, 0), Geom::Vec3(0, 0, 0), Geom::Vec3(0, 0, 0)});
    for (const double epsilon : {0.0, cEps}) {
        CAPTURE(epsilon);
        const auto result = Geom::Repair::weld(mesh, epsilon);
        CHECK(result.vertexMap == IndexList{0, 1, 2, 3, 4, 4});
    }
}

TEST_CASE("weld with an infinite epsilon merges all finite points into the first") {
    const auto result =
        Geom::Repair::weld(TestMeshes::unitCubeFan(), std::numeric_limits<double>::infinity());
    CHECK(result.vertexMap == IndexList(8, 0));
    CHECK(result.weldedVertices == 7);
}

TEST_CASE("weld leaves a welded mesh unchanged and handles the empty mesh") {
    const auto cube = TestMeshes::unitCubeFan();
    const auto result = Geom::Repair::weld(cube, 1e-3);
    CHECK(result.weldedVertices == 0);
    CHECK(result.vertexMap == IndexList{0, 1, 2, 3, 4, 5, 6, 7});
    CHECK(result.mesh.positions == cube.positions);
    CHECK(result.mesh.triangles == cube.triangles);

    const auto empty = Geom::Repair::weld({}, cEps);
    CHECK(empty.weldedVertices == 0);
    CHECK(empty.vertexMap.empty());
    CHECK(empty.mesh.positions.empty());
}

TEST_CASE("weld of an STL-style cube soup gives the 8 corners in first-use order") {
    const auto result = Geom::Repair::weld(BrokenMeshes::soup(TestMeshes::unitCubeFan()), 0.0);
    CHECK(result.weldedVertices == 28);
    const auto corners = TestMeshes::unitCubePositions();
    CHECK(result.mesh.positions == std::vector<Geom::Vec3>{corners[0], corners[3], corners[2], corners[1],
                                                           corners[4], corners[5], corners[6], corners[7]});
}
