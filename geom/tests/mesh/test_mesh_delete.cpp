#include "geom/mesh/Mesh.h"
#include "geom/mesh/MeshBuild.h"
#include "geom/mesh/MeshTopology.h"
#include "geom/mesh/MeshValidate.h"
#include "geom/repair/Repair.h"
#include "mesh/MeshTestUtil.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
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
using Geom::Index;
using Geom::Mesh;
using Geom::VertexId;
using Vertices = std::vector<VertexId>;
using Faces = std::vector<FaceId>;

Vertices sRing(const Mesh& mesh, Index v) {
    return mesh.verticesAround(VertexId(v)) | std::ranges::to<std::vector>();
}

Faces sFacesAround(const Mesh& mesh, Index v) {
    return mesh.facesAround(VertexId(v)) | std::ranges::to<std::vector>();
}

struct Counts {
    std::size_t vertices{0};
    std::size_t edges{0};
    std::size_t faces{0};
    std::size_t vertexSlots{0};
    std::size_t edgeSlots{0};
    std::size_t faceSlots{0};
    bool operator==(const Counts&) const = default;
};

Counts sCounts(const Mesh& mesh) {
    return {mesh.vertexCount(),     mesh.edgeCount(),     mesh.faceCount(),
            mesh.vertexSlotCount(), mesh.edgeSlotCount(), mesh.faceSlotCount()};
}

struct Topology {
    std::int64_t euler{0};
    std::size_t boundaryLoops{0};
    std::size_t components{0};
    bool operator==(const Topology&) const = default;
};

Topology sTopology(const Mesh& mesh) {
    return {Geom::eulerCharacteristic(mesh), Geom::boundaryLoopCount(mesh), Geom::componentCount(mesh)};
}

// the surface without counting vertex ids: live faces, live edges, vertices with faces, topology
struct Surface {
    std::size_t faces{0};
    std::size_t edges{0};
    std::size_t usedVertices{0};
    Topology topology;
    bool operator==(const Surface&) const = default;
};

Surface sSurface(const Mesh& mesh) {
    return {mesh.faceCount(), mesh.edgeCount(), mesh.vertexCount() - Geom::isolatedVertexCount(mesh),
            sTopology(mesh)};
}

// an n x n grid of unit quads (vertex (n + 1) row + column), wound like flatSheet
Geom::IndexedMesh sGrid(Index n) {
    Geom::IndexedMesh mesh;
    for (Index row = 0; row <= n; ++row) {
        for (Index column = 0; column <= n; ++column) {
            mesh.positions.emplace_back(column, row, 0.0);
        }
    }
    for (Index row = 0; row < n; ++row) {
        for (Index column = 0; column < n; ++column) {
            const Index a = (n + 1) * row + column;
            mesh.triangles.push_back({a, a + n + 2, a + 1});
            mesh.triangles.push_back({a, a + n + 1, a + n + 2});
        }
    }
    return mesh;
}

// a closed n x m torus grid: vertex m row + column, every index wrapping
Geom::IndexedMesh sTorus(Index n, Index m) {
    Geom::IndexedMesh mesh;
    for (Index row = 0; row < n; ++row) {
        for (Index column = 0; column < m; ++column) {
            mesh.positions.emplace_back(column, row, 0.0);
        }
    }
    const auto id = [m, n](Index row, Index column) { return m * (row % n) + column % m; };
    for (Index row = 0; row < n; ++row) {
        for (Index column = 0; column < m; ++column) {
            const Index a = id(row, column);
            const Index b = id(row, column + 1);
            const Index c = id(row + 1, column + 1);
            const Index d = id(row + 1, column);
            mesh.triangles.push_back({a, c, b});
            mesh.triangles.push_back({a, d, c});
        }
    }
    return mesh;
}

