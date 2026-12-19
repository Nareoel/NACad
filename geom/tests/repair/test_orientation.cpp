#include "geom/repair/Orientation.h"
#include "geom/indexed/EdgeTable.h"
#include "geom/repair/CorruptFaces.h"
#include "geom/repair/FaceCleanup.h"
#include "geom/repair/Manifold.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <utility>
#include <vector>

namespace {

using FlagList = std::vector<std::uint8_t>;
using TriangleList = std::vector<Geom::Triangle>;

constexpr double cRatio = 0.1;

Geom::Repair::OrientResult sOrient(Geom::IndexedMesh mesh, Geom::Repair::OrientationPolicy policy =
                                                               Geom::Repair::OrientationPolicy::Outward) {
    return Geom::Repair::orient(std::move(mesh), policy, cRatio);
}

// no directed edge is used twice, so every edge with two faces is walked in opposite directions
bool sIsConsistentlyOriented(const Geom::IndexedMesh& mesh) {
    std::set<std::pair<Geom::Index, Geom::Index>> directed;
    for (const auto& triangle : mesh.triangles) {
        for (int corner = 0; corner < 3; ++corner) {
            if (!directed.insert({triangle[corner], triangle[(corner + 1) % 3]}).second) {
                return false;
            }
        }
    }
    return true;
}

std::size_t sBoundaryEdges(const Geom::IndexedMesh& mesh) {
    const auto table = Geom::buildEdgeTable(mesh);
    std::size_t count = 0;
    for (Geom::Index edge = 0; edge < table.edges.size(); ++edge) {
        count += table.facesOf(edge).size() == 1 ? 1 : 0;
    }
    return count;
}

// the steps repair() runs before orient(), so that orient() gets the input it expects
Geom::IndexedMesh sPrepare(Geom::IndexedMesh mesh) {
    auto clean = Geom::Repair::dropCorruptFaces(std::move(mesh)).mesh;
    clean = Geom::Repair::removeDegenerateFaces(std::move(clean)).mesh;
    clean = Geom::Repair::removeDuplicateFaces(std::move(clean)).mesh;
    return Geom::Repair::cutNonManifoldEdges(std::move(clean)).mesh;
}

double sVolume(const Geom::IndexedMesh& mesh) {
    double volume = 0.0;
    for (const auto& triangle : mesh.triangles) {
        volume +=
            mesh.positions[triangle[0]].dot(mesh.positions[triangle[1]].cross(mesh.positions[triangle[2]]));
    }
    return volume / 6.0;
}

}  // namespace

TEST_CASE("orient flips the one face of a strip that is wound against its neighbours") {
    const auto result = sOrient(BrokenMeshes::stripWithFlippedFace());
    CHECK(result.faceFlipped == FlagList{0, 0, 1, 0});
    CHECK(result.flippedFaces == 1);
    CHECK(result.components == 1);
    CHECK(result.orientationCuts == 0);
    CHECK(result.mesh.triangles == TestMeshes::triangleStrip(4).triangles);
}

TEST_CASE("orient fixes a cube with one flipped face outward, flipping only that face") {
    const auto result = sOrient(BrokenMeshes::cubeFanWithFlippedFace());
    FlagList expected(12, 0);
    expected[0] = 1;
    CHECK(result.faceFlipped == expected);
    CHECK(result.flippedFaces == 1);
    CHECK(result.mesh.triangles == TestMeshes::unitCubeFan().triangles);
    CHECK(sVolume(result.mesh) == doctest::Approx(1.0).epsilon(1e-12));
}

TEST_CASE("orient AsInFile follows the first face, even when that turns a cube inside out") {
    const auto result =
        sOrient(BrokenMeshes::cubeFanWithFlippedFace(), Geom::Repair::OrientationPolicy::AsInFile);
    FlagList expected(12, 1);
    expected[0] = 0;
    CHECK(result.faceFlipped == expected);
    CHECK(result.flippedFaces == 11);
    CHECK(sIsConsistentlyOriented(result.mesh));
    CHECK(sVolume(result.mesh) == doctest::Approx(-1.0).epsilon(1e-12));
}

TEST_CASE("orient turns inside-out closed and holed meshes outward") {
    for (const auto& mesh :
         {BrokenMeshes::insideOutOctahedron(), BrokenMeshes::insideOutOctahedronWithHole()}) {
        const auto faceCount = mesh.triangles.size();
        CAPTURE(faceCount);
        CHECK(sVolume(mesh) < 0.0);
        const auto result = sOrient(mesh);
        CHECK(result.faceFlipped == FlagList(faceCount, 1));
        CHECK(result.flippedFaces == faceCount);
        CHECK(result.components == 1);
        // each face is a tetrahedron of volume 1/6 with the centre
        CHECK(sVolume(result.mesh) == doctest::Approx(static_cast<double>(faceCount) / 6.0).epsilon(1e-12));

        const auto asInFile = sOrient(mesh, Geom::Repair::OrientationPolicy::AsInFile);
        CHECK(asInFile.flippedFaces == 0);
        CHECK(asInFile.mesh.triangles == mesh.triangles);
    }
}

