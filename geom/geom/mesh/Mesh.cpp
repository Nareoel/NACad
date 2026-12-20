#include "geom/mesh/Mesh.h"

#include <iterator>
#include <ranges>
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

std::size_t Mesh::valence(VertexId v) const {
    return static_cast<std::size_t>(std::ranges::distance(halfedgesAround(v)));
}

std::array<HalfedgeId, 3> Mesh::faceHalfedges(FaceId f) const {
    const HalfedgeId h = halfedge(f);
    return {h, next(h), next(next(h))};
}

std::array<VertexId, 3> Mesh::faceVertices(FaceId f) const {
    const HalfedgeId h = halfedge(f);
    return {from(h), to(h), to(next(h))};
}

std::array<FaceId, 3> Mesh::faceNeighbours(FaceId f) const {
    const auto [a, b, c] = faceHalfedges(f);
    return {face(opposite(a)), face(opposite(b)), face(opposite(c))};
}

}  // namespace Geom
