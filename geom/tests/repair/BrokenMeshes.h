#pragma once

#include <cmath>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"
#include "TestMeshes.h"

// meshes with the defects repair() handles; positions are dyadic where a test compares distances exactly
namespace BrokenMeshes {

// a power of two, so the weld distances below are exact in double
constexpr double cWeldEpsilon = 0x1p-10;

inline Geom::IndexedMesh points(std::vector<Geom::Vec3> positions) { return {std::move(positions), {}}; }

inline Geom::IndexedMesh pointsOnX(std::initializer_list<double> xs) {
    Geom::IndexedMesh mesh;
    for (const double x : xs) {
        mesh.positions.emplace_back(x, 0.0, 0.0);
    }
    return mesh;
}

// every triangle gets its own three corners, as in STL
inline Geom::IndexedMesh soup(const Geom::IndexedMesh& mesh) {
    Geom::IndexedMesh result;
    for (const auto& triangle : mesh.triangles) {
        const auto first = static_cast<Geom::Index>(result.positions.size());
        for (const auto index : triangle) {
            result.positions.push_back(mesh.positions[index]);
        }
        result.triangles.push_back({first, first + 1, first + 2});
    }
    return result;
}

// two triangles sharing the edge (1, 0, 0)-(0, 1, 0), each with its own copies of its corners
inline Geom::IndexedMesh unweldedTrianglePair() {
    return {{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0, 1, 0), Geom::Vec3(1, 0, 0),
             Geom::Vec3(1, 1, 0), Geom::Vec3(0, 1, 0)},
            {{0, 1, 2}, {3, 4, 5}}};
}

// with the origin as the bounding-box minimum, the last two points fall into neighbouring weld cells although
// they are only 2^-11 apart
inline Geom::IndexedMesh cellBoundaryPair() { return pointsOnX({0.0, 1.0 - 0x1p-12, 1.0 + 0x1p-12}); }

// the same across a cell corner: neighbouring cells on all three axes, 2^-11 sqrt(3) < cWeldEpsilon apart
inline Geom::IndexedMesh cornerCellPair() {
    return points(
        {Geom::Vec3::Zero(), Geom::Vec3::Constant(1.0 - 0x1p-12), Geom::Vec3::Constant(1.0 + 0x1p-12)});
}

// 0, 0.75 and 1.5 cWeldEpsilon: neighbours are within epsilon, the ends are not
inline Geom::IndexedMesh chain() { return pointsOnX({0.0, 0.75 * cWeldEpsilon, 1.5 * cWeldEpsilon}); }

// the second face has an edge of 2^-24, shorter than both cWeldEpsilon and the relative default epsilon
inline Geom::IndexedMesh shortEdgeTriangle() {
    return {{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0, 1, 0), Geom::Vec3(1, 0x1p-24, 0)},
            {{0, 1, 2}, {1, 3, 2}}};
}

// a zero-area cap (0, 1, 2) on the long edge of a real face
inline Geom::IndexedMesh collinearFace() {
    return {{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(2, 0, 0), Geom::Vec3(1, 1, 0)},
            {{0, 1, 2}, {0, 2, 3}}};
}

inline Geom::IndexedMesh repeatedIndexFace() {
    return {{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0, 1, 0)}, {{0, 1, 2}, {1, 1, 2}}};
}

inline std::vector<Geom::Vec3> unitSquarePositions() {
    return {Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0, 1, 0), Geom::Vec3(1, 1, 0)};
}

inline Geom::IndexedMesh sameDuplicates() {
    return {unitSquarePositions(), {{0, 1, 2}, {1, 2, 0}, {1, 3, 2}}};
}

// a zero-thickness wall (0, 1, 2) / (0, 2, 1) next to a real face
inline Geom::IndexedMesh oppositeDuplicates() {
    return {unitSquarePositions(), {{0, 1, 2}, {0, 2, 1}, {1, 3, 2}}};
}

inline Geom::IndexedMesh mixedDuplicates() {
    return {unitSquarePositions(), {{0, 1, 2}, {1, 2, 0}, {0, 2, 1}, {1, 3, 2}}};
}

// three faces on the edge 0-1
inline Geom::IndexedMesh fin() {
    return {{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0.5, 1, 0), Geom::Vec3(0.5, -1, 0),
             Geom::Vec3(0.5, 0, 1)},
            {{0, 1, 2}, {1, 0, 3}, {0, 1, 4}}};
}

