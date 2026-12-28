#include "geom/repair/Repair.h"
#include "geom/core/DisjointSets.h"
#include "geom/indexed/EdgeTable.h"
#include "geom/repair/Manifold.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using IndexList = std::vector<Geom::Index>;
using TriangleList = std::vector<Geom::Triangle>;
using EdgeList = std::vector<std::array<Geom::Index, 2>>;
using FlagList = std::vector<std::uint8_t>;

constexpr Geom::Index cNone = Geom::cInvalidIndex;

struct Counts {
    std::size_t inputVertices{0};
    std::size_t inputFaces{0};
    std::size_t outputVertices{0};
    std::size_t outputFaces{0};
    std::size_t facesWithBadIndex{0};
    std::size_t facesWithNonFiniteVertex{0};
    std::size_t weldedVertices{0};
    std::size_t repeatedIndexFaces{0};
    std::size_t zeroAreaFaces{0};
    std::size_t sameDuplicateFaces{0};
    std::size_t oppositeDuplicateFaces{0};
    std::size_t components{0};
    std::size_t flippedFaces{0};
    std::size_t orientationCuts{0};
    std::size_t unreferencedVertices{0};
};

void sCheckCounts(const Geom::Repair::Report& report, const Counts& expected) {
    CHECK(report.inputVertices == expected.inputVertices);
    CHECK(report.inputFaces == expected.inputFaces);
    CHECK(report.outputVertices == expected.outputVertices);
    CHECK(report.outputFaces == expected.outputFaces);
    CHECK(report.facesWithBadIndex == expected.facesWithBadIndex);
    CHECK(report.facesWithNonFiniteVertex == expected.facesWithNonFiniteVertex);
    CHECK(report.weldedVertices == expected.weldedVertices);
    CHECK(report.repeatedIndexFaces == expected.repeatedIndexFaces);
    CHECK(report.zeroAreaFaces == expected.zeroAreaFaces);
    CHECK(report.sameDuplicateFaces == expected.sameDuplicateFaces);
    CHECK(report.oppositeDuplicateFaces == expected.oppositeDuplicateFaces);
    CHECK(report.components == expected.components);
    CHECK(report.flippedFaces == expected.flippedFaces);
    CHECK(report.orientationCuts == expected.orientationCuts);
    CHECK(report.unreferencedVertices == expected.unreferencedVertices);
}

void sCheckSameReport(const Geom::Repair::Report& actual, const Geom::Repair::Report& expected) {
    sCheckCounts(actual, {expected.inputVertices, expected.inputFaces, expected.outputVertices,
                          expected.outputFaces, expected.facesWithBadIndex, expected.facesWithNonFiniteVertex,
                          expected.weldedVertices, expected.repeatedIndexFaces, expected.zeroAreaFaces,
                          expected.sameDuplicateFaces, expected.oppositeDuplicateFaces, expected.components,
                          expected.flippedFaces, expected.orientationCuts, expected.unreferencedVertices});
    CHECK(actual.weldEpsilon == expected.weldEpsilon);
    CHECK(actual.nonManifoldEdges == expected.nonManifoldEdges);
    CHECK(actual.nonManifoldVertices == expected.nonManifoldVertices);
    REQUIRE(actual.cutSeams.size() == expected.cutSeams.size());
    for (std::size_t seam = 0; seam < actual.cutSeams.size(); ++seam) {
        CHECK(actual.cutSeams[seam].original == expected.cutSeams[seam].original);
        CHECK(actual.cutSeams[seam].copy == expected.cutSeams[seam].copy);
    }
}

