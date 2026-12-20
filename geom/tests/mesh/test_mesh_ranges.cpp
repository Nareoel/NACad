#include "geom/mesh/MeshRanges.h"
#include "geom/mesh/Mesh.h"
#include "geom/mesh/MeshBuild.h"
#include "geom/repair/Repair.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace {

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

// rings hold a pointer to the mesh, so they can't be taken from a temporary one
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
// element ranges hold only a count, so a temporary mesh is fine
static_assert(ElementsFrom<Mesh>);

Mesh sMesh(const Geom::IndexedMesh& input) {
    auto result = Geom::buildMesh(input);
    REQUIRE(result.has_value());
    return std::move(result->mesh);
}

Vertices sRing(const Mesh& mesh, Geom::Index v) {
    return mesh.verticesAround(VertexId(v)) | std::ranges::to<std::vector>();
}

Faces sFaces(const Mesh& mesh, Geom::Index v) {
    return mesh.facesAround(VertexId(v)) | std::ranges::to<std::vector>();
}

template <class IdT>
std::vector<IdT> sIds(std::initializer_list<Geom::Index> indices) {
    std::vector<IdT> result;
    for (const Geom::Index index : indices) {
        result.emplace_back(index);
    }
    return result;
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
    meshes.push_back({"unit tetrahedron", sMesh(TestMeshes::unitTetrahedron())});
    meshes.push_back({"regular tetrahedron", sMesh(TestMeshes::regularTetrahedron())});
    meshes.push_back({"cube fan", sMesh(TestMeshes::unitCubeFan())});
    meshes.push_back({"cube symmetric", sMesh(TestMeshes::unitCubeSymmetric())});
    meshes.push_back({"strip 1", sMesh(TestMeshes::triangleStrip(1))});
    meshes.push_back({"strip 5", sMesh(TestMeshes::triangleStrip(5))});
    meshes.push_back({"flat sheet", sMesh(TestMeshes::flatSheet())});
    meshes.push_back({"stray vertex", sMesh(BrokenMeshes::tetWithStrayVertex())});
    for (const auto& [name, input] : BrokenMeshes::all()) {
        auto repaired = Geom::Repair::repair(input);
        if (!repaired) {
            continue;
        }
        meshes.push_back({"repaired " + name, sMesh(repaired->mesh)});
    }
    return meshes;
}

}  // namespace

TEST_CASE("element ranges list the ids 0 .. count of every kind") {
    const auto mesh = sMesh(TestMeshes::triangleStrip(2));
    CHECK((mesh.vertices() | std::ranges::to<std::vector>()) == sIds<VertexId>({0, 1, 2, 3}));
    CHECK((mesh.faces() | std::ranges::to<std::vector>()) == sIds<FaceId>({0, 1}));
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
    const Geom::ElementRange<VertexId> range(3);
    auto it = range.begin();
    const auto old = it++;
    CHECK(*old == VertexId(0));
    CHECK(*it == VertexId(1));
    CHECK(old != it);
    CHECK(std::ranges::next(old) == it);
    CHECK(Geom::ElementIterator<VertexId>() == Geom::ElementIterator<VertexId>());
}

