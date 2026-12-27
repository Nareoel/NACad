#include "geom/mesh/MeshBuild.h"
#include "geom/indexed/EdgeTable.h"
#include "geom/mesh/MeshTopology.h"
#include "geom/mesh/MeshValidate.h"
#include "geom/repair/Repair.h"
#include "mesh/MeshTestUtil.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using Geom::EdgeId;
using Geom::FaceId;
using Geom::HalfedgeId;
using Geom::Mesh;
using Geom::VertexId;
using IndexList = std::vector<Geom::Index>;
using VertexList = std::vector<VertexId>;

constexpr Geom::Index cNone = Geom::cInvalidIndex;

std::string sValidation(const Mesh& mesh) {
    const auto result = Geom::validate(mesh);
    return result ? "valid" : Geom::describe(result.error());
}

Geom::MeshBuild sBuild(Geom::IndexedMesh input) {
    auto result = Geom::buildMesh(std::move(input));
    REQUIRE(result.has_value());
    CHECK(sValidation(result->mesh) == "valid");
    return std::move(*result);
}

Mesh sMesh(const Geom::IndexedMesh& input) { return sBuild(input).mesh; }

struct Counts {
    std::size_t vertices{0};
    std::size_t edges{0};
    std::size_t faces{0};
    std::size_t halfedges{0};
    bool operator==(const Counts&) const = default;
};

Counts sCounts(const Mesh& mesh) {
    return {mesh.vertexCount(), mesh.edgeCount(), mesh.faceCount(), mesh.halfedgeCount()};
}

std::size_t sBoundaryHalfedges(const Mesh& mesh) {
    std::size_t count = 0;
    for (Geom::Index h = 0; h < mesh.halfedgeCount(); ++h) {
        count += mesh.isBoundary(HalfedgeId(h)) ? 1 : 0;
    }
    return count;
}

void sCheckSameMesh(const Geom::IndexedMesh& actual, const Geom::IndexedMesh& expected) {
    CHECK(actual.positions == expected.positions);
    CHECK(actual.triangles == expected.triangles);
}

Geom::BuildError sError(Geom::IndexedMesh input) {
    const auto result = Geom::buildMesh(std::move(input));
    REQUIRE(!result.has_value());
    return result.error();
}

void sCheckError(const Geom::IndexedMesh& input, Geom::BuildErrorKind kind, Geom::Index face,
                 Geom::Index otherFace) {
    const auto error = sError(input);
    CHECK(error.kind == kind);
    CHECK(error.face == face);
    CHECK(error.otherFace == otherFace);
}

// three triangles in a ring, each touching the next one at a corner: vertices 0, 2 and 4 are bowties
Geom::IndexedMesh sTriangleRing() {
    return {BrokenMeshes::momentCurvePoints(6), {{0, 1, 2}, {2, 3, 4}, {4, 5, 0}}};
}

}  // namespace

TEST_CASE("buildMesh turns closed tetrahedra and cubes into closed meshes") {
    for (const auto& [name, input, counts] : std::vector<std::tuple<std::string, Geom::IndexedMesh, Counts>>{
             {"unit tetrahedron", TestMeshes::unitTetrahedron(), {4, 6, 4, 12}},
             {"regular tetrahedron", TestMeshes::regularTetrahedron(), {4, 6, 4, 12}},
             {"cube fan", TestMeshes::unitCubeFan(), {8, 18, 12, 36}},
             {"symmetric cube", TestMeshes::unitCubeSymmetric(), {8, 18, 12, 36}}}) {
        CAPTURE(name);
        const auto build = sBuild(input);
        CHECK(build.splitOrigin.empty());
        CHECK(sCounts(build.mesh) == counts);
        CHECK(sBoundaryHalfedges(build.mesh) == 0);
        CHECK(Geom::eulerCharacteristic(build.mesh) == 2);
        CHECK(Geom::boundaryLoopCount(build.mesh) == 0);
        for (Geom::Index v = 0; v < build.mesh.vertexCount(); ++v) {
            CHECK(!build.mesh.isBoundary(VertexId(v)));
        }
    }
}