Geom::IndexedMesh sWithout(const Geom::IndexedMesh& input, const Faces& faces) {
    Geom::IndexedMesh result{input.positions, {}};
    for (std::size_t f = 0; f < input.triangles.size(); ++f) {
        if (std::ranges::find(faces, FaceId(static_cast<Index>(f))) == faces.end()) {
            result.triangles.push_back(input.triangles[f]);
        }
    }
    return result;
}

struct NamedInput {
    std::string name;
    Geom::IndexedMesh mesh;
};

std::vector<NamedInput> sInputs() {
    std::vector<NamedInput> inputs{{"unit tetrahedron", TestMeshes::unitTetrahedron()},
                                   {"cube fan", TestMeshes::unitCubeFan()},
                                   {"cube symmetric", TestMeshes::unitCubeSymmetric()},
                                   {"strip 5", TestMeshes::triangleStrip(5)},
                                   {"flat sheet", TestMeshes::flatSheet()},
                                   {"grid 3", sGrid(3)},
                                   {"torus 3 x 4", sTorus(3, 4)},
                                   {"stray vertex", BrokenMeshes::tetWithStrayVertex()},
                                   {"two tetrahedra sharing a vertex", BrokenMeshes::twoTetsSharingVertex()},
                                   {"bowtie", BrokenMeshes::bowtie()}};
    for (const auto& [name, input] : BrokenMeshes::all()) {
        if (auto repaired = Geom::Repair::repair(input)) {
            inputs.push_back({"repaired " + name, std::move(repaired->mesh)});
        }
    }
    return inputs;
}

// deletes `faces` from the mesh built from `input` and checks the result against an independent build of
// the remaining faces, its geometry and its garbage-collected form
void sCheckDeletion(const Geom::IndexedMesh& input, const Faces& faces) {
    const auto original = meshOf(input);
    auto mesh = original;
    const auto before = sCounts(mesh);
    const std::vector<Geom::Vec3> positionsBefore(mesh.positions().begin(), mesh.positions().end());
    const auto result = mesh.deleteFaces(faces);

    checkMeshInvariants(mesh);
    CHECK(mesh.faceCount() == before.faces - faces.size());
    CHECK(mesh.faceSlotCount() == before.faceSlots);
    CHECK(mesh.edgeSlotCount() == before.edgeSlots);
    CHECK(mesh.vertexSlotCount() == before.vertexSlots + result.splitOrigin.size());
    CHECK(mesh.hasGarbage() == !faces.empty());
    for (const FaceId f : faces) {
        CHECK(mesh.isDeleted(f));
    }
    for (std::size_t k = 0; k < result.splitOrigin.size(); ++k) {
        const VertexId copy(static_cast<Index>(before.vertexSlots + k));
        CHECK(!mesh.isDeleted(copy));
        CHECK(mesh.position(copy) == positionsBefore[result.splitOrigin[k].index()]);
    }
    // the faces keep their corners and positions
    for (const FaceId f : mesh.faces()) {
        const auto corners = mesh.faceVertices(f);
        for (int k = 0; k < 3; ++k) {
            CHECK(mesh.position(corners[k]) == input.positions[input.triangles[f.index()][k]]);
        }
    }
    // only the vertices that were isolated before are isolated now
    for (const VertexId v : mesh.vertices()) {
        CHECK(mesh.isIsolated(v) == (v.index() < before.vertexSlots && original.isIsolated(v)));
    }

    const auto reference = meshOf(sWithout(input, faces));
    CHECK(sSurface(mesh) == sSurface(reference));

    auto compacted = mesh;
    const auto maps = compacted.garbageCollect();
    checkMeshInvariants(compacted);
    CHECK(!compacted.hasGarbage());
    CHECK(compacted.vertexSlotCount() == mesh.vertexCount());
    CHECK(compacted.edgeSlotCount() == mesh.edgeCount());
    CHECK(compacted.faceSlotCount() == mesh.faceCount());
    CHECK(sSurface(compacted) == sSurface(mesh));
    CHECK(maps.face.size() == mesh.faceSlotCount());
    const auto indexed = Geom::toIndexedMesh(compacted);
    REQUIRE(indexed.has_value());
    const auto throughGarbage = Geom::toIndexedMesh(mesh);
    REQUIRE(throughGarbage.has_value());
    CHECK(throughGarbage->triangles == indexed->triangles);
    CHECK(throughGarbage->positions == indexed->positions);
    // no bowties are left, so building the faces again gives the same mesh back
    const auto rebuilt = Geom::buildMesh(*indexed);
    REQUIRE(rebuilt.has_value());
    CHECK(rebuilt->splitOrigin.empty());
    const auto again = Geom::toIndexedMesh(rebuilt->mesh);
    REQUIRE(again.has_value());
    CHECK(again->triangles == indexed->triangles);
}

}  // namespace

