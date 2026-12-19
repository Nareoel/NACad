#include "geom/repair/Manifold.h"
#include "geom/core/DisjointSets.h"
#include "geom/indexed/EdgeTable.h"
#include "geom/repair/FaceCleanup.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <utility>
#include <vector>

namespace {

using IndexList = std::vector<Geom::Index>;
using TriangleList = std::vector<Geom::Triangle>;
using EdgeList = std::vector<std::array<Geom::Index, 2>>;

// how many edges have 1, 2, 3, ... faces; index 0 unused
std::vector<std::size_t> sEdgeHistogram(const Geom::IndexedMesh& mesh) {
    std::vector<std::size_t> histogram(1, 0);
    const auto table = Geom::buildEdgeTable(mesh);
    for (Geom::Index edge = 0; edge < table.edges.size(); ++edge) {
        const auto faces = table.facesOf(edge);
        histogram.resize(std::max(histogram.size(), faces.size() + 1), 0);
        ++histogram[faces.size()];
    }
    return histogram;
}

std::size_t sMaxFacesPerEdge(const Geom::IndexedMesh& mesh) {
    std::size_t most = 0;
    const auto table = Geom::buildEdgeTable(mesh);
    for (Geom::Index edge = 0; edge < table.edges.size(); ++edge) {
        const auto faces = table.facesOf(edge);
        most = std::max(most, faces.size());
    }
    return most;
}

// a seam may keep one end (when splitting it would tear an edge with two faces), but never both
void sCheckCopiesSitOnOriginals(const Geom::IndexedMesh& mesh, const std::vector<Geom::CutSeam>& seams) {
    for (const auto& seam : seams) {
        CHECK(seam.copy != seam.original);
        for (int end = 0; end < 2; ++end) {
            REQUIRE(seam.copy[end] < mesh.positions.size());
            REQUIRE(seam.original[end] < mesh.positions.size());
            CHECK(mesh.positions[seam.copy[end]] == mesh.positions[seam.original[end]]);
        }
    }
}

// how many edges merge into others when the ends of every seam are joined again
std::size_t sEdgesSplitOff(const Geom::IndexedMesh& mesh, const std::vector<Geom::CutSeam>& seams) {
    Geom::DisjointSets classes(mesh.positions.size());
    for (const auto& seam : seams) {
        for (int end = 0; end < 2; ++end) {
            classes.unite(seam.original[end], seam.copy[end]);
        }
    }
    std::map<std::pair<std::size_t, std::size_t>, std::size_t> edgesPerJoinedEdge;
    for (const auto& [a, b] : Geom::buildEdgeTable(mesh).edges) {
        const auto joinedA = classes.find(a);
        const auto joinedB = classes.find(b);
        ++edgesPerJoinedEdge[{std::min(joinedA, joinedB), std::max(joinedA, joinedB)}];
    }
    std::size_t splitOff = 0;
    for (const auto& [edge, count] : edgesPerJoinedEdge) {
        splitOff += count - 1;
    }
    return splitOff;
}

// the edges with exactly two faces in `before` whose faces (same indices) no longer share an edge in `after`
std::size_t sTornTwoFaceEdges(const Geom::IndexedMesh& before, const Geom::IndexedMesh& after) {
    const auto table = Geom::buildEdgeTable(before);
    std::size_t torn = 0;
    for (Geom::Index edge = 0; edge < table.edges.size(); ++edge) {
        const auto faces = table.facesOf(edge);
        if (faces.size() != 2) {
            continue;
        }
        const auto& first = after.triangles[faces[0]];
        const auto& second = after.triangles[faces[1]];
        const auto shared = std::ranges::count_if(first, [&second](Geom::Index vertex) {
            return std::ranges::find(second, vertex) != second.end();
        });
        torn += shared < 2 ? 1 : 0;
    }
    return torn;
}

}  // namespace

