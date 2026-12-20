#include "geom/mesh/MeshRanges.h"
#include "geom/mesh/Mesh.h"
#include "geom/mesh/MeshBuild.h"
#include "geom/repair/Repair.h"
#include "mesh/MeshTestUtil.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace {

using MeshTestUtil::checkMeshInvariants;
using MeshTestUtil::ids;
using MeshTestUtil::meshOf;

using Geom::EdgeId;
using Geom::FaceId;
using Geom::HalfedgeId;
using Geom::Mesh;
using Geom::VertexId;
using Vertices = std::vector<VertexId>;
using Faces = std::vector<FaceId>;
using Halfedges = std::vector<HalfedgeId>;

static_assert(std::forward_iterator<Geom::ElementIterator<VertexId>>);
static_assert(std::ranges::forward_range<const Geom::ElementRange<VertexId>>);
static_assert(std::ranges::view<Geom::ElementRange<FaceId>>);
static_assert(std::ranges::borrowed_range<Geom::ElementRange<EdgeId>>);
static_assert(std::forward_iterator<Geom::VertexRingIterator<HalfedgeId>>);
static_assert(std::forward_iterator<Geom::VertexRingIterator<FaceId>>);
static_assert(std::sentinel_for<std::default_sentinel_t, Geom::VertexRingIterator<VertexId>>);
static_assert(std::ranges::forward_range<const Geom::VertexRing<VertexId>>);
static_assert(std::ranges::forward_range<const Geom::VertexRing<FaceId>>);
static_assert(std::ranges::view<Geom::VertexRing<EdgeId>>);
static_assert(std::ranges::borrowed_range<Geom::VertexRing<HalfedgeId>>);
static_assert(std::ranges::borrowed_range<decltype(std::declval<const Mesh&>().facesAround(VertexId(0)))>);
static_assert(std::ranges::borrowed_range<decltype(std::declval<const Mesh&>().faces())>);

// rings and element ranges hold a pointer to the mesh, so they can't be taken from a temporary one
template <class MeshT>
concept HalfedgeRingFrom = requires(MeshT&& mesh) { std::forward<MeshT>(mesh).halfedgesAround(VertexId(0)); };
template <class MeshT>
concept VertexRingFrom = requires(MeshT&& mesh) { std::forward<MeshT>(mesh).verticesAround(VertexId(0)); };
template <class MeshT>
concept EdgeRingFrom = requires(MeshT&& mesh) { std::forward<MeshT>(mesh).edgesAround(VertexId(0)); };
template <class MeshT>
concept FaceRingFrom = requires(MeshT&& mesh) { std::forward<MeshT>(mesh).facesAround(VertexId(0)); };
template <class MeshT>
concept ElementsFrom = requires(MeshT&& mesh) { std::forward<MeshT>(mesh).vertices(); };

static_assert(HalfedgeRingFrom<const Mesh&> && VertexRingFrom<const Mesh&> && EdgeRingFrom<const Mesh&> &&
              FaceRingFrom<const Mesh&>);
static_assert(HalfedgeRingFrom<Mesh&> && VertexRingFrom<Mesh&> && EdgeRingFrom<Mesh&> && FaceRingFrom<Mesh&>);
static_assert(!HalfedgeRingFrom<Mesh> && !VertexRingFrom<Mesh> && !EdgeRingFrom<Mesh> && !FaceRingFrom<Mesh>);
static_assert(!HalfedgeRingFrom<const Mesh> && !VertexRingFrom<const Mesh> && !EdgeRingFrom<const Mesh> &&
              !FaceRingFrom<const Mesh>);
static_assert(ElementsFrom<const Mesh&> && ElementsFrom<Mesh&>);
static_assert(!ElementsFrom<Mesh> && !ElementsFrom<const Mesh>);

Vertices sRing(const Mesh& mesh, Geom::Index v) {
    return mesh.verticesAround(VertexId(v)) | std::ranges::to<std::vector>();
}

Faces sFaces(const Mesh& mesh, Geom::Index v) {
    return mesh.facesAround(VertexId(v)) | std::ranges::to<std::vector>();
}

std::vector<std::size_t> sValences(const Mesh& mesh) {
    return mesh.vertices() | std::views::transform([&mesh](VertexId v) { return mesh.valence(v); }) |
           std::ranges::to<std::vector>();
}

struct NamedMesh {
    std::string name;
    Mesh mesh;
};

// the valid test meshes, the empty mesh, a mesh with an isolated vertex, and every broken mesh that repair()
// accepts, built (bowties split)
std::vector<NamedMesh> sAllMeshes() {
    std::vector<NamedMesh> meshes;
    meshes.push_back({"empty", Mesh()});
    meshes.push_back({"unit tetrahedron", meshOf(TestMeshes::unitTetrahedron())});
    meshes.push_back({"regular tetrahedron", meshOf(TestMeshes::regularTetrahedron())});
    meshes.push_back({"cube fan", meshOf(TestMeshes::unitCubeFan())});
    meshes.push_back({"cube symmetric", meshOf(TestMeshes::unitCubeSymmetric())});
    meshes.push_back({"strip 1", meshOf(TestMeshes::triangleStrip(1))});
    meshes.push_back({"strip 5", meshOf(TestMeshes::triangleStrip(5))});
    meshes.push_back({"flat sheet", meshOf(TestMeshes::flatSheet())});
    meshes.push_back({"stray vertex", meshOf(BrokenMeshes::tetWithStrayVertex())});
    for (const auto& [name, input] : BrokenMeshes::all()) {
        auto repaired = Geom::Repair::repair(input);
        if (!repaired) {
            continue;
        }
        meshes.push_back({"repaired " + name, meshOf(repaired->mesh)});
    }
    return meshes;
}

}  // namespace