// whether `copy` is `original` or one of the copies cuts made of it: seams join vertices that sit at the same
// place, and an orientation cut may give both sides of an edge copies
bool sIsSeamCopy(const Geom::IndexedMesh& mesh, const Geom::Repair::Report& report, Geom::Index original,
                 Geom::Index copy) {
    Geom::DisjointSets classes(mesh.positions.size());
    for (const auto& seam : report.cutSeams) {
        for (int end = 0; end < 2; ++end) {
            classes.unite(seam.original[end], seam.copy[end]);
        }
    }
    return classes.find(original) == classes.find(copy);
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

// the output edge of `face` between the corners that hold input vertices u and v of `inputTriangle`
std::array<Geom::Index, 2> sOutputEdge(const Geom::Repair::Result& result, std::size_t face,
                                       const Geom::Triangle& inputTriangle, Geom::Index u, Geom::Index v) {
    const auto outputCorner = [&](Geom::Index vertex) {
        auto corner =
            static_cast<std::size_t>(std::ranges::find(inputTriangle, vertex) - inputTriangle.begin());
        if (result.faceFlipped[face] != 0 && corner != 0) {
            corner = 3 - corner;
        }
        return result.mesh.triangles[face][corner];
    };
    return {outputCorner(u), outputCorner(v)};
}

// whether some seam joins the two output edges end to end, in either direction and with either side first
bool sIsRecordedSeam(const Geom::Repair::Report& report, const std::array<Geom::Index, 2>& first,
                     const std::array<Geom::Index, 2>& second) {
    const std::array<Geom::Index, 2> firstReversed{first[1], first[0]};
    const std::array<Geom::Index, 2> secondReversed{second[1], second[0]};
    return std::ranges::any_of(report.cutSeams, [&](const Geom::CutSeam& seam) {
        return (seam.original == first && seam.copy == second) ||
               (seam.original == second && seam.copy == first) ||
               (seam.original == firstReversed && seam.copy == secondReversed) ||
               (seam.original == secondReversed && seam.copy == firstReversed);
    });
}

// the input after the steps that drop faces, in output vertex indices (before any cut): output face i is
// input face faceMap[i], renumbered by vertexMap. Every edge of it with exactly two faces must still join
// them in the output, unless a recorded seam opened it
void sCheckNoUnrecordedTear(const Geom::IndexedMesh& input, const Geom::Repair::Result& result) {
    Geom::IndexedMesh deduplicated;
    deduplicated.positions.resize(result.mesh.positions.size());
    for (const Geom::Index face : result.faceMap) {
        const auto& triangle = input.triangles[face];
        deduplicated.triangles.push_back(
            {result.vertexMap[triangle[0]], result.vertexMap[triangle[1]], result.vertexMap[triangle[2]]});
    }
    const auto table = Geom::buildEdgeTable(deduplicated);
    for (std::size_t edge = 0; edge < table.edges.size(); ++edge) {
        const auto faces = table.facesOf(static_cast<Geom::Index>(edge));
        if (faces.size() != 2) {
            continue;
        }
        const auto [u, v] = table.edges[edge];
        const auto first = sOutputEdge(result, faces[0], deduplicated.triangles[faces[0]], u, v);
        const auto second = sOutputEdge(result, faces[1], deduplicated.triangles[faces[1]], u, v);
        CAPTURE(edge);
        CHECK((first == second || sIsRecordedSeam(result.report, first, second)));
    }
}

// every edge has at most two faces and is walked consistently, every seam joins vertices at the same place
// (a non-manifold seam may keep one end), each seam splits off exactly one edge: joining the seams back
// together merges exactly report.cutSeams.size() output edges into others, and no edge with two faces is
// opened without a seam
void sCheckInvariants(const Geom::IndexedMesh& input, const Geom::Repair::Result& result) {
    const auto& mesh = result.mesh;
    const auto table = Geom::buildEdgeTable(mesh);
    for (Geom::Index edge = 0; edge < table.edges.size(); ++edge) {
        const auto faces = table.facesOf(edge);
        CHECK(faces.size() <= 2);
    }
    CHECK(Geom::Repair::countNonManifoldEdges(mesh) == 0);
    CHECK(sIsConsistentlyOriented(mesh));
    Geom::DisjointSets classes(mesh.positions.size());
    for (const auto& seam : result.report.cutSeams) {
        CHECK(seam.original != seam.copy);
        for (int end = 0; end < 2; ++end) {
            REQUIRE(seam.original[end] < mesh.positions.size());
            REQUIRE(seam.copy[end] < mesh.positions.size());
            CHECK(mesh.positions[seam.original[end]] == mesh.positions[seam.copy[end]]);
            classes.unite(seam.original[end], seam.copy[end]);
        }
    }
    std::map<std::pair<std::size_t, std::size_t>, std::size_t> edgesPerJoinedEdge;
    for (const auto& [a, b] : table.edges) {
        const auto joinedA = classes.find(a);
        const auto joinedB = classes.find(b);
        ++edgesPerJoinedEdge[{std::min(joinedA, joinedB), std::max(joinedA, joinedB)}];
    }
    std::size_t splitOff = 0;
    for (const auto& [edge, count] : edgesPerJoinedEdge) {
        splitOff += count - 1;
    }
    CHECK(splitOff == result.report.cutSeams.size());
    sCheckNoUnrecordedTear(input, result);
}

// every output face is its input face, renumbered by vertexMap (or moved onto a seam copy) and with corners 1
// and 2 swapped when flipped
void sCheckMapsCompose(const Geom::IndexedMesh& input, const Geom::Repair::Result& result) {
    REQUIRE(result.vertexMap.size() == input.positions.size());
    REQUIRE(result.faceMap.size() == result.mesh.triangles.size());
    REQUIRE(result.faceFlipped.size() == result.mesh.triangles.size());
    for (std::size_t face = 0; face < result.mesh.triangles.size(); ++face) {
        CAPTURE(face);
        Geom::Triangle mapped{};
        for (int corner = 0; corner < 3; ++corner) {
            mapped[corner] = result.vertexMap[input.triangles[result.faceMap[face]][corner]];
        }
        if (result.faceFlipped[face] != 0) {
            std::swap(mapped[1], mapped[2]);
        }
        for (int corner = 0; corner < 3; ++corner) {
            const Geom::Index actual = result.mesh.triangles[face][corner];
            CHECK((actual == mapped[corner] ||
                   sIsSeamCopy(result.mesh, result.report, mapped[corner], actual)));
        }
    }
    for (std::size_t vertex = 0; vertex < input.positions.size(); ++vertex) {
        const Geom::Index output = result.vertexMap[vertex];
        if (output != cNone) {
            CAPTURE(vertex);
            CHECK((result.mesh.positions[output] - input.positions[vertex]).norm() <=
                  result.report.weldEpsilon);
        }
    }
}

Geom::Repair::Options sTolerant() {
    Geom::Repair::Options options;
    options.maxCorruptFaceRatio = 1.0;
    return options;
}

struct Case {
    std::string name{};
    Geom::IndexedMesh mesh{};
    Counts counts{};
    EdgeList nonManifoldEdges{};
    IndexList nonManifoldVertices{};
    std::vector<Geom::CutSeam> cutSeams{};
    Geom::Repair::Options options{};
};

}  // namespace