TEST_CASE("buildMesh gives a single triangle a boundary loop that runs against the face") {
    const auto mesh = sMesh(TestMeshes::triangleStrip(1));
    CHECK(sCounts(mesh) == Counts{3, 3, 1, 6});
    CHECK(sBoundaryHalfedges(mesh) == 3);
    CHECK(Geom::boundaryLoopCount(mesh) == 1);
    CHECK(mesh.faceVertices(FaceId(0)) == std::array{VertexId(0), VertexId(1), VertexId(2)});
    HalfedgeId h = mesh.halfedge(FaceId(0));
    for (int step = 0; step < 3; ++step, h = mesh.next(h)) {
        CHECK(mesh.isBoundary(Mesh::opposite(h)));
        CHECK(mesh.isBoundary(Mesh::edge(h)));
        CHECK(mesh.next(Mesh::opposite(h)) == Mesh::opposite(mesh.prev(h)));
    }
}

TEST_CASE("buildMesh gives a triangle strip one boundary loop around all its vertices") {
    for (const Geom::Index faces : {2U, 3U, 7U}) {
        CAPTURE(faces);
        const auto mesh = sMesh(TestMeshes::triangleStrip(faces));
        CHECK(sCounts(mesh) == Counts{faces + 2, 2 * faces + 1, faces, 4 * faces + 2});
        CHECK(sBoundaryHalfedges(mesh) == faces + 2);
        CHECK(Geom::boundaryLoopCount(mesh) == 1);
        CHECK(Geom::eulerCharacteristic(mesh) == 1);
    }
}

TEST_CASE("buildMesh of the flat sheet has an interior centre and boundary half-edges on the rim") {
    const auto mesh = sMesh(TestMeshes::flatSheet());
    CHECK(sCounts(mesh) == Counts{9, 16, 8, 32});
    CHECK(sBoundaryHalfedges(mesh) == 8);
    CHECK(Geom::boundaryLoopCount(mesh) == 1);
    CHECK(Geom::eulerCharacteristic(mesh) == 1);
    for (Geom::Index v = 0; v < 9; ++v) {
        CAPTURE(v);
        CHECK(mesh.isBoundary(VertexId(v)) == (v != 4));
        CHECK(mesh.isBoundary(mesh.halfedge(VertexId(v))) == (v != 4));
        CHECK(mesh.from(mesh.halfedge(VertexId(v))) == VertexId(v));
    }
    // the interior centre keeps the half-edge of its first corner: corner 1 of face (0, 4, 1) runs 4 -> 1
    // along edge 1, whose first face is face 0, so it is half-edge 2 * 1
    CHECK(mesh.halfedge(VertexId(4)) == HalfedgeId(2));
    CHECK(mesh.to(HalfedgeId(2)) == VertexId(1));
    // the boundary loop visits the 8 rim vertices once each
    std::vector<VertexId> rim;
    const HalfedgeId start = mesh.halfedge(VertexId(0));
    HalfedgeId h = start;
    do {
        rim.push_back(mesh.from(h));
        h = mesh.next(h);
    } while (h != start && rim.size() < 20);
    CHECK(rim == VertexList{VertexId(0), VertexId(1), VertexId(2), VertexId(5), VertexId(8), VertexId(7),
                            VertexId(6), VertexId(3)});
}

