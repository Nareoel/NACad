#include "geom/repair/Manifold.h"
#include "geom/DisjointSets.h"
#include "geom/EdgeTable.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <numeric>
#include <span>
#include <unordered_map>
#include <utility>

namespace Geom::Repair {

namespace {

bool sRunsFrom(const Triangle& triangle, Index a, Index b) {
    for (int corner = 0; corner < 3; ++corner) {
        if (triangle[corner] == a && triangle[(corner + 1) % 3] == b) {
            return true;
        }
    }
    return false;
}

// the faces of edge (a, b), ascending, grouped into sheets: faces of the edge in the same fan around a or b.
// A sheet with more than two faces of the edge is regrouped by its fans around a alone; each fan holds at
// most two of them, because a fan never crosses the edge, so faces of the edge can only be its two ends.
// Groups are ordered by their lowest face.
std::vector<std::vector<Index>> sSheets(SeamCutter& cutter, const std::vector<Index>& faces, Index a,
                                        Index b) {
    const auto positionOf = [&faces](Index face) {
        return static_cast<std::size_t>(std::ranges::lower_bound(faces, face) - faces.begin());
    };
    DisjointSets fansAroundA(faces.size());
    DisjointSets sheets(faces.size());
    for (const Index vertex : {a, b}) {
        std::vector<std::uint8_t> inFan(faces.size(), 0);
        for (std::size_t i = 0; i < faces.size(); ++i) {
            if (inFan[i] != 0) {
                continue;
            }
            for (const Index face : cutter.fan(vertex, std::span(&faces[i], 1))) {
                const auto j = positionOf(face);
                if (j < faces.size() && faces[j] == face) {
                    inFan[j] = 1;
                    sheets.unite(i, j);
                    if (vertex == a) {
                        fansAroundA.unite(i, j);
                    }
                }
            }
        }
    }
    std::vector<std::size_t> sheetSize(faces.size(), 0);
    for (std::size_t i = 0; i < faces.size(); ++i) {
        ++sheetSize[sheets.find(i)];
    }
    // a fan around a lies inside one sheet, so its root can't be the root of another sheet
    std::vector<std::vector<Index>> result;
    std::vector<std::size_t> groupOfRoot(faces.size(), std::numeric_limits<std::size_t>::max());
    for (std::size_t i = 0; i < faces.size(); ++i) {
        const auto sheet = sheets.find(i);
        const auto root = sheetSize[sheet] > 2 ? fansAroundA.find(i) : sheet;
        if (groupOfRoot[root] == std::numeric_limits<std::size_t>::max()) {
            groupOfRoot[root] = result.size();
            result.emplace_back();
        }
        result[groupOfRoot[root]].push_back(faces[i]);
    }
    return result;
}

// groups that are moved as a whole, ordered by their lowest face: every group with two faces on the edge, and
// groups with a single face, paired in face order with the next one running the opposite way
std::vector<std::vector<Index>> sCutUnits(const IndexedMesh& mesh, std::vector<std::vector<Index>> groups,
                                          Index a, Index b) {
    std::vector<std::vector<Index>> units;
    std::vector<std::uint8_t> used(groups.size(), 0);
    for (std::size_t i = 0; i < groups.size(); ++i) {
        if (used[i] != 0) {
            continue;
        }
        used[i] = 1;
        units.push_back(std::move(groups[i]));
        if (units.back().size() != 1) {
            continue;
        }
        const bool forward = sRunsFrom(mesh.triangles[units.back()[0]], a, b);
        for (std::size_t j = i + 1; j < groups.size(); ++j) {
            if (used[j] == 0 && groups[j].size() == 1 &&
                sRunsFrom(mesh.triangles[groups[j][0]], a, b) != forward) {
                used[j] = 1;
                units.back().push_back(groups[j][0]);
                break;
            }
        }
    }
    return units;
}

bool sIntersects(const std::vector<Index>& sortedA, const std::vector<Index>& sortedB) {
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < sortedA.size() && j < sortedB.size()) {
        if (sortedA[i] == sortedB[j]) {
            return true;
        }
        if (sortedA[i] < sortedB[j]) {
            ++i;
        } else {
            ++j;
        }
    }
    return false;
}

std::array<Index, 2> sEndsByOrigin(const std::array<Index, 2>& edge, const std::vector<Index>& origin) {
    return origin[edge[0]] < origin[edge[1]] ? edge : std::array<Index, 2>{edge[1], edge[0]};
}

// every output edge that comes from the same input edge as an earlier one (in first-occurrence order) was
// split off it: one seam against the earliest, with the ends matched by their input vertex
std::vector<CutSeam> sSeams(const IndexedMesh& mesh, const std::vector<Index>& origin) {
    const EdgeTable table = buildEdgeTable(mesh);
    std::unordered_map<std::uint64_t, std::array<Index, 2>> firstOfInputEdge;
    std::vector<CutSeam> seams;
    for (const auto& edge : table.edges) {
        const auto ends = sEndsByOrigin(edge, origin);
        const auto key = (std::uint64_t{origin[ends[0]]} << 32) | origin[ends[1]];
        const auto [it, inserted] = firstOfInputEdge.try_emplace(key, ends);
        if (!inserted) {
            seams.push_back({it->second, ends});
        }
    }
    return seams;
}

std::size_t sCorner(const IndexedMesh& mesh, Index face, Index vertex) {
    const Triangle& triangle = mesh.triangles[face];
    const auto corner = static_cast<std::size_t>(std::ranges::find(triangle, vertex) - triangle.begin());
    return std::size_t{3} * face + corner;
}

}  // namespace

