#pragma once

#include <optional>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom {

enum class NormalWeighting { Area, Angle };

// the triangle's (p1 - p0) x (p2 - p0), twice its area long; take its length with stableNorm(), since norm()
// underflows for tiny faces. Expects valid indices.
Vec3 crossProduct(const IndexedMesh& mesh, const Triangle& triangle);

// the unit normal of the triangle (p0, p1, p2) wound counter-clockwise, zero for a degenerate one;
// faceNormals() gives this for every face
Vec3 triangleNormal(const Vec3& p0, const Vec3& p1, const Vec3& p2);

// the functions below return std::nullopt when the mesh has an out-of-range index; degenerate triangles get a
// zero normal and add nothing to vertex normals, and vertices without triangles get a zero normal
std::optional<std::vector<Scalar>> faceAreas(const IndexedMesh& mesh);
std::optional<std::vector<Vec3>> faceNormals(const IndexedMesh& mesh);
std::optional<std::vector<Vec3>> vertexNormals(const IndexedMesh& mesh,
                                               NormalWeighting weighting = NormalWeighting::Area);

}  // namespace Geom