TEST_CASE("cutNonManifoldEdges gives the lone face of a fin its own copy of the edge") {
    const auto result = Geom::Repair::cutNonManifoldEdges(BrokenMeshes::fin());
    CHECK(result.nonManifoldEdges == EdgeList{{0, 1}});
    REQUIRE(result.cutSeams.size() == 1);
    CHECK(result.cutSeams[0].original == std::array<Geom::Index, 2>{0, 1});
    CHECK(result.cutSeams[0].copy == std::array<Geom::Index, 2>{5, 6});
    CHECK(result.mesh.triangles == TriangleList{{0, 1, 2}, {1, 0, 3}, {5, 6, 4}});
    CHECK(result.mesh.positions.size() == 7);
    sCheckCopiesSitOnOriginals(result.mesh, result.cutSeams);
    CHECK(sMaxFacesPerEdge(result.mesh) == 2);
    CHECK(Geom::Repair::findNonManifoldVertices(result.mesh).empty());
}

TEST_CASE("cutNonManifoldEdges spreads the copies through the whole sheet around the cut edge") {
    const auto result = Geom::Repair::cutNonManifoldEdges(BrokenMeshes::twoTetsSharingEdge());
    CHECK(result.nonManifoldEdges == EdgeList{{0, 1}});
    REQUIRE(result.cutSeams.size() == 1);
    CHECK(result.cutSeams[0].copy == std::array<Geom::Index, 2>{6, 7});
    const auto tet = TestMeshes::unitTetrahedron();
    CHECK(result.mesh.triangles == TriangleList{tet.triangles[0],
                                                tet.triangles[1],
                                                tet.triangles[2],
                                                tet.triangles[3],
                                                {6, 4, 7},
                                                {6, 7, 5},
                                                {6, 5, 4},
                                                {7, 4, 5}});
    sCheckCopiesSitOnOriginals(result.mesh, result.cutSeams);
    // two closed tetrahedra: every edge has exactly two faces, and no vertex is shared any more
    const auto table = Geom::buildEdgeTable(result.mesh);
    CHECK(table.edges.size() == 12);
    for (Geom::Index edge = 0; edge < table.edges.size(); ++edge) {
        const auto faces = table.facesOf(edge);
        CHECK(faces.size() == 2);
    }
    CHECK(Geom::Repair::findNonManifoldVertices(result.mesh).empty());
}

TEST_CASE("cutNonManifoldEdges cuts faces that all run the same way along the edge down to two") {
    // the cut stops once the edge has two faces; orient() then makes the remaining two agree
    const auto result = Geom::Repair::cutNonManifoldEdges(BrokenMeshes::sameDirectionFin());
    REQUIRE(result.cutSeams.size() == 1);
    CHECK(result.cutSeams[0].original == std::array<Geom::Index, 2>{0, 1});
    CHECK(result.cutSeams[0].copy == std::array<Geom::Index, 2>{5, 6});
    CHECK(result.mesh.triangles == TriangleList{{0, 1, 2}, {5, 6, 3}, {0, 1, 4}});
    CHECK(sMaxFacesPerEdge(result.mesh) == 2);
}

TEST_CASE("cutNonManifoldEdges leaves a manifold mesh unchanged") {
    for (const auto& mesh : {TestMeshes::unitCubeFan(), BrokenMeshes::bowtie(), Geom::IndexedMesh{}}) {
        const auto result = Geom::Repair::cutNonManifoldEdges(mesh);
        CHECK(result.nonManifoldEdges.empty());
        CHECK(result.cutSeams.empty());
        CHECK(result.mesh.positions == mesh.positions);
        CHECK(result.mesh.triangles == mesh.triangles);
    }
}

TEST_CASE("findNonManifoldVertices finds bowties and the shared corner of two tetrahedra") {
    CHECK(Geom::Repair::findNonManifoldVertices(BrokenMeshes::bowtie()) == IndexList{0});
    CHECK(Geom::Repair::findNonManifoldVertices(BrokenMeshes::twoTetsSharingVertex()) == IndexList{0});
}