NonManifoldCutResult cutNonManifoldEdges(IndexedMesh mesh) {
    NonManifoldCutResult result;
    {
        const EdgeTable table = buildEdgeTable(mesh);
        for (std::size_t edge = 0; edge < table.edges.size(); ++edge) {
            if (table.edgeFaces[edge].size() > 2) {
                result.nonManifoldEdges.push_back(table.edges[edge]);
            }
        }
    }
    if (result.nonManifoldEdges.empty()) {
        result.mesh = std::move(mesh);
        return result;
    }

    std::vector<Index> origin(mesh.positions.size());
    std::iota(origin.begin(), origin.end(), Index{0});
    SeamCutter cutter(std::move(mesh));
    for (const auto& [a, b] : result.nonManifoldEdges) {
        // one unit per pass until at most two faces are left, then everything is recomputed: a cut can leave
        // another edge with exactly two faces, which joins fans that were apart, so units computed before it
        // could tear a sheet. Each pass scans the edge's faces and the fans around a and b, so an edge with k
        // faces costs O(k x those fans): quadratic in k in the worst case.
        for (auto faces = cutter.facesWithEdge(a, b); faces.size() > 2; faces = cutter.facesWithEdge(a, b)) {
            const auto units = sCutUnits(cutter.mesh(), sSheets(cutter, faces, a, b), a, b);
            // groups hold at most two faces of the edge, so three faces make at least two units
            assert(units.size() >= 2);
            const auto& unit = units[1];
            std::vector<Index> others;
            std::ranges::set_difference(faces, unit, std::back_inserter(others));
            // units are made of whole fans around a, so splitting a never tears an edge with two faces; b is
            // split only when its fans from the unit hold no other face of the edge
            [[maybe_unused]] const Index aCopy = cutter.splitVertex(a, unit);
            assert(aCopy == origin.size());  // every unit face holds a, so a copy is always made
            origin.push_back(origin[a]);
            if (!sIntersects(cutter.fan(b, unit), others)) {
                [[maybe_unused]] const Index bCopy = cutter.splitVertex(b, unit);
                assert(bCopy == origin.size());
                origin.push_back(origin[b]);
            }
        }
    }
    result.mesh = cutter.takeMesh();
    result.cutSeams = sSeams(result.mesh, origin);
    std::ranges::sort(result.nonManifoldEdges);
    assert(countNonManifoldEdges(result.mesh) == 0);
    return result;
}

std::size_t countNonManifoldEdges(const IndexedMesh& mesh) {
    const EdgeTable table = buildEdgeTable(mesh);
    return static_cast<std::size_t>(
        std::ranges::count_if(table.edgeFaces, [](const auto& faces) { return faces.size() > 2; }));
}

std::vector<Index> findNonManifoldVertices(const IndexedMesh& mesh) {
    const EdgeTable table = buildEdgeTable(mesh);
    DisjointSets corners(std::size_t{3} * mesh.triangles.size());
    for (std::size_t edge = 0; edge < table.edges.size(); ++edge) {
        const auto& faces = table.edgeFaces[edge];
        if (faces.size() != 2 || faces[0] == faces[1]) {
            continue;
        }
        for (const Index vertex : table.edges[edge]) {
            corners.unite(sCorner(mesh, faces[0], vertex), sCorner(mesh, faces[1], vertex));
        }
    }

    constexpr auto cNoFan = std::numeric_limits<std::size_t>::max();
    std::vector<std::size_t> firstFan(mesh.positions.size(), cNoFan);
    std::vector<std::uint8_t> nonManifold(mesh.positions.size(), 0);
    for (std::size_t corner = 0; corner < std::size_t{3} * mesh.triangles.size(); ++corner) {
        const Index vertex = mesh.triangles[corner / 3][corner % 3];
        const auto fan = corners.find(corner);
        if (firstFan[vertex] == cNoFan) {
            firstFan[vertex] = fan;
        } else if (firstFan[vertex] != fan) {
            nonManifold[vertex] = 1;
        }
    }
    std::vector<Index> vertices;
    for (std::size_t vertex = 0; vertex < nonManifold.size(); ++vertex) {
        if (nonManifold[vertex] != 0) {
            vertices.push_back(static_cast<Index>(vertex));
        }
    }
    return vertices;
}

}  // namespace Geom::Repair