TEST_CASE("buildMesh spells out the half-edges of a two-triangle strip") {
    // faces (0, 1, 2) and (2, 1, 3); edges 0-1, 1-2, 0-2, 1-3, 2-3; the shared edge 1-2 is e1
    const auto mesh = sMesh(TestMeshes::triangleStrip(2));
    REQUIRE(mesh.halfedgeCount() == 10);
    IndexList to;
    IndexList next;
    IndexList prev;
    IndexList face;
    for (Geom::Index h = 0; h < 10; ++h) {
        to.push_back(mesh.to(HalfedgeId(h)).index());
        next.push_back(mesh.next(HalfedgeId(h)).index());
        prev.push_back(mesh.prev(HalfedgeId(h)).index());
        face.push_back(mesh.face(HalfedgeId(h)).index());
    }
    CHECK(to == IndexList{1, 0, 2, 1, 0, 2, 3, 1, 2, 3});
    CHECK(next == IndexList{2, 5, 4, 6, 0, 9, 8, 1, 3, 7});
    CHECK(prev == IndexList{4, 7, 0, 8, 2, 1, 3, 9, 6, 5});
    CHECK(face == IndexList{0, cNone, 0, 1, 0, cNone, 1, cNone, 1, cNone});
    CHECK(mesh.halfedge(VertexId(0)) == HalfedgeId(5));
    CHECK(mesh.halfedge(VertexId(1)) == HalfedgeId(1));
    CHECK(mesh.halfedge(VertexId(2)) == HalfedgeId(9));
    CHECK(mesh.halfedge(VertexId(3)) == HalfedgeId(7));
    CHECK(mesh.halfedge(FaceId(0)) == HalfedgeId(0));
    CHECK(mesh.halfedge(FaceId(1)) == HalfedgeId(3));
    CHECK(!mesh.isBoundary(EdgeId(1)));
    CHECK(mesh.isBoundary(EdgeId(0)));
}

TEST_CASE("buildMesh numbers mesh edges like buildEdgeTable") {
    for (const auto& input :
         {TestMeshes::unitCubeFan(), TestMeshes::flatSheet(), TestMeshes::triangleStrip(5)}) {
        const auto table = Geom::buildEdgeTable(input);
        const auto mesh = sMesh(input);
        REQUIRE(mesh.edgeCount() == table.edges.size());
        for (Geom::Index e = 0; e < mesh.edgeCount(); ++e) {
            const HalfedgeId h = Mesh::halfedge(EdgeId(e), 0);
            const Geom::Index from = mesh.from(h).index();
            const Geom::Index to = mesh.to(h).index();
            CHECK(std::array{std::min(from, to), std::max(from, to)} == table.edges[e]);
            // half-edge 2 e lies in the edge's first face
            CHECK(mesh.face(h).index() == table.facesOf(e)[0]);
        }
    }
}

TEST_CASE("buildMesh keeps separate pieces apart") {
    SUBCASE("two disjoint tetrahedra") {
        auto input = TestMeshes::unitTetrahedron();
        for (const auto& triangle : TestMeshes::unitTetrahedron().triangles) {
            input.triangles.push_back({triangle[0] + 4, triangle[1] + 4, triangle[2] + 4});
        }
        const auto tet = TestMeshes::unitTetrahedron();
        for (const auto& position : tet.positions) {
            input.positions.push_back(position + Geom::Vec3(5, 0, 0));
        }
        const auto mesh = sMesh(input);
        CHECK(Geom::eulerCharacteristic(mesh) == 4);
        CHECK(Geom::componentCount(mesh) == 2);
        CHECK(Geom::boundaryLoopCount(mesh) == 0);
    }
    SUBCASE("a tetrahedron and a separate triangle") {
        auto input = TestMeshes::unitTetrahedron();
        input.positions.insert(input.positions.end(),
                               {Geom::Vec3(5, 0, 0), Geom::Vec3(6, 0, 0), Geom::Vec3(5, 1, 0)});
        input.triangles.push_back({4, 5, 6});
        const auto mesh = sMesh(input);
        CHECK(Geom::eulerCharacteristic(mesh) == 3);
        CHECK(Geom::componentCount(mesh) == 2);
        CHECK(Geom::boundaryLoopCount(mesh) == 1);
    }
}

TEST_CASE("buildMesh accepts empty meshes and isolated vertices") {
    SUBCASE("empty") {
        const auto mesh = sMesh({});
        CHECK(sCounts(mesh) == Counts{});
        CHECK(Geom::eulerCharacteristic(mesh) == 0);
        CHECK(Geom::componentCount(mesh) == 0);
        CHECK(Geom::isolatedVertexCount(mesh) == 0);
    }
    SUBCASE("points only") {
        const auto mesh = sMesh(BrokenMeshes::pointsOnX({0.0, 1.0, 2.0}));
        CHECK(sCounts(mesh) == Counts{3, 0, 0, 0});
        CHECK(Geom::eulerCharacteristic(mesh) == 0);
        CHECK(Geom::componentCount(mesh) == 0);
        CHECK(Geom::isolatedVertexCount(mesh) == 3);
        CHECK(mesh.isIsolated(VertexId(1)));
        CHECK(!mesh.isBoundary(VertexId(1)));
        CHECK(!mesh.halfedge(VertexId(1)).isValid());
    }
    SUBCASE("a cube with an orphan vertex") {
        auto input = TestMeshes::unitCubeFan();
        input.positions.emplace_back(9, 9, 9);
        const auto mesh = sMesh(input);
        CHECK(Geom::eulerCharacteristic(mesh) == 2);
        CHECK(Geom::componentCount(mesh) == 1);
        CHECK(Geom::isolatedVertexCount(mesh) == 1);
        CHECK(mesh.isIsolated(VertexId(8)));
    }
}

