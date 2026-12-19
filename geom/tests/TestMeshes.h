#pragma once

#include <array>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace TestMeshes {

// corners at the origin and on the three axes, faces wound outward
inline Geom::IndexedMesh unitTetrahedron() {
    return {{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(0, 1, 0), Geom::Vec3(0, 0, 1)},
            {{0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3}}};
}

// alternate corners of the cube [-1, 1]^3, faces wound outward
inline Geom::IndexedMesh regularTetrahedron() {
    return {{Geom::Vec3(1, 1, 1), Geom::Vec3(1, -1, -1), Geom::Vec3(-1, 1, -1), Geom::Vec3(-1, -1, 1)},
            {{0, 1, 2}, {0, 3, 1}, {0, 2, 3}, {1, 3, 2}}};
}

inline std::vector<Geom::Vec3> unitCubePositions() {
    return {Geom::Vec3(0, 0, 0), Geom::Vec3(1, 0, 0), Geom::Vec3(1, 1, 0), Geom::Vec3(0, 1, 0),
            Geom::Vec3(0, 0, 1), Geom::Vec3(1, 0, 1), Geom::Vec3(1, 1, 1), Geom::Vec3(0, 1, 1)};
}

// each outward quad (a, b, c, d) split as (a, b, c), (a, c, d)
inline Geom::IndexedMesh unitCubeFan() {
    const std::array<std::array<Geom::Index, 4>, 6> quads{
        {{0, 3, 2, 1}, {4, 5, 6, 7}, {0, 1, 5, 4}, {3, 7, 6, 2}, {0, 4, 7, 3}, {1, 2, 6, 5}}};
    Geom::IndexedMesh mesh{unitCubePositions(), {}};
    for (const auto& [a, b, c, d] : quads) {
        mesh.triangles.push_back({a, b, c});
        mesh.triangles.push_back({a, c, d});
    }
    return mesh;
}

// face diagonals 0-2, 0-5, 0-7, 5-7, 2-7, 2-5: the cube looks the same from every corner
inline Geom::IndexedMesh unitCubeSymmetric() {
    return {unitCubePositions(),
            {{0, 3, 2},
             {0, 2, 1},
             {5, 6, 7},
             {5, 7, 4},
             {0, 1, 5},
             {0, 5, 4},
             {7, 6, 2},
             {7, 2, 3},
             {0, 4, 7},
             {0, 7, 3},
             {2, 6, 5},
             {2, 5, 1}}};
}

// a consistently wound flat strip: vertices 2i = (i, 0, 0) and 2i + 1 = (i, 1, 0)
inline Geom::IndexedMesh triangleStrip(Geom::Index faceCount) {
    Geom::IndexedMesh mesh;
    for (Geom::Index vertex = 0; vertex < faceCount + 2; ++vertex) {
        mesh.positions.emplace_back(vertex / 2, vertex % 2, 0.0);
    }
    for (Geom::Index face = 0; face < faceCount; ++face) {
        mesh.triangles.push_back(face % 2 == 0 ? Geom::Triangle{face, face + 1, face + 2}
                                               : Geom::Triangle{face + 1, face, face + 2});
    }
    return mesh;
}

// a 2 x 2 grid of unit quads in z = 0, wound to face -z; vertex 3 row + column
inline Geom::IndexedMesh flatSheet() {
    Geom::IndexedMesh mesh;
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            mesh.positions.emplace_back(column, row, 0.0);
        }
    }
    for (Geom::Index row = 0; row < 2; ++row) {
        for (Geom::Index column = 0; column < 2; ++column) {
            const Geom::Index a = 3 * row + column;
            mesh.triangles.push_back({a, a + 4, a + 1});
            mesh.triangles.push_back({a, a + 3, a + 4});
        }
    }
    return mesh;
}

}  // namespace TestMeshes