TEST_CASE("repair welds an STL-style cube soup into the 8-corner cube") {
    const auto soup = BrokenMeshes::soup(TestMeshes::unitCubeFan());
    const auto result = Geom::Repair::repair(soup);
    REQUIRE(result.has_value());
    const auto& report = result->report;
    sCheckCounts(report, {.inputVertices = 36,
                          .inputFaces = 12,
                          .outputVertices = 8,
                          .outputFaces = 12,
                          .weldedVertices = 28,
                          .components = 1});
    CHECK(report.weldEpsilon == Geom::Repair::cRelativeWeldEpsilon * std::sqrt(3.0));
    CHECK(report.nonManifoldEdges.empty());
    CHECK(report.nonManifoldVertices.empty());
    CHECK(report.cutSeams.empty());

    // corners in first-use order: cube corners 0, 3, 2, 1, 4, 5, 6, 7
    const auto corners = TestMeshes::unitCubePositions();
    CHECK(result->mesh.positions == std::vector<Geom::Vec3>{corners[0], corners[3], corners[2], corners[1],
                                                            corners[4], corners[5], corners[6], corners[7]});
    CHECK(result->mesh.triangles == TriangleList{{0, 1, 2},
                                                 {0, 2, 3},
                                                 {4, 5, 6},
                                                 {4, 6, 7},
                                                 {0, 3, 5},
                                                 {0, 5, 4},
                                                 {1, 7, 6},
                                                 {1, 6, 2},
                                                 {0, 4, 7},
                                                 {0, 7, 1},
                                                 {3, 2, 6},
                                                 {3, 6, 5}});
    CHECK(result->vertexMap == IndexList{0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7, 0, 3, 5, 0, 5, 4,
                                         1, 7, 6, 1, 6, 2, 0, 4, 7, 0, 7, 1, 3, 2, 6, 3, 6, 5});
    CHECK(result->faceMap == IndexList{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11});
    CHECK(result->faceFlipped == FlagList(12, 0));
    sCheckMapsCompose(soup, *result);
}

