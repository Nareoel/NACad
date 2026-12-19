#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <expected>
#include <span>
#include <vector>

#include "geom/mesh/MeshIds.h"
#include "geom/core/Types.h"

namespace Geom {

struct IndexedMesh;
struct MeshBuild;
struct BuildError;

// index-based half-edge mesh of triangles, built by buildMesh() (MeshBuild.h). Half-edges come in pairs:
// opposite(h) = h ^ 1 and edge(h) = h >> 1. A boundary half-edge has no face, and the boundary half-edges
// are linked into loops by next/prev. A boundary vertex's halfedge() is its outgoing boundary half-edge.
// Accessors expect valid ids in range (asserted in debug builds).
class Mesh {
   public:
    // an empty mesh, which is valid; only buildMesh() makes non-empty ones
    Mesh() = default;

    std::size_t vertexCount() const { return positions_.size(); }
    std::size_t halfedgeCount() const { return halfedges_.size(); }
    std::size_t edgeCount() const { return halfedges_.size() / 2; }
    std::size_t faceCount() const { return faceHalfedge_.size(); }

    VertexId to(HalfedgeId h) const { return links_(h).to; }
    VertexId from(HalfedgeId h) const { return links_(opposite(h)).to; }
    HalfedgeId next(HalfedgeId h) const { return links_(h).next; }
    HalfedgeId prev(HalfedgeId h) const { return links_(h).prev; }
    // invalid on the boundary
    FaceId face(HalfedgeId h) const { return links_(h).face; }

    static HalfedgeId opposite(HalfedgeId h) {
        assert(h.isValid());
        return HalfedgeId(h.index() ^ 1U);
    }
    static EdgeId edge(HalfedgeId h) {
        assert(h.isValid());
        return EdgeId(h.index() >> 1U);
    }
    // 2 e + side, side 0 or 1
    static HalfedgeId halfedge(EdgeId e, unsigned side) {
        assert(e.isValid() && side < 2);
        return HalfedgeId(2 * e.index() + side);
    }
    // outgoing; the boundary one on the boundary; invalid for an isolated vertex
    HalfedgeId halfedge(VertexId v) const {
        assert(v.isValid() && v.index() < vertexHalfedge_.size());
        return vertexHalfedge_[v.index()];
    }
    // from corner 0 to corner 1 of the input triangle
    HalfedgeId halfedge(FaceId f) const {
        assert(f.isValid() && f.index() < faceHalfedge_.size());
        return faceHalfedge_[f.index()];
    }

    bool isBoundary(HalfedgeId h) const { return !face(h).isValid(); }
    // false for an isolated vertex
    bool isBoundary(VertexId v) const;
    // either half is a boundary half-edge
    bool isBoundary(EdgeId e) const;
    bool isIsolated(VertexId v) const { return !halfedge(v).isValid(); }
    // in the corner order of halfedge(f)'s loop: from(halfedge(f)) first
    std::array<VertexId, 3> faceVertices(FaceId f) const;

    const Vec3& position(VertexId v) const {
        assert(v.isValid() && v.index() < positions_.size());
        return positions_[v.index()];
    }
    Vec3& position(VertexId v) {
        assert(v.isValid() && v.index() < positions_.size());
        return positions_[v.index()];
    }
    std::span<const Vec3> positions() const { return positions_; }
    std::span<Vec3> positions() { return positions_; }

   private:
    struct HalfedgeLinks {
        VertexId to;
        HalfedgeId next;
        HalfedgeId prev;
        FaceId face;
    };
    static_assert(sizeof(HalfedgeLinks) == 16);

    // the only way to a non-empty mesh: buildMesh() computes the links and moves them in here
    Mesh(std::vector<HalfedgeLinks> halfedges, std::vector<HalfedgeId> vertexHalfedge,
         std::vector<HalfedgeId> faceHalfedge, std::vector<Vec3> positions);

    friend std::expected<MeshBuild, BuildError> buildMesh(const IndexedMesh& mesh);
    // overwrites single links, so the validate() tests can corrupt a mesh
    friend struct MeshTestAccess;

    const HalfedgeLinks& links_(HalfedgeId h) const {
        assert(h.isValid() && h.index() < halfedges_.size());
        return halfedges_[h.index()];
    }

    std::vector<HalfedgeLinks> halfedges_;
    std::vector<HalfedgeId> vertexHalfedge_;
    std::vector<HalfedgeId> faceHalfedge_;
    std::vector<Vec3> positions_;
};

}  // namespace Geom