TEST_CASE("deleting a face of the flat sheet splits the two bowtie vertices it leaves") {
    auto mesh = meshOf(TestMeshes::flatSheet());
    // f3 = (1, 4, 5): v1 keeps f0 and v5 keeps f2 (the lower faces); f2 at v1 and f6 at v5 get copies
    const auto result = mesh.deleteFace(FaceId(3));
    CHECK(result.splitOrigin == ids<VertexId>({1, 5}));
    CHECK(sCounts(mesh) == Counts{11, 16, 7, 11, 16, 8});
    CHECK(mesh.isDeleted(FaceId(3)));
    CHECK(!mesh.isDeleted(VertexId(1)));
    CHECK(mesh.position(VertexId(9)) == Geom::Vec3(1, 0, 0));
    CHECK(mesh.position(VertexId(10)) == Geom::Vec3(2, 1, 0));
    CHECK(mesh.faceVertices(FaceId(2)) == std::array{VertexId(9), VertexId(5), VertexId(2)});
    CHECK(mesh.faceVertices(FaceId(6)) == std::array{VertexId(4), VertexId(8), VertexId(10)});
    CHECK(mesh.faceVertices(FaceId(0)) == std::array{VertexId(0), VertexId(4), VertexId(1)});
    // the bottom right triangle f2 is now a piece of its own
    CHECK(sTopology(mesh) == Topology{2, 2, 2});
    checkMeshInvariants(mesh);

    // v4 opened between its rings to 10 (was 5) and 1, so it starts at its new boundary half-edge
    CHECK(sRing(mesh, 4) == ids<VertexId>({10, 1, 0, 3, 7, 8}));
    CHECK(sFacesAround(mesh, 4) == ids<FaceId>({0, 1, 4, 7, 6}));
    CHECK(mesh.isBoundary(VertexId(4)));
    CHECK(sRing(mesh, 1) == ids<VertexId>({4, 0}));
    CHECK(sFacesAround(mesh, 1) == ids<FaceId>({0}));
    CHECK(sRing(mesh, 9) == ids<VertexId>({2, 5}));
    CHECK(sFacesAround(mesh, 9) == ids<FaceId>({2}));
    CHECK(sRing(mesh, 5) == ids<VertexId>({9, 2}));
    CHECK(sRing(mesh, 10) == ids<VertexId>({8, 4}));
    CHECK(sFacesAround(mesh, 10) == ids<FaceId>({6}));
}

TEST_CASE("deleting two neighbouring faces of the flat sheet in one batch leaves no bowtie") {
    for (const auto& batch : {ids<FaceId>({3, 2}), ids<FaceId>({2, 3}), ids<FaceId>({2, 3, 2})}) {
        auto mesh = meshOf(TestMeshes::flatSheet());
        const auto result = mesh.deleteFaces(batch);
        CHECK(result.splitOrigin.empty());
        // v2 lost its only face; e5 = 1-5, e6 = 5-2 and e7 = 2-1 lost both sides
        CHECK(sCounts(mesh) == Counts{8, 13, 6, 9, 16, 8});
        CHECK(mesh.isDeleted(VertexId(2)));
        CHECK(!mesh.halfedge(VertexId(2)).isValid());
        CHECK((mesh.edges() | std::ranges::to<std::vector>()) ==
              ids<EdgeId>({0, 1, 2, 3, 4, 8, 9, 10, 11, 12, 13, 14, 15}));
        CHECK(sTopology(mesh) == Topology{1, 1, 1});
        CHECK(sRing(mesh, 1) == ids<VertexId>({4, 0}));
        CHECK(sRing(mesh, 5) == ids<VertexId>({8, 4}));
        checkMeshInvariants(mesh);
    }
}