TEST_CASE("repair reports exactly what it found in each broken mesh") {
    Geom::Repair::Options asInFile;
    asInFile.orientation = Geom::Repair::OrientationPolicy::AsInFile;
    const std::vector<Case> cases{
        {.name = "unwelded triangle pair",
         .mesh = BrokenMeshes::unweldedTrianglePair(),
         .counts = {.inputVertices = 6,
                    .inputFaces = 2,
                    .outputVertices = 4,
                    .outputFaces = 2,
                    .weldedVertices = 2,
                    .components = 1}},
        {.name = "short edge",
         .mesh = BrokenMeshes::shortEdgeTriangle(),
         .counts = {.inputVertices = 4,
                    .inputFaces = 2,
                    .outputVertices = 3,
                    .outputFaces = 1,
                    .weldedVertices = 1,
                    .repeatedIndexFaces = 1,
                    .components = 1}},
        {.name = "collinear face",
         .mesh = BrokenMeshes::collinearFace(),
         .counts = {.inputVertices = 4,
                    .inputFaces = 2,
                    .outputVertices = 4,
                    .outputFaces = 2,
                    .zeroAreaFaces = 1,
                    .components = 1}},
        {.name = "repeated index",
         .mesh = BrokenMeshes::repeatedIndexFace(),
         .counts = {.inputVertices = 3,
                    .inputFaces = 2,
                    .outputVertices = 3,
                    .outputFaces = 1,
                    .repeatedIndexFaces = 1,
                    .components = 1}},
        {.name = "same duplicates",
         .mesh = BrokenMeshes::sameDuplicates(),
         .counts = {.inputVertices = 4,
                    .inputFaces = 3,
                    .outputVertices = 4,
                    .outputFaces = 2,
                    .sameDuplicateFaces = 1,
                    .components = 1}},
        {.name = "opposite duplicates",
         .mesh = BrokenMeshes::oppositeDuplicates(),
         .counts = {.inputVertices = 4,
                    .inputFaces = 3,
                    .outputVertices = 3,
                    .outputFaces = 1,
                    .oppositeDuplicateFaces = 2,
                    .components = 1,
                    .unreferencedVertices = 1}},
        {.name = "mixed duplicates",
         .mesh = BrokenMeshes::mixedDuplicates(),
         .counts = {.inputVertices = 4,
                    .inputFaces = 4,
                    .outputVertices = 3,
                    .outputFaces = 1,
                    .oppositeDuplicateFaces = 3,
                    .components = 1,
                    .unreferencedVertices = 1}},
        {.name = "fin",
         .mesh = BrokenMeshes::fin(),
         .counts =
             {.inputVertices = 5, .inputFaces = 3, .outputVertices = 7, .outputFaces = 3, .components = 2},
         .nonManifoldEdges = {{0, 1}},
         .cutSeams = {{{0, 1}, {4, 5}}}},
        {.name = "bowtie",
         .mesh = BrokenMeshes::bowtie(),
         .counts =
             {.inputVertices = 5, .inputFaces = 2, .outputVertices = 5, .outputFaces = 2, .components = 2},
         .nonManifoldVertices = {0}},
        {.name = "two tetrahedra sharing a vertex",
         .mesh = BrokenMeshes::twoTetsSharingVertex(),
         .counts =
             {.inputVertices = 7, .inputFaces = 8, .outputVertices = 7, .outputFaces = 8, .components = 2},
         .nonManifoldVertices = {0}},
        // first-use renumbering turns input vertex 1 into output vertex 2
        {.name = "two tetrahedra sharing an edge",
         .mesh = BrokenMeshes::twoTetsSharingEdge(),
         .counts =
             {.inputVertices = 6, .inputFaces = 8, .outputVertices = 8, .outputFaces = 8, .components = 2},
         .nonManifoldEdges = {{0, 2}},
         .cutSeams = {{{0, 2}, {4, 6}}}},
        {.name = "strip with a flipped face",
         .mesh = BrokenMeshes::stripWithFlippedFace(),
         .counts = {.inputVertices = 6,
                    .inputFaces = 4,
                    .outputVertices = 6,
                    .outputFaces = 4,
                    .components = 1,
                    .flippedFaces = 1}},
        {.name = "Moebius strip",
         .mesh = BrokenMeshes::moebiusStrip(),
         .counts = {.inputVertices = 5,
                    .inputFaces = 5,
                    .outputVertices = 7,
                    .outputFaces = 5,
                    .components = 1,
                    .flippedFaces = 2,
                    .orientationCuts = 1},
         .cutSeams = {{{3, 4}, {5, 6}}}},
        {.name = "cube with a flipped face",
         .mesh = BrokenMeshes::cubeFanWithFlippedFace(),
         .counts = {.inputVertices = 8,
                    .inputFaces = 12,
                    .outputVertices = 8,
                    .outputFaces = 12,
                    .components = 1,
                    .flippedFaces = 1}},
        {.name = "cube with a flipped face, as in file",
         .mesh = BrokenMeshes::cubeFanWithFlippedFace(),
         .counts = {.inputVertices = 8,
                    .inputFaces = 12,
                    .outputVertices = 8,
                    .outputFaces = 12,
                    .components = 1,
                    .flippedFaces = 11},
         .options = asInFile},
        {.name = "inside-out octahedron",
         .mesh = BrokenMeshes::insideOutOctahedron(),
         .counts = {.inputVertices = 6,
                    .inputFaces = 8,
                    .outputVertices = 6,
                    .outputFaces = 8,
                    .components = 1,
                    .flippedFaces = 8}},
        {.name = "inside-out octahedron with a hole",
         .mesh = BrokenMeshes::insideOutOctahedronWithHole(),
         .counts = {.inputVertices = 6,
                    .inputFaces = 7,
                    .outputVertices = 6,
                    .outputFaces = 7,
                    .components = 1,
                    .flippedFaces = 7}},
        {.name = "flat sheet",
         .mesh = TestMeshes::flatSheet(),
         .counts =
             {.inputVertices = 9, .inputFaces = 8, .outputVertices = 9, .outputFaces = 8, .components = 1}},
        {.name = "tetrahedron with a stray vertex",
         .mesh = BrokenMeshes::tetWithStrayVertex(),
         .counts = {.inputVertices = 5,
                    .inputFaces = 4,
                    .outputVertices = 4,
                    .outputFaces = 4,
                    .components = 1,
                    .unreferencedVertices = 1}},
        {.name = "NaN vertex",
         .mesh = BrokenMeshes::nanVertex(),
         .counts = {.inputVertices = 5,
                    .inputFaces = 5,
                    .outputVertices = 4,
                    .outputFaces = 4,
                    .facesWithNonFiniteVertex = 1,
                    .components = 1,
                    .unreferencedVertices = 1},
         .options = sTolerant()},
        {.name = "bad index",
         .mesh = BrokenMeshes::badIndex(),
         .counts = {.inputVertices = 4,
                    .inputFaces = 5,
                    .outputVertices = 4,
                    .outputFaces = 4,
                    .facesWithBadIndex = 1,
                    .components = 1},
         .options = sTolerant()},
    };
    for (const auto& testCase : cases) {
        CAPTURE(testCase.name);
        const auto result = Geom::Repair::repair(testCase.mesh, testCase.options);
        REQUIRE(result.has_value());
        sCheckCounts(result->report, testCase.counts);
        CHECK(Geom::Repair::countNonManifoldEdges(result->mesh) == 0);
        CHECK(result->report.nonManifoldEdges == testCase.nonManifoldEdges);
        CHECK(result->report.nonManifoldVertices == testCase.nonManifoldVertices);
        REQUIRE(result->report.cutSeams.size() == testCase.cutSeams.size());
        for (std::size_t seam = 0; seam < testCase.cutSeams.size(); ++seam) {
            CHECK(result->report.cutSeams[seam].original == testCase.cutSeams[seam].original);
            CHECK(result->report.cutSeams[seam].copy == testCase.cutSeams[seam].copy);
        }
        sCheckMapsCompose(testCase.mesh, *result);
    }
}