TEST_CASE("buildMesh splits a bowtie with two open fans") {
    const auto build = sBuild(BrokenMeshes::bowtie());
    const auto& mesh = build.mesh;
    CHECK(sCounts(mesh) == Counts{6, 6, 2, 12});
    CHECK(build.splitOrigin == VertexList{VertexId(0)});
    CHECK(mesh.faceVertices(FaceId(0)) == std::array{VertexId(0), VertexId(1), VertexId(2)});
    CHECK(mesh.faceVertices(FaceId(1)) == std::array{VertexId(5), VertexId(3), VertexId(4)});
    CHECK(mesh.position(VertexId(5)) == mesh.position(VertexId(0)));
    CHECK(Geom::componentCount(mesh) == 2);
    CHECK(Geom::boundaryLoopCount(mesh) == 2);
    CHECK(Geom::eulerCharacteristic(mesh) == 2);
}

TEST_CASE("buildMesh splits two closed tetrahedra sharing a vertex") {
    const auto build = sBuild(BrokenMeshes::twoTetsSharingVertex());
    CHECK(build.mesh.vertexCount() == 8);
    CHECK(build.splitOrigin == VertexList{VertexId(0)});
    CHECK(build.mesh.position(VertexId(7)) == build.mesh.position(VertexId(0)));
    CHECK(Geom::eulerCharacteristic(build.mesh) == 4);
    CHECK(Geom::componentCount(build.mesh) == 2);
    CHECK(Geom::boundaryLoopCount(build.mesh) == 0);
}

TEST_CASE("buildMesh splits a closed fan from open fans at the same vertex") {
    // the unit tetrahedron (closed around vertex 0) plus triangles touching only its vertex 0
    auto input = TestMeshes::unitTetrahedron();
    input.positions.insert(input.positions.end(), {Geom::Vec3(-1, 0, 0), Geom::Vec3(-1, -1, 0),
                                                   Geom::Vec3(0, -1, -1), Geom::Vec3(0, -2, -1)});
    SUBCASE("one closed and one open fan") {
        input.triangles.push_back({0, 4, 5});
        const auto build = sBuild(input);
        CHECK(build.splitOrigin == VertexList{VertexId(0)});
        CHECK(build.mesh.faceVertices(FaceId(4)) == std::array{VertexId(8), VertexId(4), VertexId(5)});
        CHECK(Geom::componentCount(build.mesh) == 2);
        CHECK(Geom::boundaryLoopCount(build.mesh) == 1);
        CHECK(Geom::eulerCharacteristic(build.mesh) == 3);
        CHECK(Geom::isolatedVertexCount(build.mesh) == 2);  // 6 and 7 are unused here
    }
    SUBCASE("one closed and two open fans") {
        input.triangles.push_back({0, 4, 5});
        input.triangles.push_back({0, 6, 7});
        const auto build = sBuild(input);
        CHECK(build.splitOrigin == VertexList{VertexId(0), VertexId(0)});
        CHECK(build.mesh.faceVertices(FaceId(4)) == std::array{VertexId(8), VertexId(4), VertexId(5)});
        CHECK(build.mesh.faceVertices(FaceId(5)) == std::array{VertexId(9), VertexId(6), VertexId(7)});
        CHECK(Geom::componentCount(build.mesh) == 3);
        CHECK(Geom::boundaryLoopCount(build.mesh) == 2);
        CHECK(Geom::eulerCharacteristic(build.mesh) == 4);
    }
}