TEST_CASE("deleting the faces one by one gives the same surface as one batch") {
    auto batch = meshOf(TestMeshes::flatSheet());
    batch.deleteFaces(ids<FaceId>({3, 2}));
    auto single = meshOf(TestMeshes::flatSheet());
    const auto first = single.deleteFace(FaceId(3));
    REQUIRE(Geom::validate(single).has_value());
    const auto second = single.deleteFace(FaceId(2));
    // the first call made copies v9 and v10; the second deletes v9 (it held only f2) and v2
    CHECK(first.splitOrigin == ids<VertexId>({1, 5}));
    CHECK(second.splitOrigin.empty());
    CHECK(single.isDeleted(VertexId(9)));
    CHECK(single.isDeleted(VertexId(2)));
    CHECK(sSurface(single) == sSurface(batch));
    CHECK(Geom::toIndexedMesh(single)->triangles.size() == 6);
    checkMeshInvariants(single);
}

TEST_CASE("deleting faces of the tetrahedron") {
    auto mesh = meshOf(TestMeshes::unitTetrahedron());
    mesh.deleteFace(FaceId(3));
    CHECK(sCounts(mesh) == Counts{4, 6, 3, 4, 6, 4});
    CHECK(sTopology(mesh) == Topology{1, 1, 1});
    for (const VertexId v : {VertexId(1), VertexId(2), VertexId(3)}) {
        CHECK(mesh.isBoundary(v));
    }
    CHECK(!mesh.isBoundary(VertexId(0)));
    checkMeshInvariants(mesh);

    mesh.deleteFaces(ids<FaceId>({0, 1, 2}));
    CHECK(sCounts(mesh) == Counts{0, 0, 0, 4, 6, 4});
    for (Index k = 0; k < 4; ++k) {
        CHECK(mesh.isDeleted(VertexId(k)));
        CHECK(mesh.isDeleted(FaceId(k)));
    }
    for (Index e = 0; e < 6; ++e) {
        CHECK(mesh.isDeleted(EdgeId(e)));
        CHECK(mesh.isDeleted(Mesh::halfedge(EdgeId(e), 1)));
    }
    CHECK(mesh.vertices().empty());
    CHECK(mesh.halfedges().empty());
    CHECK(mesh.edges().empty());
    CHECK(mesh.faces().empty());
    CHECK(sTopology(mesh) == Topology{0, 0, 0});
    checkMeshInvariants(mesh);

    mesh.garbageCollect();
    CHECK(sCounts(mesh) == Counts{});
    CHECK(!mesh.hasGarbage());
}

TEST_CASE("deleting every face at once keeps vertices that were isolated before") {
    auto mesh = meshOf(BrokenMeshes::tetWithStrayVertex());
    REQUIRE(mesh.isIsolated(VertexId(0)));
    mesh.deleteFaces(mesh.faces() | std::ranges::to<std::vector>());
    CHECK(!mesh.isDeleted(VertexId(0)));
    CHECK(mesh.vertexCount() == 1);
    CHECK((mesh.vertices() | std::ranges::to<std::vector>()) == ids<VertexId>({0}));
    CHECK(Geom::isolatedVertexCount(mesh) == 1);
    checkMeshInvariants(mesh);
}