TEST_CASE("repair composes the maps of every step") {
    // 0 stray, 1-4 the unit tetrahedron, 5 an unwelded copy of 1, 6 NaN
    auto mesh = BrokenMeshes::tetWithStrayVertex();
    mesh.positions.push_back(mesh.positions[1]);
    mesh.positions.emplace_back(std::nan(""), 0.0, 0.0);
    mesh.triangles = {{1, 3, 2}, {0, 1, 6}, {5, 2, 4}, {1, 1, 2}, {3, 4, 1}, {2, 3, 4}, {2, 4, 1}, {1, 2, 9}};
    const auto result = Geom::Repair::repair(mesh, sTolerant());
    REQUIRE(result.has_value());
    sCheckCounts(result->report, {.inputVertices = 7,
                                  .inputFaces = 8,
                                  .outputVertices = 4,
                                  .outputFaces = 4,
                                  .facesWithBadIndex = 1,
                                  .facesWithNonFiniteVertex = 1,
                                  .weldedVertices = 1,
                                  .repeatedIndexFaces = 1,
                                  .sameDuplicateFaces = 1,
                                  .components = 1,
                                  .flippedFaces = 1,
                                  .unreferencedVertices = 2});
    CHECK(result->vertexMap == IndexList{cNone, 0, 2, 1, 3, 0, cNone});
    CHECK(result->faceMap == IndexList{0, 2, 4, 5});
    CHECK(result->faceFlipped == FlagList{0, 0, 1, 0});
    CHECK(result->mesh.triangles == TriangleList{{0, 1, 2}, {0, 2, 3}, {1, 0, 3}, {2, 1, 3}});
    sCheckMapsCompose(mesh, *result);
}