TEST_CASE("a default-constructed Mesh is empty and valid") {
    static_assert(std::is_default_constructible_v<Mesh>);
    static_assert(std::is_default_constructible_v<Geom::MeshBuild>);
    const Mesh mesh;
    CHECK(sCounts(mesh) == Counts{0, 0, 0, 0});
    CHECK(sValidation(mesh) == "valid");
    CHECK(Geom::eulerCharacteristic(mesh) == 0);
}

TEST_CASE("Mesh positions can be written, and a copied Mesh is independent") {
    auto mesh = sMesh(TestMeshes::unitTetrahedron());
    const Mesh copy = mesh;
    mesh.position(VertexId(1)) = Geom::Vec3(5, 6, 7);
    mesh.positions()[2] = Geom::Vec3(-1, -2, -3);
    CHECK(mesh.position(VertexId(1)) == Geom::Vec3(5, 6, 7));
    CHECK(std::as_const(mesh).positions()[2] == Geom::Vec3(-1, -2, -3));
    CHECK(copy.position(VertexId(1)) == Geom::Vec3(1, 0, 0));
    CHECK(copy.position(VertexId(2)) == Geom::Vec3(0, 1, 0));
    CHECK(sValidation(mesh) == "valid");  // positions don't affect the links
}

TEST_CASE("buildMesh gives every further fan around a vertex its own copy, in corner order") {
    SUBCASE("three triangles around vertex 0") {
        const Geom::IndexedMesh input{BrokenMeshes::momentCurvePoints(7), {{0, 1, 2}, {3, 0, 4}, {0, 5, 6}}};
        const auto build = sBuild(input);
        CHECK(build.splitOrigin == VertexList{VertexId(0), VertexId(0)});
        CHECK(build.mesh.faceVertices(FaceId(1)) == std::array{VertexId(3), VertexId(7), VertexId(4)});
        CHECK(build.mesh.faceVertices(FaceId(2)) == std::array{VertexId(8), VertexId(5), VertexId(6)});
        for (const Geom::Index copy : {7U, 8U}) {
            CHECK(build.mesh.position(VertexId(copy)) == input.positions[0]);
        }
        CHECK(Geom::componentCount(build.mesh) == 3);
    }
    SUBCASE("a ring of triangles touching at corners") {
        const auto input = sTriangleRing();
        const auto build = sBuild(input);
        CHECK(build.splitOrigin == VertexList{VertexId(2), VertexId(4), VertexId(0)});
        const auto output = Geom::toIndexedMesh(build.mesh);
        REQUIRE(output.has_value());
        CHECK(output->triangles == std::vector<Geom::Triangle>{{0, 1, 2}, {6, 3, 4}, {7, 5, 8}});
        auto positions = input.positions;
        positions.insert(positions.end(), {input.positions[2], input.positions[4], input.positions[0]});
        CHECK(output->positions == positions);
    }
}

TEST_CASE("buildMesh rejects input that breaks repair()'s guarantees, naming the faces") {
    using Kind = Geom::BuildErrorKind;
    sCheckError(BrokenMeshes::badIndex(), Kind::InvalidIndex, 4, cNone);
    sCheckError(BrokenMeshes::repeatedIndexFace(), Kind::RepeatedIndex, 1, cNone);
    sCheckError(BrokenMeshes::fin(), Kind::NonManifoldEdge, 2, 0);
    sCheckError(BrokenMeshes::twoTetsSharingEdge(), Kind::NonManifoldEdge, 4, 0);
    sCheckError(BrokenMeshes::stripWithFlippedFace(), Kind::InconsistentOrientation, 2, 1);
    sCheckError(BrokenMeshes::sameDuplicates(), Kind::InconsistentOrientation, 1, 0);
    // face problems come before edge problems, the first offending face wins, and within one face a bad
    // index wins over a repeated one
    auto both = BrokenMeshes::fin();
    both.triangles.push_back({0, 0, 1});
    both.triangles.push_back({0, 1, 99});
    sCheckError(both, Kind::RepeatedIndex, 3, cNone);
    sCheckError({BrokenMeshes::unitSquarePositions(), {{0, 1, 2}, {9, 9, 1}}}, Kind::InvalidIndex, 1, cNone);
}