// two triangles touching only at vertex 0
inline Geom::IndexedMesh bowtie() {
    return {{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0, 1, 0), Geom::Vec3(-1, 0, 0),
             Geom::Vec3(0, -1, 0)},
            {{0, 1, 2}, {0, 3, 4}}};
}

// the unit tetrahedron and its point reflection, both wound outward, sharing vertex 0
inline Geom::IndexedMesh twoTetsSharingVertex() {
    auto mesh = TestMeshes::unitTetrahedron();
    mesh.positions.insert(mesh.positions.end(),
                          {Geom::Vec3(-1, 0, 0), Geom::Vec3(0, -1, 0), Geom::Vec3(0, 0, -1)});
    mesh.triangles.insert(mesh.triangles.end(), {{0, 4, 5}, {0, 6, 4}, {0, 5, 6}, {4, 6, 5}});
    return mesh;
}

// the unit tetrahedron and its copy turned 180 degrees about the x axis, sharing the edge 0-1 (4 faces on it)
inline Geom::IndexedMesh twoTetsSharingEdge() {
    auto mesh = TestMeshes::unitTetrahedron();
    mesh.positions.insert(mesh.positions.end(), {Geom::Vec3(0, -1, 0), Geom::Vec3(0, 0, -1)});
    mesh.triangles.insert(mesh.triangles.end(), {{0, 4, 1}, {0, 1, 5}, {0, 5, 4}, {1, 4, 5}});
    return mesh;
}

// face 2 is wound against its neighbours
inline Geom::IndexedMesh stripWithFlippedFace() {
    auto mesh = TestMeshes::triangleStrip(4);
    mesh.triangles[2] = {2, 4, 3};
    return mesh;
}

// faces (i, i + 1, i + 2) mod 5 over a flat regular pentagon: the smallest triangulated Moebius strip
inline Geom::IndexedMesh moebiusStrip() {
    Geom::IndexedMesh mesh;
    for (Geom::Index i = 0; i < 5; ++i) {
        const double angle = 2.0 * std::numbers::pi * i / 5.0;
        mesh.positions.emplace_back(std::cos(angle), std::sin(angle), 0.0);
        mesh.triangles.push_back({i, (i + 1) % 5, (i + 2) % 5});
    }
    return mesh;
}

inline Geom::IndexedMesh cubeFanWithFlippedFace() {
    auto mesh = TestMeshes::unitCubeFan();
    std::swap(mesh.triangles[0][1], mesh.triangles[0][2]);
    return mesh;
}

// corners +x, -x, +y, -y, +z, -z; every face wound inward
inline Geom::IndexedMesh insideOutOctahedron() {
    return {{Geom::Vec3(1, 0, 0), Geom::Vec3(-1, 0, 0), Geom::Vec3(0, 1, 0), Geom::Vec3(0, -1, 0),
             Geom::Vec3(0, 0, 1), Geom::Vec3(0, 0, -1)},
            {{0, 4, 2}, {0, 2, 5}, {0, 3, 4}, {0, 5, 3}, {1, 2, 4}, {1, 5, 2}, {1, 4, 3}, {1, 3, 5}}};
}

inline Geom::IndexedMesh insideOutOctahedronWithHole() {
    auto mesh = insideOutOctahedron();
    mesh.triangles.pop_back();
    return mesh;
}

// the unit tetrahedron behind an unused far-away vertex 0
inline Geom::IndexedMesh tetWithStrayVertex() {
    auto tet = TestMeshes::unitTetrahedron();
    Geom::IndexedMesh mesh{{Geom::Vec3(100, 100, 100)}, {}};
    mesh.positions.insert(mesh.positions.end(), tet.positions.begin(), tet.positions.end());
    for (auto triangle : tet.triangles) {
        for (auto& index : triangle) {
            ++index;
        }
        mesh.triangles.push_back(triangle);
    }
    return mesh;
}

// the unit tetrahedron plus a face on a NaN vertex
inline Geom::IndexedMesh nanVertex() {
    auto mesh = TestMeshes::unitTetrahedron();
    mesh.positions.emplace_back(std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0);
    mesh.triangles.push_back({1, 2, 4});
    return mesh;
}

// the unit tetrahedron plus a face with an out-of-range index
inline Geom::IndexedMesh badIndex() {
    auto mesh = TestMeshes::unitTetrahedron();
    mesh.triangles.push_back({0, 1, 7});
    return mesh;
}