TEST_CASE("an interior vertex opened on two opposite sides is split") {
    auto mesh = meshOf(TestMeshes::flatSheet());
    // around v4: f0 f1 f4 f7 f6 f3; without f0 and f7 the fans {f1, f4} (kept) and {f6, f3} (copy v9) remain
    const auto result = mesh.deleteFaces(ids<FaceId>({7, 0}));
    CHECK(result.splitOrigin == ids<VertexId>({4}));
    CHECK(sCounts(mesh) == Counts{10, 14, 6, 10, 16, 8});
    CHECK(sFacesAround(mesh, 4) == ids<FaceId>({1, 4}));
    CHECK(sFacesAround(mesh, 9) == ids<FaceId>({6, 3}));
    // both start at their boundary half-edge: v4's gap is where f7 was, v9's where f0 was
    CHECK(sRing(mesh, 4) == ids<VertexId>({7, 0, 3}));
    CHECK(sRing(mesh, 9) == ids<VertexId>({1, 8, 5}));
    CHECK(mesh.position(VertexId(9)) == mesh.position(VertexId(4)));
    CHECK(sTopology(mesh) == Topology{2, 2, 2});
    checkMeshInvariants(mesh);
}

TEST_CASE("a vertex left with three fans keeps the one with the lowest face") {
    // v5 is an interior vertex of the 3 x 3 grid with the faces f0 f1 f6 f9 f8 f3 around it; without f1, f9
    // and f3 the fans {f0} (kept), {f6} and {f8} remain. f3 also leaves v1 with the fans {f0} and {f2}, and
    // v1 comes first
    auto mesh = meshOf(sGrid(3));
    REQUIRE(sFacesAround(mesh, 5) == ids<FaceId>({0, 1, 6, 9, 8, 3}));
    const auto result = mesh.deleteFaces(ids<FaceId>({1, 9, 3}));
    CHECK(result.splitOrigin == ids<VertexId>({1, 5, 5}));
    CHECK(sFacesAround(mesh, 1) == ids<FaceId>({0}));
    CHECK(sFacesAround(mesh, 16) == ids<FaceId>({2}));
    CHECK(sFacesAround(mesh, 5) == ids<FaceId>({0}));
    CHECK(sFacesAround(mesh, 17) == ids<FaceId>({6}));
    CHECK(sFacesAround(mesh, 18) == ids<FaceId>({8}));
    checkMeshInvariants(mesh);
}

TEST_CASE("deletion keeps the mesh valid for every single face and every pair of faces") {
    for (const auto& [name, input] : sInputs()) {
        CAPTURE(name);
        const auto faceCount = static_cast<Index>(input.triangles.size());
        for (Index f = 0; f < faceCount; ++f) {
            CAPTURE(f);
            sCheckDeletion(input, {FaceId(f)});
        }
        if (faceCount > 40) {
            continue;
        }
        for (Index f = 0; f < faceCount; ++f) {
            for (Index g = f + 1; g < faceCount; ++g) {
                CAPTURE(f);
                CAPTURE(g);
                sCheckDeletion(input, {FaceId(g), FaceId(f)});
            }
        }
    }
}

TEST_CASE("deletion keeps the mesh valid for random batches and sequences") {
    // std::mt19937's output is fixed by the standard, so the subsets are the same everywhere
    std::mt19937 random(7);
    for (const auto& [name, input] : sInputs()) {
        CAPTURE(name);
        const auto faceCount = static_cast<Index>(input.triangles.size());
        for (int round = 0; round < 20; ++round) {
            CAPTURE(round);
            Faces batch;
            for (Index f = 0; f < faceCount; ++f) {
                if (random() % 3 == 0) {
                    batch.emplace_back(f);
                }
            }
            sCheckDeletion(input, batch);

            // the same faces over several calls, in a shuffled order, on a mesh that keeps its garbage
            auto shuffled = batch;
            for (std::size_t k = shuffled.size(); k > 1; --k) {
                std::swap(shuffled[k - 1], shuffled[random() % k]);
            }
            auto mesh = meshOf(input);
            for (std::size_t start = 0; start < shuffled.size(); start += 2) {
                const auto end = std::min(start + 2, shuffled.size());
                mesh.deleteFaces(std::span(shuffled).subspan(start, end - start));
                REQUIRE(Geom::validate(mesh).has_value());
            }
            checkMeshInvariants(mesh);
            CHECK(sSurface(mesh) == sSurface(meshOf(sWithout(input, batch))));
        }
    }
}

