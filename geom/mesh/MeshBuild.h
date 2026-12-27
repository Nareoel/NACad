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

enum class BuildErrorKind {
    InvalidIndex,
    RepeatedIndex,
    NonManifoldEdge,
    InconsistentOrientation,
    TooManyElements
};

struct BuildError {
    BuildErrorKind kind{BuildErrorKind::InvalidIndex};
    Index face{cInvalidIndex};       // the offending input face
    Index otherFace{cInvalidIndex};  // the face it conflicts with on the same edge, if any
};

struct MeshBuild {
    Mesh mesh;
    // vertex ids below the input vertex count are the input vertices; copy k (id = input count + k) of a
    // bowtie vertex was split off splitOrigin[k]
    std::vector<VertexId> splitOrigin;
};

// builds the half-edge mesh of a repaired mesh (Repair::repair()): at most two faces per edge, running it in
// opposite directions, and no repeated index in a face; anything else is rejected with the first offending
// face (TooManyElements first, by fitsMeshIds() in IndexedMesh.h; then invalid and repeated indices in face
// order, then edges in buildEdgeTable() order). Mesh edge e is buildEdgeTable(mesh) edge e; its half-edge 2 e
// lies in the edge's first face, 2 e + 1 in its second face or on the boundary. Every bowtie vertex is split:
// the first fan around it (in corner order 3 f + k) keeps it and every further fan gets a copy at the same
// position. Non-finite positions are accepted. The input is taken by value so its positions move into the
// mesh: a mesh passed with std::move is consumed even when the build fails, so pass a copy if you need it
// afterwards.
std::expected<MeshBuild, BuildError> buildMesh(IndexedMesh input);

// faces in id order with corner 0 = from(halfedge(f)) and positions in id order, so
// toIndexedMesh(buildMesh(m)->mesh) == m for a mesh m without bowties; std::nullopt when a face loop isn't a
// triangle. Only live elements are written, numbered as garbageCollect() would number them, so with garbage
// triangle k isn't FaceId(k): call garbageCollect() first if you need ids to match. Expects a mesh that
// passes validate(): only the loop length is checked, other corruption gives wrong data.
std::optional<IndexedMesh> toIndexedMesh(const Mesh& mesh);

}  // namespace Geom