// the unwelded triangle pair with a 1e-9 gap at the shared corner (0, 1, 0), plus an unused vertex so far
// out that a grid over all vertices would be too fine for int64 cells
inline Geom::IndexedMesh unweldedPairWithFarVertex() {
    return {{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0, 1, 0), Geom::Vec3(1, 0, 0),
             Geom::Vec3(1, 1, 0), Geom::Vec3(0, 1 + 1e-9, 0), Geom::Vec3(1e14, 0, 0)},
            {{0, 1, 2}, {3, 4, 5}}};
}

// two three-face cones around vertex 0 that share the edge 0-1 (4 faces on it): cone A = faces 0, 2, 3 and
// cone B = faces 4, 5, 1, listed interleaved so that pairing faces in face order would mix the cones
inline Geom::IndexedMesh interleavedCones() {
    return {{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0.5, 1, 0.2), Geom::Vec3(0.5, 0.5, 1),
             Geom::Vec3(0.5, -1, 0.2), Geom::Vec3(0.5, -0.5, -1)},
            {{0, 1, 2}, {0, 5, 1}, {0, 2, 3}, {0, 3, 1}, {0, 1, 4}, {0, 4, 5}}};
}

// the same faces in cone order: A1 A2 A3 B1 B2 B3
inline Geom::IndexedMesh conesInSheetOrder() {
    auto mesh = interleavedCones();
    mesh.triangles = {{0, 1, 2}, {0, 2, 3}, {0, 3, 1}, {0, 1, 4}, {0, 4, 5}, {0, 5, 1}};
    return mesh;
}

// a Moebius strip 3 vertex rows wide and 12 columns long (48 faces); vertex row * 12 + column, and the last
// column joins the first one with the rows swapped
inline Geom::IndexedMesh wideMoebiusStrip() {
    constexpr Geom::Index cColumns = 12;
    Geom::IndexedMesh mesh;
    for (Geom::Index row = 0; row < 3; ++row) {
        for (Geom::Index column = 0; column < cColumns; ++column) {
            const double angle = 2.0 * std::numbers::pi * column / cColumns;
            const double offset = (static_cast<double>(row) - 1.0) * 0.3;
            const double radius = 1.0 + offset * std::cos(angle / 2.0);
            mesh.positions.emplace_back(radius * std::cos(angle), radius * std::sin(angle),
                                        offset * std::sin(angle / 2.0));
        }
    }
    const auto vertex = [](Geom::Index row, Geom::Index column) {
        return column == cColumns ? (2 - row) * cColumns : row * cColumns + column;
    };
    for (Geom::Index column = 0; column < cColumns; ++column) {
        for (Geom::Index row = 0; row < 2; ++row) {
            const Geom::Index a = vertex(row, column);
            const Geom::Index b = vertex(row, column + 1);
            const Geom::Index c = vertex(row + 1, column + 1);
            const Geom::Index d = vertex(row + 1, column);
            mesh.triangles.push_back({a, b, c});
            mesh.triangles.push_back({a, c, d});
        }
    }
    return mesh;
}

// a closed cone of `valence` faces around apex 0 over the ring 1 .. valence, with two fin faces on its edge
// 0-1 listed first (4 faces on that edge)
inline Geom::IndexedMesh coneWithFin(Geom::Index valence) {
    Geom::IndexedMesh mesh;
    mesh.positions.emplace_back(0.0, 0.0, 1.0);
    for (Geom::Index k = 0; k < valence; ++k) {
        const double angle = 2.0 * std::numbers::pi * k / valence;
        mesh.positions.emplace_back(std::cos(angle), std::sin(angle), 0.0);
    }
    const auto finTip = static_cast<Geom::Index>(mesh.positions.size());
    mesh.positions.emplace_back(0.0, 0.0, -1.0);
    mesh.positions.emplace_back(0.0, 1.0, -1.0);
    mesh.triangles.push_back({0, 1, finTip});
    mesh.triangles.push_back({1, 0, finTip + 1});
    for (Geom::Index k = 0; k < valence; ++k) {
        mesh.triangles.push_back({0, 1 + k, 1 + (k + 1) % valence});
    }
    return mesh;
}

// `count` points on the moment curve (k, k^2, k^3): distinct, no three collinear and no four coplanar, for
// meshes where only the connectivity matters
inline std::vector<Geom::Vec3> momentCurvePoints(Geom::Index count) {
    std::vector<Geom::Vec3> positions;
    for (Geom::Index k = 0; k < count; ++k) {
        const auto x = static_cast<double>(k);
        positions.emplace_back(x, x * x, x * x * x);
    }
    return positions;
}

