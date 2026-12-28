#pragma once

#include <optional>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom {

/// How much each face adds to the normal of its vertices.
enum class NormalWeighting { Area, Angle };

/// The triangle's `(p1 - p0) x (p2 - p0)`: twice its area long, along its normal.
///
/// Take its length with `stableNorm()`, since `norm()` underflows for tiny faces.
///
/// \pre The triangle's indices are valid.
Vec3 crossProduct(const IndexedMesh& mesh, const Triangle& triangle);

/// The unit normal of the triangle (p0, p1, p2) wound counter-clockwise.
///
/// It is zero for a degenerate triangle. faceNormals() gives this for every face.
Vec3 triangleNormal(const Vec3& p0, const Vec3& p1, const Vec3& p2);

/// The area of every face.
///
/// \return `std::nullopt` when the mesh has an out-of-range index.
std::optional<std::vector<Scalar>> faceAreas(const IndexedMesh& mesh);
/// The unit normal of every face, see triangleNormal().
///
/// \return `std::nullopt` when the mesh has an out-of-range index.
std::optional<std::vector<Vec3>> faceNormals(const IndexedMesh& mesh);
/// The unit normal of every vertex: the sum of its faces' normals, weighted by face area or by the face's
/// angle at the vertex.
///
/// Degenerate faces add nothing. The normal is zero for a vertex without faces.
///
/// \return `std::nullopt` when the mesh has an out-of-range index.
std::optional<std::vector<Vec3>> vertexNormals(const IndexedMesh& mesh,
                                               NormalWeighting weighting = NormalWeighting::Area);

}  // namespace Geom