TEST_CASE("repair maps the cut seams and non-manifold edges to output indices") {
    const auto result = Geom::Repair::repair(BrokenMeshes::fin());
    REQUIRE(result.has_value());
    CHECK(result->vertexMap == IndexList{0, 1, 2, 3, 6});
    CHECK(result->mesh.triangles == TriangleList{{0, 1, 2}, {1, 0, 3}, {4, 5, 6}});
    CHECK(result->mesh.positions[4] == result->mesh.positions[0]);
    CHECK(result->mesh.positions[5] == result->mesh.positions[1]);
}

TEST_CASE("repair accepts exactly the allowed share of corrupt faces and fails one face above it") {
    auto mesh = TestMeshes::triangleStrip(100);
    mesh.triangles[10][1] = 1000;
    const auto onePercent = Geom::Repair::repair(mesh);
    REQUIRE(onePercent.has_value());
    CHECK(onePercent->report.facesWithBadIndex == 1);
    CHECK(onePercent->report.outputFaces == 99);
    CHECK(onePercent->faceMap[10] == 11);

    mesh.triangles[20][0] = 1000;
    const auto twoPercent = Geom::Repair::repair(mesh);
    REQUIRE_FALSE(twoPercent.has_value());
    CHECK(twoPercent.error().error == Geom::Repair::Error::TooManyCorruptFaces);
    CHECK(twoPercent.error().facesWithBadIndex == 2);
    CHECK(twoPercent.error().facesWithNonFiniteVertex == 0);
    CHECK(twoPercent.error().totalFaces == 100);

    mesh.triangles[20][0] = 20;
    // vertex 50 is a corner of faces 48, 49 and 50
    mesh.positions[50].x() = std::nan("");
    const auto nonFinite = Geom::Repair::repair(mesh);
    REQUIRE_FALSE(nonFinite.has_value());
    CHECK(nonFinite.error().facesWithBadIndex == 1);
    CHECK(nonFinite.error().facesWithNonFiniteVertex == 3);
}

TEST_CASE("repair with a zero ratio rejects any corrupt face, and with ratio 1 never fails") {
    Geom::Repair::Options strict;
    strict.maxCorruptFaceRatio = 0.0;
    CHECK_FALSE(Geom::Repair::repair(BrokenMeshes::badIndex(), strict).has_value());
    CHECK(Geom::Repair::repair(TestMeshes::unitCubeFan(), strict).has_value());

    Geom::IndexedMesh allCorrupt{{Geom::Vec3(0, 0, 0)}, {{0, 1, 2}, {3, 4, 5}}};
    CHECK_FALSE(Geom::Repair::repair(allCorrupt).has_value());
    const auto tolerated = Geom::Repair::repair(allCorrupt, sTolerant());
    REQUIRE(tolerated.has_value());
    CHECK(tolerated->report.facesWithBadIndex == 2);
    CHECK(tolerated->report.unreferencedVertices == 1);
    CHECK(tolerated->mesh.positions.empty());
    CHECK(tolerated->vertexMap == IndexList{cNone});
}

TEST_CASE("repair of an empty mesh succeeds with an empty result") {
    const auto result = Geom::Repair::repair({});
    REQUIRE(result.has_value());
    sCheckCounts(result->report, {});
    CHECK(result->report.weldEpsilon == 0.0);
    CHECK(result->mesh.positions.empty());
    CHECK(result->mesh.triangles.empty());
    CHECK(result->vertexMap.empty());
    CHECK(result->faceMap.empty());
}

TEST_CASE("repair takes the weld epsilon from the used vertices or from the options") {
    const auto relative = Geom::Repair::repair(BrokenMeshes::tetWithStrayVertex());
    REQUIRE(relative.has_value());
    // the unused vertex at (100, 100, 100) doesn't inflate the box
    CHECK(relative->report.weldEpsilon == Geom::Repair::cRelativeWeldEpsilon * std::sqrt(3.0));

    Geom::Repair::Options options;
    options.weldEpsilon = 0.5;
    const auto absolute = Geom::Repair::repair(TestMeshes::unitCubeFan(), options);
    REQUIRE(absolute.has_value());
    CHECK(absolute->report.weldEpsilon == 0.5);
    CHECK(absolute->report.weldedVertices == 0);

    // with epsilon 1 the corners weld into 4 representatives (0, 2, 5 and 7): 8 faces get a repeated index
    // and the other 4 form two opposite-winding pairs, so nothing is left
    options.weldEpsilon = 1.0;
    const auto collapsed = Geom::Repair::repair(TestMeshes::unitCubeFan(), options);
    REQUIRE(collapsed.has_value());
    sCheckCounts(collapsed->report, {.inputVertices = 8,
                                     .inputFaces = 12,
                                     .weldedVertices = 4,
                                     .repeatedIndexFaces = 8,
                                     .oppositeDuplicateFaces = 4,
                                     .unreferencedVertices = 4});
}

