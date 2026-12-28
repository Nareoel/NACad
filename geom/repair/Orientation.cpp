#include "geom/repair/Orientation.h"
#include "geom/core/BoundingBox.h"
#include "geom/core/DisjointSets.h"
#include "geom/indexed/EdgeTable.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <limits>
#include <ranges>
#include <span>
#include <utility>

namespace Geom::Repair {

namespace {

struct Conflict {
    Index face{0};
    Index neighbour{0};
    Index edge{0};
};

// whether the face runs along its corner-k edge from the smaller to the larger index
bool sRunsUp(const Triangle& triangle, int corner) { return triangle[corner] < triangle[(corner + 1) % 3]; }

int sCornerOfEdge(const EdgeTable& table, Index face, Index edge) {
    const auto& edges = table.faceEdges[face];
    return static_cast<int>(std::ranges::find(edges, edge) - edges.begin());
}

void sFlip(Triangle& triangle) { std::swap(triangle[1], triangle[2]); }

bool sHasVertex(const std::array<Index, 2>& edge, Index vertex) {
    return edge[0] == vertex || edge[1] == vertex;
}

// splits `vertex` into fans around it, with cut edges and edges without exactly two faces as borders; fans
// that border no cut edge keep the vertex, as does the bordering fan with the lowest face
void sSplitIntoFans(IndexedMesh& mesh, const EdgeTable& table, const std::vector<std::uint8_t>& edgeCut,
                    Index vertex, const std::vector<Index>& faces) {
    DisjointSets fans(faces.size());
    std::vector<std::uint8_t> bordersCut(faces.size(), 0);
    for (std::size_t i = 0; i < faces.size(); ++i) {
        for (const Index edge : table.faceEdges[faces[i]]) {
            if (!sHasVertex(table.edges[edge], vertex)) {
                continue;
            }
            const auto edgeFaces = table.facesOf(edge);
            if (edgeCut[edge] != 0) {
                bordersCut[i] = 1;
            } else if (edgeFaces.size() == 2) {
                const Index other = edgeFaces[0] == faces[i] ? edgeFaces[1] : edgeFaces[0];
                fans.unite(i,
                           static_cast<std::size_t>(std::ranges::lower_bound(faces, other) - faces.begin()));
            }
        }
    }
    for (std::size_t i = 0; i < faces.size(); ++i) {
        if (bordersCut[i] != 0) {
            bordersCut[fans.find(i)] = 1;
        }
    }

    constexpr auto cUnset = std::numeric_limits<Index>::max();
    std::vector<Index> labelOfRoot(faces.size(), cUnset);
    bool kept = false;
    for (std::size_t i = 0; i < faces.size(); ++i) {
        const auto root = fans.find(i);
        if (labelOfRoot[root] == cUnset) {
            if (bordersCut[root] == 0 || !kept) {
                kept = kept || bordersCut[root] != 0;
                labelOfRoot[root] = vertex;
            } else {
                labelOfRoot[root] = static_cast<Index>(mesh.positions.size());
                const Vec3 position = mesh.positions[vertex];
                mesh.positions.push_back(position);
            }
        }
        std::ranges::replace(mesh.triangles[faces[i]], vertex, labelOfRoot[root]);
    }
}

std::vector<CutSeam> sCutConflicts(IndexedMesh& mesh, const EdgeTable& table,
                                   const std::vector<std::uint8_t>& edgeCut,
                                   const std::vector<Conflict>& conflicts) {
    const auto original = mesh.triangles;
    std::vector<std::uint8_t> onCut(mesh.positions.size(), 0);
    for (const auto& conflict : conflicts) {
        for (const Index vertex : table.edges[conflict.edge]) {
            onCut[vertex] = 1;
        }
    }
    std::vector<std::vector<Index>> facesOfVertex(mesh.positions.size());
    for (std::size_t face = 0; face < original.size(); ++face) {
        for (const Index vertex : original[face]) {
            if (onCut[vertex] != 0) {
                facesOfVertex[vertex].push_back(static_cast<Index>(face));
            }
        }
    }
    for (std::size_t vertex = 0; vertex < onCut.size(); ++vertex) {
        if (onCut[vertex] != 0) {
            sSplitIntoFans(mesh, table, edgeCut, static_cast<Index>(vertex), facesOfVertex[vertex]);
        }
    }

    const auto labelOf = [&](Index face, Index vertex) {
        const auto corner = std::ranges::find(original[face], vertex) - original[face].begin();
        return mesh.triangles[face][static_cast<std::size_t>(corner)];
    };
    std::vector<CutSeam> seams;
    seams.reserve(conflicts.size());
    for (const auto& conflict : conflicts) {
        const auto [a, b] = table.edges[conflict.edge];
        const Index first = std::min(conflict.face, conflict.neighbour);
        const Index second = std::max(conflict.face, conflict.neighbour);
        seams.push_back({{labelOf(first, a), labelOf(first, b)}, {labelOf(second, a), labelOf(second, b)}});
    }
    return seams;
}

Scalar sSignedVolume(const IndexedMesh& mesh, std::span<const Index> faces, const Vec3& centre) {
    Scalar sixTimesVolume{0};
    for (const Index face : faces) {
        const Triangle& triangle = mesh.triangles[face];
        const Vec3 p0 = mesh.positions[triangle[0]] - centre;
        const Vec3 p1 = mesh.positions[triangle[1]] - centre;
        const Vec3 p2 = mesh.positions[triangle[2]] - centre;
        sixTimesVolume += p0.dot(p1.cross(p2));
    }
    return sixTimesVolume / Scalar{6};
}

bool sIsInsideOut(const IndexedMesh& mesh, std::span<const Index> faces, Scalar ratio) {
    BoundingBox box;
    for (const Index face : faces) {
        for (const Index vertex : mesh.triangles[face]) {
            box.extend(mesh.positions[vertex]);
        }
    }
    const Scalar boxVolume = box.sizes().prod();
    return sSignedVolume(mesh, faces, box.center()) < -ratio * boxVolume;
}

}  // namespace

// walks each piece breadth-first from its first face and flips each new neighbour to agree with the face it
// was reached from; an edge between two visited faces that disagree is a conflict and gets cut
OrientResult orient(IndexedMesh mesh, OrientationPolicy policy, Scalar insideOutVolumeRatio) {
    const auto faceCount = mesh.triangles.size();
    const EdgeTable table = buildEdgeTable(mesh);
    assert(std::ranges::all_of(std::views::iota(Index{0}, table.edgeCount()),
                               [&table](Index edge) { return table.facesOf(edge).size() <= 2; }));
    std::vector<std::uint8_t> visited(faceCount, 0);
    std::vector<std::uint8_t> flipped(faceCount, 0);
    std::vector<std::uint8_t> edgeCut(table.edges.size(), 0);
    std::vector<std::vector<Index>> pieces;
    std::vector<Conflict> conflicts;

    for (std::size_t seed = 0; seed < faceCount; ++seed) {
        if (visited[seed] != 0) {
            continue;
        }
        visited[seed] = 1;
        std::vector<Index> piece{static_cast<Index>(seed)};
        for (std::size_t next = 0; next < piece.size(); ++next) {
            const Index face = piece[next];
            for (int corner = 0; corner < 3; ++corner) {
                const Index edge = table.faceEdges[face][corner];
                const auto faces = table.facesOf(edge);
                if (faces.size() != 2 || edgeCut[edge] != 0) {
                    continue;
                }
                const Index neighbour = faces[0] == face ? faces[1] : faces[0];
                if (neighbour == face) {
                    continue;
                }
                const bool faceUp = sRunsUp(mesh.triangles[face], corner) != (flipped[face] != 0);
                const bool neighbourUp =
                    sRunsUp(mesh.triangles[neighbour], sCornerOfEdge(table, neighbour, edge));
                if (visited[neighbour] == 0) {
                    visited[neighbour] = 1;
                    flipped[neighbour] = neighbourUp == faceUp ? 1 : 0;
                    piece.push_back(neighbour);
                } else if ((neighbourUp != (flipped[neighbour] != 0)) == faceUp) {
                    edgeCut[edge] = 1;
                    conflicts.push_back({face, neighbour, edge});
                }
            }
        }
        pieces.push_back(std::move(piece));
    }

    OrientResult result;
    if (!conflicts.empty()) {
        result.cutSeams = sCutConflicts(mesh, table, edgeCut, conflicts);
    }
    result.orientationCuts = result.cutSeams.size();
    result.mesh = std::move(mesh);

    for (std::size_t face = 0; face < faceCount; ++face) {
        if (flipped[face] != 0) {
            sFlip(result.mesh.triangles[face]);
        }
    }
    if (policy == OrientationPolicy::Outward) {
        for (const auto& piece : pieces) {
            if (!sIsInsideOut(result.mesh, piece, insideOutVolumeRatio)) {
                continue;
            }
            for (const Index face : piece) {
                flipped[face] ^= 1;
                sFlip(result.mesh.triangles[face]);
            }
        }
    }
    result.components = pieces.size();
    result.flippedFaces = static_cast<std::size_t>(std::ranges::count(flipped, std::uint8_t{1}));
    result.faceFlipped = std::move(flipped);
    return result;
}

}  // namespace Geom::Repair
