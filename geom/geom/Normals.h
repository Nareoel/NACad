#pragma once

#include <optional>
#include <vector>

#include "geom/IndexedMesh.h"
#include "geom/Types.h"

namespace Geom {

enum class NormalWeighting { Area, Angle };

// all functions return std::nullopt when the mesh has an out-of-range index; degenerate triangles get a
// zero normal and add nothing to vertex normals, and vertices without triangles get a zero normal
std::optional<std::vector<Scalar>> faceAreas(const IndexedMesh& mesh);
std::optional<std::vector<Vec3>> faceNormals(const IndexedMesh& mesh);
std::optional<std::vector<Vec3>> vertexNormals(const IndexedMesh& mesh,
                                               NormalWeighting weighting = NormalWeighting::Area);

}  // namespace Geom