TEST_CASE("findNonManifoldVertices lists both ends of an edge with more than two faces") {
    CHECK(Geom::Repair::findNonManifoldVertices(BrokenMeshes::fin()) == IndexList{0, 1});
    CHECK(Geom::Repair::findNonManifoldVertices(BrokenMeshes::twoTetsSharingEdge()) == IndexList{0, 1});
}

TEST_CASE("findNonManifoldVertices accepts manifold meshes, boundaries and isolated vertices") {
    auto cube = TestMeshes::unitCubeFan();
    cube.positions.emplace_back(5.0, 5.0, 5.0);
    CHECK(Geom::Repair::findNonManifoldVertices(cube).empty());
    CHECK(Geom::Repair::findNonManifoldVertices(TestMeshes::flatSheet()).empty());
    CHECK(Geom::Repair::findNonManifoldVertices(TestMeshes::triangleStrip(6)).empty());
    CHECK(Geom::Repair::findNonManifoldVertices(Geom::IndexedMesh{}).empty());
}

TEST_CASE("cutNonManifoldEdges keeps sheets whole when their faces are listed interleaved") {
    // regression: faces paired in face order tore each cone apart (10 one-face edges instead of 6)
    const auto interleaved = Geom::Repair::cutNonManifoldEdges(BrokenMeshes::interleavedCones());
    const auto sheetOrder = Geom::Repair::cutNonManifoldEdges(BrokenMeshes::conesInSheetOrder());
    for (const auto* result : {&interleaved, &sheetOrder}) {
        CHECK(result->nonManifoldEdges == EdgeList{{0, 1}});
        REQUIRE(result->cutSeams.size() == 1);
        CHECK(result->cutSeams[0].original == std::array<Geom::Index, 2>{0, 1});
        CHECK(result->cutSeams[0].copy == std::array<Geom::Index, 2>{6, 7});
        CHECK(sEdgeHistogram(result->mesh) == std::vector<std::size_t>{0, 6, 6});
        sCheckCopiesSitOnOriginals(result->mesh, result->cutSeams);
        CHECK(Geom::Repair::findNonManifoldVertices(result->mesh).empty());
    }
    // cone A (faces 0, 2, 3) keeps vertices 0 and 1, cone B (faces 1, 4, 5) moves onto 6 and 7 as a whole
    CHECK(interleaved.mesh.triangles ==
          TriangleList{{0, 1, 2}, {6, 5, 7}, {0, 2, 3}, {0, 3, 1}, {6, 7, 4}, {6, 4, 5}});
}

TEST_CASE("cutNonManifoldEdges splits a sheet with three faces of the edge by its fans around one end") {
    // the fans around vertex 0 are {0, 3, 2} and {1}: face 1 gets a copy of vertex 0. Vertex 1 stays shared,
    // since face 1 is joined to face 0 around it (through face 4), so the seam has one end only
    const auto mesh = BrokenMeshes::sheetWithThreeFacesOnEdge();
    const auto result = Geom::Repair::cutNonManifoldEdges(mesh);
    CHECK(result.nonManifoldEdges == EdgeList{{0, 1}});
    REQUIRE(result.cutSeams.size() == 1);
    CHECK(result.cutSeams[0].original == std::array<Geom::Index, 2>{0, 1});
    CHECK(result.cutSeams[0].copy == std::array<Geom::Index, 2>{5, 1});
    CHECK(result.mesh.triangles == TriangleList{{0, 1, 2}, {1, 5, 3}, {0, 1, 4}, {0, 2, 4}, {1, 2, 3}});
    sCheckCopiesSitOnOriginals(result.mesh, result.cutSeams);
    CHECK(sMaxFacesPerEdge(result.mesh) == 2);
    CHECK(sTornTwoFaceEdges(mesh, result.mesh) == 0);
    CHECK(Geom::Repair::findNonManifoldVertices(result.mesh).empty());
}