TEST_CASE("buildMesh accepts non-finite positions") {
    SUBCASE("nanVertex without its face: an isolated NaN vertex") {
        auto input = BrokenMeshes::nanVertex();
        input.triangles.pop_back();
        const auto mesh = sMesh(input);
        CHECK(Geom::isolatedVertexCount(mesh) == 1);
        CHECK(std::isnan(mesh.position(VertexId(4)).x()));
    }
    SUBCASE("a NaN corner of a tetrahedron") {
        auto input = TestMeshes::unitTetrahedron();
        input.positions[3].x() = std::numeric_limits<double>::infinity();
        input.positions[2].y() = std::numeric_limits<double>::quiet_NaN();
        const auto mesh = sMesh(input);
        CHECK(Geom::eulerCharacteristic(mesh) == 2);
    }
}

TEST_CASE("buildMesh accepts every mesh repair() produced, splitting exactly the reported bowties") {
    Geom::Repair::Options options;
    options.maxCorruptFaceRatio = 1.0;
    for (const auto& [name, input] : BrokenMeshes::all()) {
        CAPTURE(name);
        const auto repaired = Geom::Repair::repair(input, options);
        REQUIRE(repaired.has_value());
        const auto build = sBuild(repaired->mesh);
        IndexList split;
        for (const VertexId origin : build.splitOrigin) {
            split.push_back(origin.index());
        }
        std::ranges::sort(split);
        const auto [first, last] = std::ranges::unique(split);
        split.erase(first, last);
        CHECK(split == repaired->report.nonManifoldVertices);
        CHECK(build.mesh.vertexCount() == repaired->mesh.positions.size() + build.splitOrigin.size());
        for (std::size_t k = 0; k < build.splitOrigin.size(); ++k) {
            const auto copy = static_cast<Geom::Index>(repaired->mesh.positions.size() + k);
            CHECK(build.mesh.position(VertexId(copy)) == build.mesh.position(build.splitOrigin[k]));
        }
    }
}

TEST_CASE("buildMesh gives the same mesh for a moved-in and a copied-in input") {
    for (const auto& input : {TestMeshes::unitCubeFan(), sTriangleRing(), BrokenMeshes::bowtie()}) {
        const auto copied = Geom::buildMesh(input);
        auto movable = input;
        const auto moved = Geom::buildMesh(std::move(movable));
        REQUIRE(copied.has_value());
        REQUIRE(moved.has_value());
        CHECK(MeshTestUtil::stateOf(moved->mesh) == MeshTestUtil::stateOf(copied->mesh));
        CHECK(moved->splitOrigin == copied->splitOrigin);
    }
    // the ring's bowtie copies are appended to the moved positions at the positions of their originals
    const auto ring = sBuild(sTriangleRing());
    REQUIRE(ring.splitOrigin.size() == 3);
    for (std::size_t k = 0; k < ring.splitOrigin.size(); ++k) {
        CHECK(ring.mesh.position(VertexId(static_cast<Geom::Index>(6 + k))) ==
              sTriangleRing().positions[ring.splitOrigin[k].index()]);
    }
}

TEST_CASE("toIndexedMesh gives back the input of buildMesh") {
    for (const auto& input :
         {TestMeshes::unitTetrahedron(), TestMeshes::regularTetrahedron(), TestMeshes::unitCubeFan(),
          TestMeshes::unitCubeSymmetric(), TestMeshes::triangleStrip(1), TestMeshes::triangleStrip(6),
          TestMeshes::flatSheet(), Geom::IndexedMesh{}}) {
        const auto output = Geom::toIndexedMesh(sMesh(input));
        REQUIRE(output.has_value());
        sCheckSameMesh(*output, input);
    }
}

TEST_CASE("toIndexedMesh puts the copies of a bowtie vertex at the end") {
    const auto input = BrokenMeshes::bowtie();
    const auto output = Geom::toIndexedMesh(sMesh(input));
    REQUIRE(output.has_value());
    auto expected = input;
    expected.positions.push_back(input.positions[0]);
    expected.triangles[1] = {5, 3, 4};
    sCheckSameMesh(*output, expected);
}