TEST_CASE("repeated and already deleted faces are skipped") {
    auto mesh = meshOf(TestMeshes::flatSheet());
    mesh.deleteFace(FaceId(4));
    const auto counts = sCounts(mesh);
    const auto state = MeshTestUtil::stateOf(mesh);

    const auto second = mesh.deleteFace(FaceId(4));
    CHECK(second.splitOrigin.empty());
    CHECK(sCounts(mesh) == counts);
    CHECK(MeshTestUtil::stateOf(mesh) == state);
    checkMeshInvariants(mesh);

    // a batch holding a deleted face deletes only the others, as the batch without it does
    auto reference = mesh;
    const auto expected = reference.deleteFaces(ids<FaceId>({1, 6}));
    const auto result = mesh.deleteFaces(ids<FaceId>({6, 4, 1, 4, 6}));
    CHECK(result.splitOrigin == expected.splitOrigin);
    CHECK(MeshTestUtil::stateOf(mesh) == MeshTestUtil::stateOf(reference));
    CHECK(mesh.faceCount() == 5);
    CHECK(mesh.faceCount() == static_cast<std::size_t>(std::ranges::distance(mesh.faces())));
    CHECK(mesh.edgeCount() == static_cast<std::size_t>(std::ranges::distance(mesh.edges())));
    CHECK(mesh.vertexCount() == static_cast<std::size_t>(std::ranges::distance(mesh.vertices())));
    checkMeshInvariants(mesh);

    const auto maps = mesh.garbageCollect();
    CHECK(mesh.faceSlotCount() == 5);
    CHECK(maps.face.size() == 8);
    checkMeshInvariants(mesh);
}

TEST_CASE("deleting thousands of faces one call at a time") {
    // regression: every call used to reallocate the vertex arrays and properties to their exact new size,
    // which made one face per call quadratic. Every other face of a 40 x 40 grid goes, leaving many bowties
    const auto input = sGrid(40);
    auto mesh = meshOf(input);
    const auto numbers = mesh.addVertexProperty<Index>("numbers");
    REQUIRE(numbers.has_value());
    for (const VertexId v : mesh.vertices()) {
        mesh.property(*numbers)[v] = v.index();
    }
    const auto vertexSlots = mesh.vertexSlotCount();
    Faces deleted;
    std::vector<VertexId> splitOrigin;
    for (Index f = 0; f < input.triangles.size(); f += 2) {
        const auto result = mesh.deleteFace(FaceId(f));
        splitOrigin.insert(splitOrigin.end(), result.splitOrigin.begin(), result.splitOrigin.end());
        deleted.emplace_back(f);
        if (f % 128 == 0) {
            REQUIRE(Geom::validate(mesh).has_value());
        }
    }
    REQUIRE(deleted.size() == 1600);
    checkMeshInvariants(mesh);
    CHECK(mesh.faceCount() == 1600);
    CHECK(!splitOrigin.empty());
    CHECK(mesh.vertexSlotCount() == vertexSlots + splitOrigin.size());
    // every copy carries its original's value, also when the original was itself a copy
    const auto values = mesh.property(*numbers);
    REQUIRE(values.size() == mesh.vertexSlotCount());
    for (std::size_t k = 0; k < splitOrigin.size(); ++k) {
        CHECK(values[VertexId(static_cast<Index>(vertexSlots + k))] == values[splitOrigin[k]]);
        CHECK(mesh.position(VertexId(static_cast<Index>(vertexSlots + k))) == mesh.position(splitOrigin[k]));
    }

    auto batch = meshOf(input);
    batch.deleteFaces(deleted);
    CHECK(sSurface(mesh) == sSurface(batch));
    CHECK(sSurface(mesh) == sSurface(meshOf(sWithout(input, deleted))));
}