TEST_CASE("cutNonManifoldEdges recomputes the sheets after every cut, so no sheet is torn") {
    // regression: the units of edge 1-3 were computed before the cut of edge 0-1 joined two of its sheets
    const auto mesh = BrokenMeshes::edgesSharingAFace();
    const auto result = Geom::Repair::cutNonManifoldEdges(mesh);
    CHECK(result.nonManifoldEdges == EdgeList{{0, 1}, {1, 3}});
    CHECK(sTornTwoFaceEdges(mesh, result.mesh) == 0);
    CHECK(result.mesh.triangles ==
          TriangleList{{5, 2, 1}, {0, 1, 5}, {6, 7, 3}, {1, 3, 2}, {4, 0, 1}, {3, 4, 1}});
    // face 2 moves off both edges: the seam of 1-3 has the moved face on its `original` side, as face 2 is
    // the lowest face of that edge
    REQUIRE(result.cutSeams.size() == 2);
    CHECK(result.cutSeams[0].original == std::array<Geom::Index, 2>{0, 1});
    CHECK(result.cutSeams[0].copy == std::array<Geom::Index, 2>{6, 7});
    CHECK(result.cutSeams[1].original == std::array<Geom::Index, 2>{7, 3});
    CHECK(result.cutSeams[1].copy == std::array<Geom::Index, 2>{1, 3});
    sCheckCopiesSitOnOriginals(result.mesh, result.cutSeams);
    CHECK(sMaxFacesPerEdge(result.mesh) == 2);
}

TEST_CASE("cutNonManifoldEdges leaves at most two faces per edge and tears no edge on every broken mesh") {
    for (const auto& [name, mesh] : BrokenMeshes::all()) {
        CAPTURE(name);
        if (!Geom::hasValidIndices(mesh)) {
            continue;
        }
        auto clean = Geom::Repair::removeDegenerateFaces(mesh).mesh;
        clean = Geom::Repair::removeDuplicateFaces(std::move(clean)).mesh;
        const auto result = Geom::Repair::cutNonManifoldEdges(clean);
        CHECK(Geom::Repair::countNonManifoldEdges(result.mesh) == 0);
        CHECK(sMaxFacesPerEdge(result.mesh) <= 2);
        CHECK(sTornTwoFaceEdges(clean, result.mesh) == 0);
        sCheckCopiesSitOnOriginals(result.mesh, result.cutSeams);
        CHECK(sEdgesSplitOff(result.mesh, result.cutSeams) == result.cutSeams.size());
        CHECK(result.mesh.triangles.size() == clean.triangles.size());
    }
}

TEST_CASE("cutNonManifoldEdges handles a fin on a high-valence cone apex") {
    // regression: splitting the apex used to take time quadratic in its valence
    constexpr Geom::Index cValence = 5000;
    const auto mesh = BrokenMeshes::coneWithFin(cValence);
    const auto result = Geom::Repair::cutNonManifoldEdges(mesh);
    CHECK(result.nonManifoldEdges == EdgeList{{0, 1}});
    REQUIRE(result.cutSeams.size() == 1);
    // the two fin faces pair up and keep the edge; the whole cone moves onto the copies
    const Geom::Index apexCopy = cValence + 3;
    CHECK(result.cutSeams[0].copy == std::array<Geom::Index, 2>{apexCopy, cValence + 4});
    CHECK(result.mesh.triangles[0] == mesh.triangles[0]);
    CHECK(result.mesh.triangles[1] == mesh.triangles[1]);
    for (std::size_t face = 2; face < result.mesh.triangles.size(); ++face) {
        CHECK(result.mesh.triangles[face][0] == apexCopy);
    }
    CHECK(sMaxFacesPerEdge(result.mesh) == 2);
}

TEST_CASE("countNonManifoldEdges counts the edges with more than two faces") {
    CHECK(Geom::Repair::countNonManifoldEdges(BrokenMeshes::fin()) == 1);
    CHECK(Geom::Repair::countNonManifoldEdges(BrokenMeshes::edgesSharingAFace()) == 2);
    CHECK(Geom::Repair::countNonManifoldEdges(TestMeshes::unitCubeFan()) == 0);
    CHECK(Geom::Repair::countNonManifoldEdges(Geom::IndexedMesh{}) == 0);
}
