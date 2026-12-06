#include "geom/EdgeTable.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <array>
#include <vector>

namespace {

using IndexList = std::vector<Geom::Index>;
using EdgeList = std::vector<std::array<Geom::Index, 2>>;

}  // namespace

TEST_CASE("buildEdgeTable lists edges in first-occurrence order with their faces") {
    const Geom::IndexedMesh mesh{
        {Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0, 1, 0), Geom::Vec3(1, 1, 0)},
        {{0, 1, 2}, {1, 3, 2}}};
    const auto table = Geom::buildEdgeTable(mesh);
    CHECK(table.edges == EdgeList{{0, 1}, {1, 2}, {0, 2}, {1, 3}, {2, 3}});
    CHECK(table.edgeFaces == std::vector<IndexList>{{0}, {0, 1}, {0}, {1}, {1}});
    CHECK(table.faceEdges == std::vector<std::array<Geom::Index, 3>>{{0, 1, 2}, {3, 4, 1}});
}

TEST_CASE("buildEdgeTable gives every edge of a closed cube two faces") {
    const auto table = Geom::buildEdgeTable(TestMeshes::unitCubeFan());
    CHECK(table.edges.size() == 18);
    for (const auto& faces : table.edgeFaces) {
        CHECK(faces.size() == 2);
    }
    CHECK(Geom::buildEdgeTable({}).edges.empty());
}