TEST_CASE("deleting nothing changes nothing") {
    auto mesh = meshOf(TestMeshes::flatSheet());
    const auto result = mesh.deleteFaces({});
    CHECK(result.splitOrigin.empty());
    CHECK(!mesh.hasGarbage());
    CHECK(sCounts(mesh) == Counts{9, 16, 8, 9, 16, 8});
}

TEST_CASE("a batch gives exactly the same links in any order") {
    const std::vector<std::pair<Geom::IndexedMesh, Faces>> cases{
        {TestMeshes::flatSheet(), ids<FaceId>({3, 7, 0})},
        {TestMeshes::flatSheet(), ids<FaceId>({2, 3, 6})},
        {sGrid(3), ids<FaceId>({1, 9, 3, 12, 17})},
        {sTorus(3, 4), ids<FaceId>({0, 5, 11, 14, 22, 23})},
        {TestMeshes::unitCubeSymmetric(), ids<FaceId>({0, 4, 7, 10})}};
    for (const auto& [input, batch] : cases) {
        CAPTURE(batch.size());
        auto sorted = meshOf(input);
        const auto expected = sorted.deleteFaces(batch);
        auto reversed = batch;
        std::ranges::reverse(reversed);
        auto rotated = batch;
        std::ranges::rotate(rotated, rotated.begin() + 1);
        for (const auto& order : {reversed, rotated}) {
            auto mesh = meshOf(input);
            const auto result = mesh.deleteFaces(order);
            CHECK(result.splitOrigin == expected.splitOrigin);
            CHECK(MeshTestUtil::stateOf(mesh) == MeshTestUtil::stateOf(sorted));
        }
    }
}

TEST_CASE("a moved-from mesh with garbage is an empty valid mesh") {
    auto mesh = meshOf(TestMeshes::flatSheet());
    mesh.deleteFace(FaceId(3));
    const auto counts = sCounts(mesh);
    const auto checkEmpty = [](const Mesh& source) {
        CHECK(sCounts(source) == Counts{});
        CHECK(source.halfedgeCount() == 0);
        CHECK(!source.hasGarbage());
        CHECK(Geom::validate(source).has_value());
        CHECK(Geom::eulerCharacteristic(source) == 0);
        CHECK(source.faces().empty());
    };

    Mesh moved = std::move(mesh);
    CHECK(sCounts(moved) == counts);
    CHECK(moved.hasGarbage());
    // the moved-from state is what is tested
    checkEmpty(mesh);

    Mesh assigned;
    assigned = std::move(moved);
    CHECK(sCounts(assigned) == counts);
    checkEmpty(moved);
    checkMeshInvariants(assigned);
}

TEST_CASE("a mesh with garbage moved onto itself stays a valid mesh") {
    auto mesh = meshOf(TestMeshes::flatSheet());
    mesh.deleteFace(FaceId(3));
    // through a reference, so the compiler doesn't flag the self-move; what the vectors keep is unspecified,
    // so only consistency is checked
    Mesh& alias = mesh;
    mesh = std::move(alias);
    CHECK(mesh.vertexCount() <= mesh.vertexSlotCount());
    CHECK(mesh.edgeCount() <= mesh.edgeSlotCount());
    CHECK(mesh.faceCount() <= mesh.faceSlotCount());
    CHECK(mesh.hasGarbage() == (mesh.faceCount() != mesh.faceSlotCount()));
    CHECK(Geom::validate(mesh).has_value());
    if (mesh.faceSlotCount() == 0) {
        CHECK(sCounts(mesh) == Counts{});
        CHECK(!mesh.hasGarbage());
    }
}
