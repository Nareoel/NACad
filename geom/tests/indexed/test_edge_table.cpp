#include "geom/indexed/EdgeTable.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <array>
#include <cstddef>
#include <vector>

namespace {

using IndexList = std::vector<Geom::Index>;
using OffsetList = std::vector<std::size_t>;
using EdgeList = std::vector<std::array<Geom::Index, 2>>;

IndexList sFacesOf(const Geom::EdgeTable& table, Geom::Index edge) {
    const auto faces = table.facesOf(edge);
    return {faces.begin(), faces.end()};
}

}  // namespace

TEST_CASE("buildEdgeTable lists edges in first-occurrence order with their faces") {
    const Geom::IndexedMesh mesh{
        {Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0, 1, 0), Geom::Vec3(1, 1, 0)},
        {{0, 1, 2}, {1, 3, 2}}};
    const auto table = Geom::buildEdgeTable(mesh);
    CHECK(table.edges == EdgeList{{0, 1}, {1, 2}, {0, 2}, {1, 3}, {2, 3}});
    CHECK(table.edgeCount() == 5);
    CHECK(table.edgeFaceOffsets == OffsetList{0, 1, 3, 4, 5, 6});
    CHECK(table.edgeFaceList == IndexList{0, 0, 1, 0, 1, 1});
    CHECK(sFacesOf(table, 0) == IndexList{0});
    CHECK(sFacesOf(table, 1) == IndexList{0, 1});
    CHECK(sFacesOf(table, 4) == IndexList{1});
    CHECK(table.faceEdges == std::vector<std::array<Geom::Index, 3>>{{0, 1, 2}, {3, 4, 1}});
}

TEST_CASE("buildEdgeTable gives every edge of a closed cube two faces") {
    const auto table = Geom::buildEdgeTable(TestMeshes::unitCubeFan());
    CHECK(table.edges.size() == 18);
    CHECK(table.edgeFaceOffsets.size() == 19);
    CHECK(table.edgeFaceList.size() == 36);
    for (Geom::Index edge = 0; edge < table.edgeCount(); ++edge) {
        CHECK(table.facesOf(edge).size() == 2);
    }
}

TEST_CASE("buildEdgeTable of an empty mesh has one offset and no faces") {
    const auto table = Geom::buildEdgeTable({});
    CHECK(table.edges.empty());
    CHECK(table.edgeCount() == 0);
    CHECK(table.edgeFaceOffsets == OffsetList{0});
    CHECK(table.edgeFaceList.empty());
    CHECK(table.faceEdges.empty());
}

TEST_CASE("buildEdgeTable keeps the faces of an edge with four faces ascending") {
    const auto mesh = BrokenMeshes::twoTetsSharingEdge();
    const auto table = Geom::buildEdgeTable(mesh);
    REQUIRE(table.edges[0] == std::array<Geom::Index, 2>{0, 2});
    CHECK(table.edges.size() == 11);
    CHECK(table.edgeFaceOffsets.size() == table.edges.size() + 1);
    CHECK(table.edgeFaceList.size() == 3 * mesh.triangles.size());
    CHECK(table.edgeFaceOffsets.back() == 3 * mesh.triangles.size());
    // the shared edge 0-1 is the third edge (corner 2) of face 0
    const Geom::Index shared = table.faceEdges[0][2];
    CHECK(table.edges[shared] == std::array<Geom::Index, 2>{0, 1});
    CHECK(sFacesOf(table, shared) == IndexList{0, 1, 4, 5});
}

TEST_CASE("buildEdgeTable lists a face twice on an edge it runs along twice") {
    const auto table = Geom::buildEdgeTable(BrokenMeshes::repeatedIndexFace());
    // face 1 = (1, 1, 2): edges 1-1, 1-2 (also in face 0) and 2-1 again
    CHECK(table.edges == EdgeList{{0, 1}, {1, 2}, {0, 2}, {1, 1}});
    CHECK(sFacesOf(table, 1) == IndexList{0, 1, 1});
    CHECK(sFacesOf(table, 3) == IndexList{1});
    CHECK(table.faceEdges[1] == std::array<Geom::Index, 3>{3, 1, 1});
}