TEST_CASE("element ranges list the ids 0 .. count of every kind") {
    const auto mesh = meshOf(TestMeshes::triangleStrip(2));
    CHECK((mesh.vertices() | std::ranges::to<std::vector>()) == ids<VertexId>({0, 1, 2, 3}));
    CHECK((mesh.faces() | std::ranges::to<std::vector>()) == ids<FaceId>({0, 1}));
    CHECK(std::ranges::distance(mesh.halfedges()) == 10);
    CHECK(std::ranges::distance(mesh.edges()) == 5);
    CHECK(*std::ranges::next(mesh.halfedges().begin(), 7) == HalfedgeId(7));
    CHECK(mesh.edges().front() == EdgeId(0));

    std::vector<Geom::Index> edges;
    for (const EdgeId e : mesh.edges()) {
        edges.push_back(e.index());
    }
    CHECK(edges == std::vector<Geom::Index>{0, 1, 2, 3, 4});
}

TEST_CASE("element ranges of the empty mesh are empty") {
    const Mesh mesh;
    CHECK(mesh.vertices().empty());
    CHECK(mesh.halfedges().empty());
    CHECK(mesh.edges().empty());
    CHECK(mesh.faces().empty());
    CHECK(Geom::ElementRange<FaceId>().empty());
}

TEST_CASE("element range iterators compare by position and support post-increment") {
    const auto mesh = meshOf(TestMeshes::unitTetrahedron());
    const auto range = mesh.vertices();
    auto it = range.begin();
    const auto old = it++;
    CHECK(*old == VertexId(0));
    CHECK(*it == VertexId(1));
    CHECK(old != it);
    CHECK(std::ranges::next(old) == it);
    CHECK(Geom::ElementIterator<VertexId>() == Geom::ElementIterator<VertexId>());
}

TEST_CASE("the rings of the unit tetrahedron run counter-clockwise from halfedge(v)") {
    const auto mesh = meshOf(TestMeshes::unitTetrahedron());
    CHECK(sRing(mesh, 0) == ids<VertexId>({2, 1, 3}));
    CHECK(sRing(mesh, 1) == ids<VertexId>({0, 2, 3}));
    CHECK(sRing(mesh, 2) == ids<VertexId>({1, 0, 3}));
    CHECK(sRing(mesh, 3) == ids<VertexId>({0, 1, 2}));
    CHECK(sFaces(mesh, 0) == ids<FaceId>({0, 1, 2}));
    CHECK((mesh.halfedgesAround(VertexId(0)) | std::ranges::to<std::vector>()) ==
          Halfedges{HalfedgeId(0), HalfedgeId(5), HalfedgeId(9)});
    const auto edges = mesh.edgesAround(VertexId(0)) | std::ranges::to<std::vector>();
    CHECK(edges == std::vector<EdgeId>{EdgeId(0), EdgeId(2), EdgeId(4)});
    for (const VertexId v : mesh.vertices()) {
        CHECK(mesh.valence(v) == 3);
        CHECK(mesh.halfedgesAround(v).front() == mesh.halfedge(v));
    }
}

TEST_CASE("the rings of a triangle strip start at the boundary and skip its gap in the faces") {
    const auto mesh = meshOf(TestMeshes::triangleStrip(2));
    CHECK(sRing(mesh, 1) == ids<VertexId>({0, 3, 2}));
    CHECK(sFaces(mesh, 1) == ids<FaceId>({1, 0}));
    CHECK(sRing(mesh, 2) == ids<VertexId>({3, 0, 1}));
    CHECK(sFaces(mesh, 2) == ids<FaceId>({0, 1}));
    CHECK(sRing(mesh, 0) == ids<VertexId>({2, 1}));
    CHECK(sFaces(mesh, 0) == ids<FaceId>({0}));
    for (const VertexId v : mesh.vertices()) {
        CAPTURE(v);
        REQUIRE(mesh.isBoundary(v));
        // the boundary half-edge comes first, so the ring starts at its end
        CHECK(mesh.verticesAround(v).front() == mesh.to(mesh.halfedge(v)));
        CHECK(mesh.isBoundary(mesh.halfedgesAround(v).front()));
        CHECK(std::ranges::distance(mesh.facesAround(v)) + 1 ==
              std::ranges::distance(mesh.halfedgesAround(v)));
    }
}

