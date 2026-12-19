#include "geom/mesh/MeshTopology.h"
#include "geom/core/DisjointSets.h"

#include <vector>

namespace Geom {

std::size_t isolatedVertexCount(const Mesh& mesh) {
    std::size_t count = 0;
    for (Index v = 0; v < mesh.vertexCount(); ++v) {
        count += mesh.isIsolated(VertexId(v)) ? 1 : 0;
    }
    return count;
}

std::int64_t eulerCharacteristic(const Mesh& mesh) {
    const auto vertices = static_cast<std::int64_t>(mesh.vertexCount() - isolatedVertexCount(mesh));
    return vertices - static_cast<std::int64_t>(mesh.edgeCount()) +
           static_cast<std::int64_t>(mesh.faceCount());
}

std::size_t boundaryLoopCount(const Mesh& mesh) {
    std::vector<std::uint8_t> visited(mesh.halfedgeCount(), 0);
    std::size_t loops = 0;
    for (Index start = 0; start < mesh.halfedgeCount(); ++start) {
        if (visited[start] != 0 || !mesh.isBoundary(HalfedgeId(start))) {
            continue;
        }
        ++loops;
        HalfedgeId h(start);
        do {
            visited[h.index()] = 1;
            h = mesh.next(h);
        } while (h != HalfedgeId(start));
    }
    return loops;
}

std::size_t componentCount(const Mesh& mesh) {
    DisjointSets pieces(mesh.vertexCount());
    for (Index e = 0; e < mesh.edgeCount(); ++e) {
        const HalfedgeId h = Mesh::halfedge(EdgeId(e), 0);
        pieces.unite(mesh.from(h).index(), mesh.to(h).index());
    }
    std::size_t count = 0;
    for (Index v = 0; v < mesh.vertexCount(); ++v) {
        count += !mesh.isIsolated(VertexId(v)) && pieces.find(v) == v ? 1 : 0;
    }
    return count;
}

}  // namespace Geom
