#include "geom/mesh/MeshTopology.h"
#include "geom/core/DisjointSets.h"

#include <vector>

namespace Geom {

std::size_t isolatedVertexCount(const Mesh& mesh) {
    std::size_t count = 0;
    for (const VertexId v : mesh.vertices()) {
        count += mesh.isIsolated(v) ? 1 : 0;
    }
    return count;
}

std::int64_t eulerCharacteristic(const Mesh& mesh) {
    const auto vertices = static_cast<std::int64_t>(mesh.vertexCount() - isolatedVertexCount(mesh));
    return vertices - static_cast<std::int64_t>(mesh.edgeCount()) +
           static_cast<std::int64_t>(mesh.faceCount());
}

std::size_t boundaryLoopCount(const Mesh& mesh) {
    std::vector<std::uint8_t> visited(mesh.halfedgeSlotCount(), 0);
    std::size_t loops = 0;
    for (const HalfedgeId start : mesh.halfedges()) {
        if (visited[start.index()] != 0 || !mesh.isBoundary(start)) {
            continue;
        }
        ++loops;
        HalfedgeId h = start;
        do {
            visited[h.index()] = 1;
            h = mesh.next(h);
        } while (h != start);
    }
    return loops;
}

std::size_t componentCount(const Mesh& mesh) {
    DisjointSets pieces(mesh.vertexSlotCount());
    for (const EdgeId e : mesh.edges()) {
        const HalfedgeId h = Mesh::halfedge(e, 0);
        pieces.unite(mesh.from(h).index(), mesh.to(h).index());
    }
    std::size_t count = 0;
    for (const VertexId v : mesh.vertices()) {
        count += !mesh.isIsolated(v) && pieces.find(v.index()) == v.index() ? 1 : 0;
    }
    return count;
}

}  // namespace Geom