TEST_CASE("the rings of the unit tetrahedron run counter-clockwise from halfedge(v)") {
    const auto mesh = sMesh(TestMeshes::unitTetrahedron());
    CHECK(sRing(mesh, 0) == sIds<VertexId>({2, 1, 3}));
    CHECK(sRing(mesh, 1) == sIds<VertexId>({0, 2, 3}));
    CHECK(sRing(mesh, 2) == sIds<VertexId>({1, 0, 3}));
    CHECK(sRing(mesh, 3) == sIds<VertexId>({0, 1, 2}));
    CHECK(sFaces(mesh, 0) == sIds<FaceId>({0, 1, 2}));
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
    const auto mesh = sMesh(TestMeshes::triangleStrip(2));
    CHECK(sRing(mesh, 1) == sIds<VertexId>({0, 3, 2}));
    CHECK(sFaces(mesh, 1) == sIds<FaceId>({1, 0}));
    CHECK(sRing(mesh, 2) == sIds<VertexId>({3, 0, 1}));
    CHECK(sFaces(mesh, 2) == sIds<FaceId>({0, 1}));
    CHECK(sRing(mesh, 0) == sIds<VertexId>({2, 1}));
    CHECK(sFaces(mesh, 0) == sIds<FaceId>({0}));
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
    const auto mesh = sMesh(TestMeshes::flatSheet());
    CHECK(sRing(mesh, 4) == sIds<VertexId>({1, 0, 3, 7, 8, 5}));
    CHECK(sFaces(mesh, 4) == sIds<FaceId>({0, 1, 4, 7, 6, 3}));
    CHECK(sRing(mesh, 0) == sIds<VertexId>({1, 3, 4}));
    CHECK(sRing(mesh, 1) == sIds<VertexId>({2, 0, 4, 5}));
    CHECK(sRing(mesh, 2) == sIds<VertexId>({5, 1}));
    CHECK(sValences(mesh) == std::vector<std::size_t>{3, 4, 2, 4, 6, 4, 2, 4, 3});
    CHECK(!mesh.isBoundary(VertexId(4)));
    CHECK(mesh.halfedgesAround(VertexId(4)).front() == mesh.halfedge(VertexId(4)));
}

TEST_CASE("the rings of the cube fan") {
    const auto mesh = sMesh(TestMeshes::unitCubeFan());
    CHECK(sRing(mesh, 0) == sIds<VertexId>({3, 2, 1, 5, 4, 7}));
    CHECK(sValences(mesh) == std::vector<std::size_t>{6, 4, 4, 4, 4, 4, 6, 4});
}

TEST_CASE("an isolated vertex and the empty mesh give empty rings") {
    const auto mesh = sMesh(BrokenMeshes::tetWithStrayVertex());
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
    const auto mesh = sMesh(TestMeshes::flatSheet());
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
    const auto mesh = sMesh(TestMeshes::flatSheet());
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
    const auto mesh = sMesh(TestMeshes::triangleStrip(2));
    // see the strip in test_mesh_validate.cpp: face 0 = h0 h2 h4, face 1 = h3 h6 h8
    CHECK(mesh.faceHalfedges(FaceId(0)) == std::array{HalfedgeId(0), HalfedgeId(2), HalfedgeId(4)});
    CHECK(mesh.faceHalfedges(FaceId(1)) == std::array{HalfedgeId(3), HalfedgeId(6), HalfedgeId(8)});
    CHECK(mesh.faceVertices(FaceId(0)) == std::array{VertexId(0), VertexId(1), VertexId(2)});
    CHECK(mesh.faceVertices(FaceId(1)) == std::array{VertexId(2), VertexId(1), VertexId(3)});
    CHECK(mesh.faceNeighbours(FaceId(0)) == std::array{FaceId(), FaceId(1), FaceId()});
    CHECK(mesh.faceNeighbours(FaceId(1)) == std::array{FaceId(0), FaceId(), FaceId()});

    const auto tet = sMesh(TestMeshes::unitTetrahedron());
    for (const FaceId f : tet.faces()) {
        const auto neighbours = tet.faceNeighbours(f);
        CHECK(std::ranges::none_of(neighbours, [f](FaceId g) { return !g.isValid() || g == f; }));
    }
}

