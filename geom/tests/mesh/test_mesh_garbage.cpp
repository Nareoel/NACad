#include "geom/mesh/Mesh.h"
#include "geom/mesh/MeshBuild.h"
#include "geom/mesh/MeshValidate.h"
#include "geom/mesh/MeshTopology.h"
#include "mesh/MeshTestUtil.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <array>
#include <cstddef>
#include <ranges>
#include <utility>
#include <vector>

namespace {

using MeshTestUtil::checkMeshInvariants;
using MeshTestUtil::ids;
using MeshTestUtil::meshOf;

using Geom::EdgeId;
using Geom::FaceId;
using Geom::HalfedgeId;
using Geom::Index;
using Geom::Mesh;
using Geom::VertexId;

constexpr Index cNone = Geom::cInvalidIndex;

template <class IdT>
std::vector<IdT> sIdentity(std::size_t count) {
    std::vector<IdT> result;
    for (std::size_t k = 0; k < count; ++k) {
        result.emplace_back(static_cast<Index>(k));
    }
    return result;
}

// the flat sheet without f2 and f3 (no bowtie): v2 and the edges e5 = 1-5, e6 = 5-2, e7 = 2-1 go too
Mesh sSheetWithGarbage() {
    auto mesh = meshOf(TestMeshes::flatSheet());
    mesh.deleteFaces(ids<FaceId>({2, 3}));
    REQUIRE(Geom::validate(mesh).has_value());
    return mesh;
}

}  // namespace

TEST_CASE("garbageCollect compacts in order and returns the maps") {
    const auto before = sSheetWithGarbage();
    auto mesh = before;
    const auto maps = mesh.garbageCollect();
    CHECK(maps.vertex == ids<VertexId>({0, 1, cNone, 2, 3, 4, 5, 6, 7}));
    CHECK(maps.edge == ids<EdgeId>({0, 1, 2, 3, 4, cNone, cNone, cNone, 5, 6, 7, 8, 9, 10, 11, 12}));
    CHECK(maps.face == ids<FaceId>({0, 1, cNone, cNone, 2, 3, 4, 5}));
    // half-edge h of edge e maps to 2 edge[e] + (h & 1)
    CHECK(maps.halfedge(HalfedgeId(17)) == HalfedgeId(11));
    CHECK(maps.halfedge(HalfedgeId(16)) == HalfedgeId(10));
    CHECK(maps.halfedge(HalfedgeId(3)) == HalfedgeId(3));
    CHECK(maps.halfedge(HalfedgeId(10)) == HalfedgeId());

    CHECK(!mesh.hasGarbage());
    CHECK(mesh.vertexSlotCount() == 8);
    CHECK(mesh.edgeSlotCount() == 13);
    CHECK(mesh.halfedgeSlotCount() == 26);
    CHECK(mesh.faceSlotCount() == 6);
    CHECK(mesh.vertexCount() == 8);
    CHECK(mesh.faceCount() == 6);
    checkMeshInvariants(mesh);

    // positions follow their vertices, links and faces follow the maps
    for (const VertexId v : before.vertices()) {
        const VertexId w = maps.vertex[v.index()];
        CHECK(mesh.position(w) == before.position(v));
        CHECK(mesh.halfedge(w) == maps.halfedge(before.halfedge(v)));
    }
    for (const HalfedgeId h : before.halfedges()) {
        const HalfedgeId g = maps.halfedge(h);
        CHECK(mesh.to(g) == maps.vertex[before.to(h).index()]);
        CHECK(mesh.next(g) == maps.halfedge(before.next(h)));
        CHECK(mesh.prev(g) == maps.halfedge(before.prev(h)));
        CHECK(mesh.face(g) == (before.isBoundary(h) ? FaceId() : maps.face[before.face(h).index()]));
    }
    for (const FaceId f : before.faces()) {
        const auto corners = before.faceVertices(f);
        const auto mapped = mesh.faceVertices(maps.face[f.index()]);
        for (int k = 0; k < 3; ++k) {
            CHECK(mapped[k] == maps.vertex[corners[k].index()]);
        }
    }
    CHECK(Geom::eulerCharacteristic(mesh) == Geom::eulerCharacteristic(before));
    CHECK(Geom::boundaryLoopCount(mesh) == Geom::boundaryLoopCount(before));
    CHECK(Geom::componentCount(mesh) == Geom::componentCount(before));
}

