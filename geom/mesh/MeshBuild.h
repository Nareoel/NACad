#pragma once

#include <cstddef>
#include <expected>
#include <optional>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/mesh/Mesh.h"
#include "geom/mesh/MeshIds.h"
#include "geom/core/Types.h"

namespace Geom {

/// Why buildMesh() rejected its input.
enum class BuildErrorKind {
    InvalidIndex,     ///< an index is not below the vertex count
    RepeatedIndex,    ///< a face uses a vertex twice
    NonManifoldEdge,  ///< three or more faces on an edge: `face` is the edge's third, `otherFace` its first
    /// Two faces run along an edge the same way: `face` is its second face, `otherFace` its first.
    InconsistentOrientation,
    TooManyElements  ///< more vertices or faces than fitsMeshIds() allows; names no face
};

/// The first problem buildMesh() found; the faces are input faces.
struct BuildError {
    BuildErrorKind kind{BuildErrorKind::InvalidIndex};
    Index face{cInvalidIndex};       ///< the offending input face
    Index otherFace{cInvalidIndex};  ///< the face it conflicts with on the same edge, if any
};

/// The mesh buildMesh() built and the vertices it split.
struct MeshBuild {
    Mesh mesh;
    /// Per copy of a bowtie vertex the vertex it was split off: copy k has the id input vertex count + k. Ids
    /// below the input vertex count are the input vertices.
    std::vector<VertexId> splitOrigin;
};

/// Builds the half-edge mesh of a repaired mesh, see Repair::repair().
///
/// The input must have at most two faces per edge, running along it in opposite directions, and no invalid
/// index or repeated index in a face. Non-finite positions are accepted. Ids follow from the input:
/// - Faces keep their index.
/// - Edge e is edge e of buildEdgeTable(). Its half-edge 2 e lies in the edge's first face, 2 e + 1 in its
///   second face or on the boundary.
/// - Every bowtie vertex is split: the first fan around it (in corner order 3 f + k) keeps it, and every
///   further fan gets a copy at the same position, see MeshBuild::splitOrigin.
///
/// \param input Taken by value, because its positions move into the mesh. A mesh passed with `std::move` is
///     consumed even when the build fails, so pass a copy if you need it afterwards.
/// \return The mesh, or the first error, looked for in this order: TooManyElements; then face by face
///     InvalidIndex before RepeatedIndex; then edge by edge, in buildEdgeTable() order, NonManifoldEdge or
///     InconsistentOrientation.
std::expected<MeshBuild, BuildError> buildMesh(IndexedMesh input);

/// Converts the live elements back to an IndexedMesh.
///
/// Positions and faces are in id order, and corner 0 of a face is `from(halfedge(f))`, so for a mesh m
/// without bowties `toIndexedMesh(buildMesh(m)->mesh) == m`. Elements are numbered as Mesh::garbageCollect()
/// would number them, so with garbage triangle k isn't `FaceId(k)`: call garbageCollect() first if you need
/// ids to match.
///
/// \pre The mesh passes validate(): only the loop length is checked, other corruption gives wrong data.
/// \return `std::nullopt` when a face loop isn't a triangle.
std::optional<IndexedMesh> toIndexedMesh(const Mesh& mesh);

}  // namespace Geom