TEST_CASE("ranges and face queries agree with the links on every test mesh") {
    for (const auto& [name, mesh] : sAllMeshes()) {
        CAPTURE(name);
        std::size_t valenceSum = 0;
        std::vector<std::size_t> faceSeen(mesh.faceCount(), 0);
        for (const VertexId v : mesh.vertices()) {
            valenceSum += mesh.valence(v);
            const auto halfedges = mesh.halfedgesAround(v) | std::ranges::to<std::vector>();
            const auto vertices = mesh.verticesAround(v) | std::ranges::to<std::vector>();
            const auto edges = mesh.edgesAround(v) | std::ranges::to<std::vector>();
            REQUIRE(halfedges.size() == mesh.valence(v));
            REQUIRE(vertices.size() == halfedges.size());
            REQUIRE(edges.size() == halfedges.size());
            for (std::size_t k = 0; k < halfedges.size(); ++k) {
                CHECK(mesh.from(halfedges[k]) == v);
                CHECK(mesh.to(halfedges[k]) == vertices[k]);
                CHECK(Mesh::edge(halfedges[k]) == edges[k]);
                // counter-clockwise: the next outgoing half-edge leaves through the face before this one
                CHECK(halfedges[(k + 1) % halfedges.size()] == Mesh::opposite(mesh.prev(halfedges[k])));
                // a manifold vertex has no ring vertex twice
                CHECK(std::ranges::count(vertices, vertices[k]) == 1);
            }
            // each face around v holds v and the ends of the two outgoing half-edges bounding it, in its own
            // corner order (counter-clockwise for the face)
            std::vector<FaceId> expectedFaces;
            for (std::size_t k = 0; k < halfedges.size(); ++k) {
                const FaceId f = mesh.face(halfedges[k]);
                if (!f.isValid()) {
                    continue;
                }
                expectedFaces.push_back(f);
                const std::array<VertexId, 3> corners{v, vertices[k], vertices[(k + 1) % vertices.size()]};
                const auto faceCorners = mesh.faceVertices(f);
                bool rotation = false;
                for (std::size_t shift = 0; shift < 3; ++shift) {
                    rotation = rotation || (faceCorners[shift] == corners[0] &&
                                            faceCorners[(shift + 1) % 3] == corners[1] &&
                                            faceCorners[(shift + 2) % 3] == corners[2]);
                }
                CHECK(rotation);
            }
            const auto faces = mesh.facesAround(v) | std::ranges::to<std::vector>();
            CHECK(faces == expectedFaces);
            CHECK(faces.size() + (mesh.isBoundary(v) ? 1 : 0) == mesh.valence(v));
            for (const FaceId f : faces) {
                REQUIRE(f.isValid());
                ++faceSeen[f.index()];
                CHECK(std::ranges::count(mesh.faceVertices(f), v) == 1);
            }
        }
        CHECK(valenceSum == mesh.halfedgeCount());
        CHECK(std::ranges::all_of(faceSeen, [](std::size_t seen) { return seen == 3; }));

        for (const FaceId f : mesh.faces()) {
            const auto halfedges = mesh.faceHalfedges(f);
            const auto vertices = mesh.faceVertices(f);
            const auto neighbours = mesh.faceNeighbours(f);
            CHECK(halfedges[0] == mesh.halfedge(f));
            for (int k = 0; k < 3; ++k) {
                CHECK(mesh.next(halfedges[k]) == halfedges[(k + 1) % 3]);
                CHECK(mesh.face(halfedges[k]) == f);
                CHECK(mesh.from(halfedges[k]) == vertices[k]);
                const FaceId g = neighbours[k];
                CHECK(g == mesh.face(Mesh::opposite(halfedges[k])));
                if (g.isValid()) {
                    // symmetric: f is g's neighbour across the same edge
                    const auto back = mesh.faceNeighbours(g);
                    const auto across = mesh.faceHalfedges(g);
                    bool found = false;
                    for (int j = 0; j < 3; ++j) {
                        found = found || (back[j] == f && across[j] == Mesh::opposite(halfedges[k]));
                    }
                    CHECK(found);
                } else {
                    CHECK(mesh.isBoundary(Mesh::edge(halfedges[k])));
                }
            }
        }
    }
}