TEST_CASE("toIndexedMesh of a mesh with garbage gives the compacted faces") {
    const auto mesh = sSheetWithGarbage();
    const auto indexed = Geom::toIndexedMesh(mesh);
    REQUIRE(indexed.has_value());
    // the sheet's faces without f2, f3, renumbered by the vertex map above
    const std::vector<Geom::Triangle> expected{{0, 3, 1}, {0, 2, 3}, {2, 6, 3},
                                               {2, 5, 6}, {3, 7, 4}, {3, 6, 7}};
    CHECK(indexed->triangles == expected);
    REQUIRE(indexed->positions.size() == 8);
    CHECK(indexed->positions[2] == Geom::Vec3(0, 1, 0));
    // the source keeps its garbage
    CHECK(mesh.hasGarbage());

    auto compacted = mesh;
    compacted.garbageCollect();
    const auto direct = Geom::toIndexedMesh(compacted);
    REQUIRE(direct.has_value());
    CHECK(direct->triangles == indexed->triangles);
    CHECK(direct->positions == indexed->positions);
    // and building it again gives the same faces back
    const auto rebuilt = Geom::buildMesh(*indexed);
    REQUIRE(rebuilt.has_value());
    CHECK(Geom::toIndexedMesh(rebuilt->mesh)->triangles == expected);
}

TEST_CASE("garbageCollect keeps bowtie copies and drops deleted copies") {
    auto mesh = meshOf(TestMeshes::flatSheet());
    mesh.deleteFace(FaceId(3));
    REQUIRE(Geom::validate(mesh).has_value());
    mesh.deleteFace(FaceId(2));
    REQUIRE(Geom::validate(mesh).has_value());
    // the first call gave f2 the copy v9 of v1 and f6 the copy v10 of v5, so f2 = (9, 5, 2) was all that v9,
    // v5 and v2 held: the second call deletes them, and v10 becomes v7
    const auto maps = mesh.garbageCollect();
    CHECK(maps.vertex == ids<VertexId>({0, 1, cNone, 2, 3, cNone, 4, 5, 6, cNone, 7}));
    CHECK(mesh.position(VertexId(7)) == Geom::Vec3(2, 1, 0));
    CHECK(mesh.vertexCount() == 8);
    checkMeshInvariants(mesh);
}

TEST_CASE("garbageCollect without garbage returns identity maps and changes nothing") {
    auto mesh = meshOf(TestMeshes::unitCubeFan());
    const auto before = Geom::toIndexedMesh(mesh);
    const auto maps = mesh.garbageCollect();
    CHECK(maps.vertex == sIdentity<VertexId>(8));
    CHECK(maps.edge == sIdentity<EdgeId>(18));
    CHECK(maps.face == sIdentity<FaceId>(12));
    CHECK(Geom::toIndexedMesh(mesh)->triangles == before->triangles);

    Mesh empty;
    const auto emptyMaps = empty.garbageCollect();
    CHECK(emptyMaps.vertex.empty());
    CHECK(emptyMaps.edge.empty());
    CHECK(emptyMaps.face.empty());
    CHECK(Geom::validate(empty).has_value());
}

TEST_CASE("garbageCollect after deleting every face keeps only the older isolated vertices") {
    auto mesh = meshOf(BrokenMeshes::tetWithStrayVertex());
    mesh.deleteFaces(mesh.faces() | std::ranges::to<std::vector>());
    REQUIRE(Geom::validate(mesh).has_value());
    const auto maps = mesh.garbageCollect();
    CHECK(maps.vertex == ids<VertexId>({0, cNone, cNone, cNone, cNone}));
    CHECK(maps.face == ids<FaceId>({cNone, cNone, cNone, cNone}));
    CHECK(mesh.vertexSlotCount() == 1);
    CHECK(mesh.edgeSlotCount() == 0);
    CHECK(mesh.faceSlotCount() == 0);
    CHECK(mesh.isIsolated(VertexId(0)));
    CHECK(Geom::isolatedVertexCount(mesh) == 1);
    checkMeshInvariants(mesh);
}

TEST_CASE("deleting and collecting repeatedly keeps the mesh valid") {
    auto mesh = meshOf(TestMeshes::unitCubeSymmetric());
    while (mesh.faceCount() > 0) {
        // the face with the highest id, then the lowest one left
        mesh.deleteFace(FaceId(static_cast<Index>(mesh.faceSlotCount() - 1)));
        checkMeshInvariants(mesh);
        mesh.garbageCollect();
        checkMeshInvariants(mesh);
        if (mesh.faceCount() > 0) {
            mesh.deleteFace(FaceId(0));
            checkMeshInvariants(mesh);
        }
    }
    mesh.garbageCollect();
    CHECK(mesh.vertexSlotCount() == 0);
    CHECK(mesh.edgeSlotCount() == 0);
}

TEST_CASE("GarbageMaps maps an invalid half-edge to an invalid one") {
    auto mesh = sSheetWithGarbage();
    const auto maps = mesh.garbageCollect();
    CHECK(maps.halfedge(HalfedgeId()) == HalfedgeId());
    CHECK(Geom::GarbageMaps().halfedge(HalfedgeId()) == HalfedgeId());
}