TEST_CASE("the rings of the flat sheet") {
    const auto mesh = meshOf(TestMeshes::flatSheet());
    CHECK(sRing(mesh, 4) == ids<VertexId>({1, 0, 3, 7, 8, 5}));
    CHECK(sFaces(mesh, 4) == ids<FaceId>({0, 1, 4, 7, 6, 3}));
    CHECK(sRing(mesh, 0) == ids<VertexId>({1, 3, 4}));
    CHECK(sRing(mesh, 1) == ids<VertexId>({2, 0, 4, 5}));
    CHECK(sRing(mesh, 2) == ids<VertexId>({5, 1}));
    CHECK(sValences(mesh) == std::vector<std::size_t>{3, 4, 2, 4, 6, 4, 2, 4, 3});
    CHECK(!mesh.isBoundary(VertexId(4)));
    CHECK(mesh.halfedgesAround(VertexId(4)).front() == mesh.halfedge(VertexId(4)));
}

TEST_CASE("the rings of the cube fan") {
    const auto mesh = meshOf(TestMeshes::unitCubeFan());
    CHECK(sRing(mesh, 0) == ids<VertexId>({3, 2, 1, 5, 4, 7}));
    CHECK(sValences(mesh) == std::vector<std::size_t>{6, 4, 4, 4, 4, 4, 6, 4});
}

TEST_CASE("an isolated vertex and the empty mesh give empty rings") {
    const auto mesh = meshOf(BrokenMeshes::tetWithStrayVertex());
    const VertexId stray(0);
    REQUIRE(mesh.isIsolated(stray));
    CHECK(mesh.halfedgesAround(stray).empty());
    CHECK(mesh.verticesAround(stray).empty());
    CHECK(mesh.edgesAround(stray).empty());
    CHECK(mesh.facesAround(stray).empty());
    CHECK(mesh.valence(stray) == 0);
    CHECK(mesh.valence(VertexId(1)) == 3);

    CHECK(Geom::VertexRing<FaceId>().empty());
    CHECK(Geom::VertexRingIterator<VertexId>() == std::default_sentinel);
}

TEST_CASE("ring iterators compare by position and support post-increment") {
    const auto mesh = meshOf(TestMeshes::flatSheet());
    const auto ring = mesh.verticesAround(VertexId(4));
    auto it = ring.begin();
    const auto old = it++;
    CHECK(*old == VertexId(1));
    CHECK(*it == VertexId(0));
    CHECK(old != it);
    CHECK(std::ranges::next(old) == it);
    CHECK(ring.begin() == old);
    // after one lap the iterator is at the start again, but it is the end, not the beginning
    const auto end = std::ranges::next(ring.begin(), 6);
    CHECK(end == std::default_sentinel);
    CHECK(end != ring.begin());
}

TEST_CASE("rings compose with views and outlive the range object") {
    const auto mesh = meshOf(TestMeshes::flatSheet());
    const auto positions = mesh.verticesAround(VertexId(4)) |
                           std::views::transform([&mesh](VertexId w) { return mesh.position(w).x(); }) |
                           std::ranges::to<std::vector>();
    CHECK(positions == std::vector<double>{1, 0, 0, 1, 2, 2});
    // borrowed: the iterator stays usable after the temporary range is gone
    const auto it = std::ranges::find(mesh.verticesAround(VertexId(4)), VertexId(7));
    CHECK(*it == VertexId(7));
    CHECK(*std::ranges::next(it) == VertexId(8));

    std::vector<Geom::Index> faces;
    const Mesh& constMesh = mesh;
    for (const FaceId f : constMesh.facesAround(VertexId(1))) {
        faces.push_back(f.index());
    }
    CHECK(faces.size() == 3);
}

TEST_CASE("faceHalfedges, faceVertices and faceNeighbours share the corner order") {
    const auto mesh = meshOf(TestMeshes::triangleStrip(2));
    // see the strip in test_mesh_validate.cpp: face 0 = h0 h2 h4, face 1 = h3 h6 h8
    CHECK(mesh.faceHalfedges(FaceId(0)) == std::array{HalfedgeId(0), HalfedgeId(2), HalfedgeId(4)});
    CHECK(mesh.faceHalfedges(FaceId(1)) == std::array{HalfedgeId(3), HalfedgeId(6), HalfedgeId(8)});
    CHECK(mesh.faceVertices(FaceId(0)) == std::array{VertexId(0), VertexId(1), VertexId(2)});
    CHECK(mesh.faceVertices(FaceId(1)) == std::array{VertexId(2), VertexId(1), VertexId(3)});
    CHECK(mesh.faceNeighbours(FaceId(0)) == std::array{FaceId(), FaceId(1), FaceId()});
    CHECK(mesh.faceNeighbours(FaceId(1)) == std::array{FaceId(0), FaceId(), FaceId()});

    const auto tet = meshOf(TestMeshes::unitTetrahedron());
    for (const FaceId f : tet.faces()) {
        const auto neighbours = tet.faceNeighbours(f);
        CHECK(std::ranges::none_of(neighbours, [f](FaceId g) { return !g.isValid() || g == f; }));
    }
}

TEST_CASE("ranges and face queries agree with the links on every test mesh") {
    for (const auto& [name, mesh] : sAllMeshes()) {
        CAPTURE(name);
        checkMeshInvariants(mesh);
    }
}