TEST_CASE("analyze returns the report repair gives and leaves the mesh alone") {
    for (const auto& mesh : {BrokenMeshes::soup(TestMeshes::unitCubeFan()), BrokenMeshes::fin(),
                             BrokenMeshes::moebiusStrip(), BrokenMeshes::mixedDuplicates()}) {
        const auto copy = mesh;
        const auto report = Geom::Repair::analyze(mesh);
        const auto result = Geom::Repair::repair(mesh);
        REQUIRE(report.has_value());
        REQUIRE(result.has_value());
        sCheckSameReport(*report, result->report);
        CHECK(mesh.positions.size() == copy.positions.size());
        CHECK(mesh.triangles == copy.triangles);
    }
    const auto failure = Geom::Repair::analyze(BrokenMeshes::badIndex());
    REQUIRE_FALSE(failure.has_value());
    CHECK(failure.error().facesWithBadIndex == 1);
    CHECK(failure.error().totalFaces == 5);
}

TEST_CASE("repair is deterministic: repeated runs give identical arrays") {
    const auto mesh = BrokenMeshes::soup(BrokenMeshes::twoTetsSharingEdge());
    const auto first = Geom::Repair::repair(mesh);
    const auto second = Geom::Repair::repair(mesh);
    REQUIRE(first.has_value());
    REQUIRE(second.has_value());
    CHECK(first->mesh.positions == second->mesh.positions);
    CHECK(first->mesh.triangles == second->mesh.triangles);
    CHECK(first->vertexMap == second->vertexMap);
    sCheckSameReport(first->report, second->report);
    // the expected arrays are spelled out, so the same test under Node checks that native and web agree
    CHECK(
        first->mesh.triangles ==
        TriangleList{{0, 1, 2}, {0, 2, 3}, {0, 3, 1}, {2, 1, 3}, {4, 5, 6}, {4, 6, 7}, {4, 7, 5}, {6, 5, 7}});
    CHECK(first->report.cutSeams.size() == 1);
}

TEST_CASE("repair keeps its invariants on every broken mesh") {
    for (const auto& [name, mesh] : BrokenMeshes::all()) {
        CAPTURE(name);
        for (const auto policy :
             {Geom::Repair::OrientationPolicy::Outward, Geom::Repair::OrientationPolicy::AsInFile}) {
            auto options = sTolerant();
            options.orientation = policy;
            const auto result = Geom::Repair::repair(mesh, options);
            REQUIRE(result.has_value());
            sCheckInvariants(mesh, *result);
            sCheckMapsCompose(mesh, *result);
        }
    }
}

TEST_CASE("repair welds the unwelded pair the same way with an unused far vertex") {
    const auto withOutlier = Geom::Repair::repair(BrokenMeshes::unweldedPairWithFarVertex());
    auto mesh = BrokenMeshes::unweldedPairWithFarVertex();
    mesh.positions.pop_back();
    const auto without = Geom::Repair::repair(mesh);
    REQUIRE(withOutlier.has_value());
    REQUIRE(without.has_value());
    CHECK(without->report.weldedVertices == 2);
    CHECK(withOutlier->report.weldedVertices == 2);
    CHECK(withOutlier->report.unreferencedVertices == 1);
    CHECK(withOutlier->report.weldEpsilon == without->report.weldEpsilon);
    CHECK(withOutlier->mesh.triangles == without->mesh.triangles);
    CHECK(withOutlier->mesh.positions == without->mesh.positions);
}

TEST_CASE("repair clamps the corrupt-face ratio and compares it without rounding loss") {
    auto mesh = TestMeshes::triangleStrip(100);
    mesh.triangles[0][0] = 1000;
    Geom::Repair::Options options;
    for (const double ratio : {-0.5, std::numeric_limits<double>::quiet_NaN()}) {
        CAPTURE(ratio);
        options.maxCorruptFaceRatio = ratio;
        CHECK_FALSE(Geom::Repair::repair(mesh, options).has_value());
        CHECK(Geom::Repair::repair(TestMeshes::unitCubeFan(), options).has_value());
    }
    options.maxCorruptFaceRatio = 7.0;
    CHECK(Geom::Repair::repair(mesh, options).has_value());

    // 0.29 x 100 is 28.999999999999996 in double
    options.maxCorruptFaceRatio = 0.29;
    for (Geom::Index face = 1; face < 29; ++face) {
        mesh.triangles[face][0] = 1000;
    }
    const auto twentyNine = Geom::Repair::repair(mesh, options);
    REQUIRE(twentyNine.has_value());
    CHECK(twentyNine->report.facesWithBadIndex == 29);
    mesh.triangles[29][0] = 1000;
    const auto thirty = Geom::Repair::repair(mesh, options);
    REQUIRE_FALSE(thirty.has_value());
    CHECK(thirty.error().facesWithBadIndex == 30);
}

