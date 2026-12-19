#include "geom/mesh/Mesh.h"

#include <utility>

namespace Geom {

Mesh::Mesh(std::vector<HalfedgeLinks> halfedges, std::vector<HalfedgeId> vertexHalfedge,
           std::vector<HalfedgeId> faceHalfedge, std::vector<Vec3> positions)
    : halfedges_(std::move(halfedges)),
      vertexHalfedge_(std::move(vertexHalfedge)),
      faceHalfedge_(std::move(faceHalfedge)),
      positions_(std::move(positions)) {}

bool Mesh::isBoundary(VertexId v) const {
    const HalfedgeId h = halfedge(v);
    return h.isValid() && isBoundary(h);
}

bool Mesh::isBoundary(EdgeId e) const { return isBoundary(halfedge(e, 0)) || isBoundary(halfedge(e, 1)); }

std::array<VertexId, 3> Mesh::faceVertices(FaceId f) const {
    const HalfedgeId h = halfedge(f);
    return {from(h), to(h), to(next(h))};
}

}  // namespace Geom