// three faces that all run from 0 to 1
inline Geom::IndexedMesh sameDirectionFin() {
    return {{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0, 1, 0), Geom::Vec3(0, 0, 1),
             Geom::Vec3(0, -1, 0)},
            {{0, 1, 2}, {0, 1, 3}, {0, 1, 4}}};
}

// faces 0, 1 and 2 on the edge 0-1 form one sheet: faces 0 and 2 are joined around vertex 0 (through face 3),
// faces 0 and 1 around vertex 1 (through face 4)
inline Geom::IndexedMesh sheetWithThreeFacesOnEdge() {
    return {{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0.5, 1, 0), Geom::Vec3(0.5, -1, 0),
             Geom::Vec3(0.5, 0, 1)},
            {{0, 1, 2}, {1, 0, 3}, {0, 1, 4}, {0, 2, 4}, {1, 2, 3}}};
}

// the edges 0-1 (faces 1, 2, 4) and 1-3 (faces 2, 3, 5) share face 2; cutting 0-1 leaves 1-3 with two faces,
// which joins fans around 1 that were apart (regression: units computed once then tore a sheet)
inline Geom::IndexedMesh edgesSharingAFace() {
    return {momentCurvePoints(6), {{5, 2, 1}, {0, 1, 5}, {0, 1, 3}, {1, 3, 2}, {4, 0, 1}, {3, 4, 1}}};
}

// a random mesh on which the units computed once tore two-face edges
inline Geom::IndexedMesh tangledEdges() {
    return {
        momentCurvePoints(6),
        {{4, 0, 1}, {3, 0, 5}, {3, 2, 5}, {5, 1, 2}, {0, 4, 5}, {4, 2, 5}, {4, 2, 0}, {1, 5, 3}, {3, 4, 2}}};
}

// a random mesh that used to reach orient() with an edge of three faces left
inline Geom::IndexedMesh tangledOrientation() {
    return {momentCurvePoints(6),
            {{1, 4, 0}, {1, 5, 3}, {0, 5, 3}, {5, 0, 2}, {4, 1, 2}, {2, 0, 3}, {5, 0, 1}, {2, 3, 4}}};
}

struct NamedMesh {
    std::string name;
    Geom::IndexedMesh mesh;
};

// every mesh above, for invariant checks
inline std::vector<NamedMesh> all() {
    return {{"unwelded triangle pair", unweldedTrianglePair()},
            {"cell boundary pair", cellBoundaryPair()},
            {"corner cell pair", cornerCellPair()},
            {"chain", chain()},
            {"short edge", shortEdgeTriangle()},
            {"collinear face", collinearFace()},
            {"repeated index", repeatedIndexFace()},
            {"same duplicates", sameDuplicates()},
            {"opposite duplicates", oppositeDuplicates()},
            {"mixed duplicates", mixedDuplicates()},
            {"fin", fin()},
            {"bowtie", bowtie()},
            {"two tetrahedra sharing a vertex", twoTetsSharingVertex()},
            {"two tetrahedra sharing an edge", twoTetsSharingEdge()},
            {"strip with a flipped face", stripWithFlippedFace()},
            {"Moebius strip", moebiusStrip()},
            {"wide Moebius strip", wideMoebiusStrip()},
            {"cube with a flipped face", cubeFanWithFlippedFace()},
            {"inside-out octahedron", insideOutOctahedron()},
            {"inside-out octahedron with a hole", insideOutOctahedronWithHole()},
            {"tetrahedron with a stray vertex", tetWithStrayVertex()},
            {"NaN vertex", nanVertex()},
            {"bad index", badIndex()},
            {"unwelded pair with a far vertex", unweldedPairWithFarVertex()},
            {"interleaved cones", interleavedCones()},
            {"cones in sheet order", conesInSheetOrder()},
            {"cone with a fin", coneWithFin(16)},
            {"same-direction fin", sameDirectionFin()},
            {"sheet with three faces on an edge", sheetWithThreeFacesOnEdge()},
            {"non-manifold edges sharing a face", edgesSharingAFace()},
            {"tangled edges", tangledEdges()},
            {"tangled orientation", tangledOrientation()},
            {"cube soup", soup(TestMeshes::unitCubeFan())},
            {"soup of two tetrahedra sharing an edge", soup(twoTetsSharingEdge())}};
}

}  // namespace BrokenMeshes