TEST_CASE("repair reports weld epsilon 0 when the grid would be too fine for int64 cells") {
    // the unit cube is 2^70 cells of 2^-70 wide, beyond the 2^62 limit, so weld() merges exactly
    Geom::Repair::Options options;
    options.weldEpsilon = 0x1p-70;
    const auto tiny = Geom::Repair::repair(BrokenMeshes::soup(TestMeshes::unitCubeFan()), options);
    REQUIRE(tiny.has_value());
    CHECK(tiny->report.weldEpsilon == 0.0);
    CHECK(tiny->report.weldedVertices == 28);

    // the relative epsilon of a box that overflows to infinity is infinite too, and the grid is skipped
    const double huge = std::numeric_limits<double>::max();
    const Geom::IndexedMesh wide{{Geom::Vec3(-huge, 0, 0), Geom::Vec3(huge, 0, 0), Geom::Vec3(0, 1, 0)},
                                 {{0, 1, 2}}};
    const auto overflowing = Geom::Repair::repair(wide);
    REQUIRE(overflowing.has_value());
    CHECK(overflowing->report.weldEpsilon == 0.0);
    CHECK(overflowing->report.weldedVertices == 0);
    CHECK(overflowing->mesh.positions == wide.positions);
}

TEST_CASE("repair reports a negative weld epsilon as 0, the exact merging it gets") {
    Geom::Repair::Options options;
    options.weldEpsilon = -1.0;
    const auto result = Geom::Repair::repair(BrokenMeshes::soup(TestMeshes::unitCubeFan()), options);
    REQUIRE(result.has_value());
    CHECK(result->report.weldEpsilon == 0.0);
    CHECK(result->report.weldedVertices == 28);
}

TEST_CASE("repair gives the same arrays natively and under Node across weld boundaries and a flip") {
    // an STL-style inside-out octahedron; one corner copy sits exactly epsilon away (welds), another one ulp
    // further (doesn't, leaving a crack), and the whole piece still gets flipped outward
    auto mesh = BrokenMeshes::soup(BrokenMeshes::insideOutOctahedron());
    const double eps = BrokenMeshes::cWeldEpsilon;
    mesh.positions[3].x() = 1.0 + eps;
    mesh.positions[6].x() = std::nextafter(1.0 + eps, 2.0);
    Geom::Repair::Options options;
    options.weldEpsilon = eps;
    const auto result = Geom::Repair::repair(mesh, options);
    REQUIRE(result.has_value());
    sCheckCounts(result->report, {.inputVertices = 24,
                                  .inputFaces = 8,
                                  .outputVertices = 7,
                                  .outputFaces = 8,
                                  .weldedVertices = 17,
                                  .components = 1,
                                  .flippedFaces = 8});
    CHECK(result->report.weldEpsilon == eps);
    CHECK(result->mesh.positions == std::vector<Geom::Vec3>{Geom::Vec3(1, 0, 0), Geom::Vec3(0, 1, 0),
                                                            Geom::Vec3(0, 0, 1), Geom::Vec3(0, 0, -1),
                                                            Geom::Vec3(std::nextafter(1.0 + eps, 2.0), 0, 0),
                                                            Geom::Vec3(0, -1, 0), Geom::Vec3(-1, 0, 0)});
    CHECK(
        result->mesh.triangles ==
        TriangleList{{0, 1, 2}, {0, 3, 1}, {4, 2, 5}, {0, 5, 3}, {6, 2, 1}, {6, 1, 3}, {6, 5, 2}, {6, 3, 5}});
    CHECK(result->vertexMap ==
          IndexList{0, 2, 1, 0, 1, 3, 4, 5, 2, 0, 3, 5, 6, 1, 2, 6, 3, 1, 6, 2, 5, 6, 5, 3});
    CHECK(result->faceFlipped == FlagList(8, 1));
    CHECK(result->report.cutSeams.empty());
}