TEST_CASE("orient compares the signed volume with the ratio of the bounding-box volume") {
    // an inside-out unit cube has volume -1 and box volume 1
    auto cube = TestMeshes::unitCubeFan();
    for (auto& triangle : cube.triangles) {
        std::swap(triangle[1], triangle[2]);
    }
    CHECK(Geom::Repair::orient(cube, Geom::Repair::OrientationPolicy::Outward, 0.99).flippedFaces == 12);
    CHECK(Geom::Repair::orient(cube, Geom::Repair::OrientationPolicy::Outward, 1.01).flippedFaces == 0);
}

TEST_CASE("orient keeps the winding of a flat sheet, whichever way it faces") {
    const auto sheet = TestMeshes::flatSheet();
    const auto result = sOrient(sheet);
    CHECK(result.flippedFaces == 0);
    CHECK(result.components == 1);
    CHECK(result.mesh.triangles == sheet.triangles);
}

TEST_CASE("orient cuts a Moebius strip once and makes it orientable") {
    const auto mesh = BrokenMeshes::moebiusStrip();
    for (const auto policy :
         {Geom::Repair::OrientationPolicy::Outward, Geom::Repair::OrientationPolicy::AsInFile}) {
        const auto result = sOrient(mesh, policy);
        CHECK(result.orientationCuts == 1);
        REQUIRE(result.cutSeams.size() == 1);
        CHECK(result.cutSeams[0].original == std::array<Geom::Index, 2>{3, 4});
        CHECK(result.cutSeams[0].copy == std::array<Geom::Index, 2>{5, 6});
        CHECK(result.components == 1);
        CHECK(result.faceFlipped == FlagList{0, 1, 0, 0, 1});
        // around vertex 3 the fan of faces 1 and 2 keeps it, around vertex 4 face 2 does
        CHECK(result.mesh.triangles == TriangleList{{0, 1, 2}, {1, 3, 2}, {2, 3, 4}, {5, 6, 0}, {6, 1, 0}});
        REQUIRE(result.mesh.positions.size() == 7);
        CHECK(result.mesh.positions[5] == mesh.positions[3]);
        CHECK(result.mesh.positions[6] == mesh.positions[4]);
        CHECK(sBoundaryEdges(result.mesh) == sBoundaryEdges(mesh) + 2);
        CHECK(sIsConsistentlyOriented(result.mesh));
        CHECK(Geom::Repair::findNonManifoldVertices(result.mesh).empty());
    }
}

TEST_CASE("orient opens only the contradicting edges of a wide Moebius strip") {
    // regression: cutting each contradicting edge with a flood opened an extra, unrecorded edge
    const auto mesh = BrokenMeshes::wideMoebiusStrip();
    const auto result = sOrient(mesh, Geom::Repair::OrientationPolicy::AsInFile);
    CHECK(result.orientationCuts == 2);
    CHECK(result.cutSeams.size() == 2);
    CHECK(sBoundaryEdges(result.mesh) == sBoundaryEdges(mesh) + 2 * result.cutSeams.size());
    // the cut runs across the strip through all three rows: one copy per row
    CHECK(result.mesh.positions.size() == mesh.positions.size() + 3);
    CHECK(sIsConsistentlyOriented(result.mesh));
    CHECK(Geom::Repair::findNonManifoldVertices(result.mesh).empty());
    for (const auto& seam : result.cutSeams) {
        for (int end = 0; end < 2; ++end) {
            CHECK(result.mesh.positions[seam.original[end]] == result.mesh.positions[seam.copy[end]]);
        }
    }
}

TEST_CASE("orient opens two boundary edges per recorded seam on every broken mesh") {
    for (const auto& [name, mesh] : BrokenMeshes::all()) {
        CAPTURE(name);
        const auto prepared = sPrepare(mesh);
        // orient() expects at most two faces per edge, which cutNonManifoldEdges guarantees
        REQUIRE(Geom::Repair::countNonManifoldEdges(prepared) == 0);
        for (const auto policy :
             {Geom::Repair::OrientationPolicy::Outward, Geom::Repair::OrientationPolicy::AsInFile}) {
            const auto result = sOrient(prepared, policy);
            CHECK(result.orientationCuts == result.cutSeams.size());
            CHECK(sBoundaryEdges(result.mesh) == sBoundaryEdges(prepared) + 2 * result.cutSeams.size());
            CHECK(sIsConsistentlyOriented(result.mesh));
        }
    }
}

TEST_CASE("orient counts separate pieces and leaves consistent ones alone") {
    const auto tets = BrokenMeshes::twoTetsSharingVertex();
    const auto result = sOrient(tets);
    CHECK(result.components == 2);
    CHECK(result.flippedFaces == 0);
    CHECK(result.mesh.triangles == tets.triangles);

    const auto fin = Geom::Repair::cutNonManifoldEdges(BrokenMeshes::fin()).mesh;
    CHECK(sOrient(fin).components == 2);

    const auto empty = sOrient({});
    CHECK(empty.components == 0);
    CHECK(empty.faceFlipped.empty());
    CHECK(empty.mesh.triangles.empty());
}
