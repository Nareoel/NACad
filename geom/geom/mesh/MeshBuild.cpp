#include "geom/mesh/MeshBuild.h"
#include "geom/indexed/CornerFans.h"
#include "geom/indexed/EdgeTable.h"
#include "geom/mesh/MeshValidate.h"

#include <cassert>
#include <cstdint>
#include <utility>

namespace Geom {

namespace {

// the half-edge of corner k of `face`, which runs from corner k to corner k + 1
Index sCornerHalfedge(const EdgeTable& table, Index face, int corner) {
    const Index edge = table.faceEdges[face][corner];
    return 2 * edge + (table.facesOf(edge)[0] == face ? 0 : 1);
}

// the vertex `face` leaves along `edge`, one of its edges
Index sStartOnEdge(const IndexedMesh& mesh, const EdgeTable& table, Index face, Index edge) {
    int corner = 0;
    while (corner < 2 && table.faceEdges[face][corner] != edge) {
        ++corner;
    }
    assert(table.faceEdges[face][corner] == edge);
    return mesh.triangles[face][corner];
}

std::optional<BuildError> sCheckFaces(const IndexedMesh& input) {
    for (std::size_t face = 0; face < input.triangles.size(); ++face) {
        const auto& [a, b, c] = input.triangles[face];
        const auto index = static_cast<Index>(face);
        if (a >= input.positions.size() || b >= input.positions.size() || c >= input.positions.size()) {
            return BuildError{BuildErrorKind::InvalidIndex, index};
        }
        if (a == b || b == c || c == a) {
            return BuildError{BuildErrorKind::RepeatedIndex, index};
        }
    }
    return std::nullopt;
}

std::optional<BuildError> sCheckEdges(const IndexedMesh& input, const EdgeTable& table) {
    for (Index edge = 0; edge < table.edges.size(); ++edge) {
        const auto faces = table.facesOf(edge);
        if (faces.size() > 2) {
            return BuildError{BuildErrorKind::NonManifoldEdge, faces[2], faces[0]};
        }
        if (faces.size() == 2 &&
            sStartOnEdge(input, table, faces[0], edge) == sStartOnEdge(input, table, faces[1], edge)) {
            return BuildError{BuildErrorKind::InconsistentOrientation, faces[1], faces[0]};
        }
    }
    return std::nullopt;
}

}  // namespace

// a friend of Mesh: computes the links in local arrays and moves them into Mesh's private constructor
std::expected<MeshBuild, BuildError> buildMesh(const IndexedMesh& input) {
    if (!fitsMeshIds(input.positions.size(), input.triangles.size())) {
        return std::unexpected(BuildError{BuildErrorKind::TooManyElements});
    }
    if (const auto error = sCheckFaces(input)) {
        return std::unexpected(*error);
    }
    const EdgeTable table = buildEdgeTable(input);
    if (const auto error = sCheckEdges(input, table)) {
        return std::unexpected(*error);
    }

    const auto faceCount = static_cast<Index>(input.triangles.size());
    std::vector<Mesh::HalfedgeLinks> links(2 * table.edges.size());
    std::vector<HalfedgeId> faceHalfedge(faceCount);
    std::vector<Vec3> positions = input.positions;
    std::vector<VertexId> splitOrigin;

    // every corner's output vertex: the first fan around a vertex keeps it, every further fan gets a copy
    const auto fans = cornerFans(input, table);
    std::vector<Index> vertexOfFan(fans.size(), cInvalidIndex);
    std::vector<std::uint8_t> vertexTaken(input.positions.size(), 0);
    std::vector<Index> cornerVertex(fans.size());
    for (std::size_t corner = 0; corner < fans.size(); ++corner) {
        Index& vertex = vertexOfFan[fans[corner]];
        if (vertex == cInvalidIndex) {
            const Index original = input.triangles[corner / 3][corner % 3];
            if (vertexTaken[original] == 0) {
                vertexTaken[original] = 1;
                vertex = original;
            } else {
                vertex = static_cast<Index>(positions.size());
                positions.push_back(input.positions[original]);
                splitOrigin.emplace_back(original);
            }
        }
        cornerVertex[corner] = vertex;
    }

    for (Index face = 0; face < faceCount; ++face) {
        const std::array<Index, 3> halfedges{sCornerHalfedge(table, face, 0), sCornerHalfedge(table, face, 1),
                                             sCornerHalfedge(table, face, 2)};
        for (int corner = 0; corner < 3; ++corner) {
            const Index h = halfedges[corner];
            auto& link = links[h];
            link.to = VertexId(cornerVertex[3 * std::size_t{face} + (corner + 1) % 3]);
            link.next = HalfedgeId(halfedges[(corner + 1) % 3]);
            link.prev = HalfedgeId(halfedges[(corner + 2) % 3]);
            link.face = FaceId(face);
            if ((h & 1U) == 0 && table.facesOf(h / 2).size() == 1) {
                links[h + 1].to = VertexId(cornerVertex[3 * std::size_t{face} + corner]);
            }
        }
        faceHalfedge[face] = HalfedgeId(halfedges[0]);
    }

    // after the split every vertex has at most one outgoing boundary half-edge; a boundary half-edge 2e + 1
    // starts where its partner 2e ends
    std::vector<HalfedgeId> vertexHalfedge(positions.size());
    for (Index edge = 0; edge < table.edges.size(); ++edge) {
        if (table.facesOf(edge).size() == 1) {
            const Index from = links[2 * edge].to.index();
            assert(!vertexHalfedge[from].isValid());
            vertexHalfedge[from] = HalfedgeId(2 * edge + 1);
        }
    }
    for (Index edge = 0; edge < table.edges.size(); ++edge) {
        if (table.facesOf(edge).size() == 1) {
            const Index h = 2 * edge + 1;
            const HalfedgeId next = vertexHalfedge[links[h].to.index()];
            links[h].next = next;
            links[next.index()].prev = HalfedgeId(h);
        }
    }
    for (std::size_t corner = 0; corner < cornerVertex.size(); ++corner) {
        HalfedgeId& h = vertexHalfedge[cornerVertex[corner]];
        if (!h.isValid()) {
            h = HalfedgeId(
                sCornerHalfedge(table, static_cast<Index>(corner / 3), static_cast<int>(corner % 3)));
        }
    }

    MeshBuild result{
        Mesh(std::move(links), std::move(vertexHalfedge), std::move(faceHalfedge), std::move(positions)),
        std::move(splitOrigin)};
    assert(validate(result.mesh));
    return result;
}

bool fitsMeshIds(std::size_t vertexCount, std::size_t faceCount) {
    // a face adds at most three half-edge pairs, and at most three vertex copies (one per corner)
    constexpr auto cLimit = std::uint64_t{cInvalidIndex};
    const auto vertices = std::uint64_t{vertexCount};
    const auto faces = std::uint64_t{faceCount};
    return vertices < cLimit && faces <= (cLimit - 1) / 6 && vertices + 3 * faces < cLimit;
}

std::optional<IndexedMesh> toIndexedMesh(const Mesh& mesh) {
    IndexedMesh result;
    result.positions.assign(mesh.positions().begin(), mesh.positions().end());
    result.triangles.reserve(mesh.faceCount());
    for (Index face = 0; face < mesh.faceCount(); ++face) {
        const HalfedgeId h = mesh.halfedge(FaceId(face));
        const HalfedgeId second = mesh.next(h);
        const HalfedgeId third = mesh.next(second);
        if (second == h || third == h || mesh.next(third) != h) {
            return std::nullopt;
        }
        result.triangles.push_back({mesh.from(h).index(), mesh.to(h).index(), mesh.to(second).index()});
    }
    return result;
}

}  // namespace Geom
