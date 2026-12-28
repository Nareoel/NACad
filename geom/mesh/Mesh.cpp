#include "geom/mesh/Mesh.h"
#include "geom/mesh/MeshValidate.h"

#include <algorithm>
#include <ranges>
#include <utility>

namespace Geom {

namespace {

// the capacity at least doubles, so appending a few values per call stays amortised O(1) (a plain
// reserve(size + extra) would make one-at-a-time deletion quadratic)
template <class T>
void sReserveForAppend(std::vector<T>& values, std::size_t extra) {
    const std::size_t needed = values.size() + extra;
    if (needed > values.capacity()) {
        values.reserve(std::max(needed, 2 * values.capacity()));
    }
}

// old slot -> new slot for the slots not flagged deleted, in order; returns the new count
std::size_t sCompactionMap(const std::vector<std::uint8_t>& deleted, std::vector<Index>& map) {
    map.assign(deleted.size(), cInvalidIndex);
    Index next = 0;
    for (std::size_t slot = 0; slot < deleted.size(); ++slot) {
        if (deleted[slot] == 0) {
            map[slot] = next++;
        }
    }
    return next;
}

template <class T>
void sCompact(std::vector<T>& values, std::span<const Index> map, std::size_t size) {
    for (std::size_t slot = 0; slot < map.size(); ++slot) {
        if (map[slot] != cInvalidIndex) {
            values[map[slot]] = values[slot];
        }
    }
    values.resize(size);
}

template <class IdT>
IdT sMapped(IdT id, std::span<const Index> map) {
    return id.isValid() ? IdT(map[id.index()]) : id;
}

template <class IdT>
std::vector<IdT> sTyped(std::span<const Index> map) {
    return map | std::views::transform([](Index index) { return IdT(index); }) |
           std::ranges::to<std::vector>();
}

}  // namespace

HalfedgeId GarbageMaps::halfedge(HalfedgeId h) const {
    if (!h.isValid()) {
        return h;
    }
    const EdgeId e = edge[Mesh::edge(h).index()];
    return e.isValid() ? Mesh::halfedge(e, h.index() & 1U) : HalfedgeId();
}

Mesh::Mesh(std::vector<HalfedgeLinks> halfedges, std::vector<HalfedgeId> vertexHalfedge,
           std::vector<HalfedgeId> faceHalfedge, std::vector<Vec3> positions)
    : halfedges_(std::move(halfedges)),
      vertexHalfedge_(std::move(vertexHalfedge)),
      faceHalfedge_(std::move(faceHalfedge)),
      positions_(std::move(positions)),
      vertexDeleted_(positions_.size(), 0),
      edgeDeleted_(halfedges_.size() / 2, 0),
      faceDeleted_(faceHalfedge_.size(), 0) {}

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

bool Mesh::deletedCountsMatchFlags_() const {
    const auto count = [](const std::vector<std::uint8_t>& flags) {
        return static_cast<std::size_t>(std::ranges::count(flags, std::uint8_t{1}));
    };
    return count(vertexDeleted_) == deletedCount_(deletedVertices_, vertexDeleted_) &&
           count(edgeDeleted_) == deletedCount_(deletedEdges_, edgeDeleted_) &&
           count(faceDeleted_) == deletedCount_(deletedFaces_, faceDeleted_);
}

// plans without touching the mesh, then reserves every array it grows, then changes links and flags. The
// code neither throws nor catches: an allocation failure isn't recovered from, but a failed reservation
// happens before any change. The result isn't checked with validate(): that is linear in the whole mesh,
// while a small batch costs far less
DeleteResult Mesh::deleteFaces(std::span<const FaceId> faces) {
    std::vector<FaceId> batch(faces.begin(), faces.end());
    std::ranges::sort(batch);
    batch.erase(std::ranges::unique(batch).begin(), batch.end());
    std::erase_if(batch, [this](FaceId f) {
        assert(f.isValid() && f.index() < faceSlotCount());
        return isDeleted(f);
    });
    // after the batch, h has no face
    const auto boundaryAfter = [this, &batch](HalfedgeId h) {
        return isBoundary(h) || std::ranges::binary_search(batch, face(h));
    };

    std::vector<VertexId> touched;
    std::vector<EdgeId> deadEdges;
    for (const FaceId f : batch) {
        const auto corners = faceVertices(f);
        touched.insert(touched.end(), corners.begin(), corners.end());
        for (const HalfedgeId h : faceHalfedges(f)) {
            if (boundaryAfter(opposite(h))) {
                deadEdges.push_back(edge(h));
            }
        }
    }
    std::ranges::sort(touched);
    touched.erase(std::ranges::unique(touched).begin(), touched.end());
    std::ranges::sort(deadEdges);
    deadEdges.erase(std::ranges::unique(deadEdges).begin(), deadEdges.end());

    // per touched vertex: its surviving outgoing half-edges in rotation order. A gap after outgoing[k] ends
    // a fan; linking each fan's incoming boundary half-edge to its outgoing one makes it its own rotation
    struct Fan {
        std::size_t first{0};  // in `outgoing`, cyclic
        std::size_t last{0};   // the boundary half-edge
        FaceId lowestFace;
    };
    struct VertexPlan {
        std::size_t outgoingEnd{0};
        std::size_t fansEnd{0};
    };
    std::vector<HalfedgeId> outgoing;
    std::vector<Fan> fans;
    std::vector<VertexPlan> plans;
    std::vector<Index> copyOrigins;
    plans.reserve(touched.size());
    for (const VertexId v : touched) {
        const std::size_t outgoingBegin = outgoing.size();
        for (const HalfedgeId h : halfedgesAround(v)) {
            if (!boundaryAfter(h) || !boundaryAfter(opposite(h))) {
                outgoing.push_back(h);
            }
        }
        const std::size_t n = outgoing.size() - outgoingBegin;
        const std::size_t fansBegin = fans.size();
        for (std::size_t k = 0; k < n; ++k) {
            if (boundaryAfter(outgoing[outgoingBegin + k])) {
                fans.push_back({0, k, FaceId()});
            }
        }
        // a deleted face around v always leaves a gap at v, unless v loses every edge
        assert(n == 0 || fans.size() > fansBegin);
        const auto vertexFans = std::span(fans).subspan(fansBegin);
        for (std::size_t j = 0; j < vertexFans.size(); ++j) {
            Fan& fan = vertexFans[j];
            fan.first = (vertexFans[(j + vertexFans.size() - 1) % vertexFans.size()].last + 1) % n;
            // two neighbouring gaps would mean an edge without faces, which isn't kept
            assert(fan.first != fan.last);
            fan.lowestFace = face(outgoing[outgoingBegin + fan.first]);
            for (std::size_t k = fan.first; k != fan.last; k = (k + 1) % n) {
                fan.lowestFace = std::min(face(outgoing[outgoingBegin + k]), fan.lowestFace);
            }
        }
        std::ranges::sort(vertexFans, {}, &Fan::lowestFace);
        for (std::size_t j = 1; j < vertexFans.size(); ++j) {
            copyOrigins.push_back(v.index());
        }
        plans.push_back({outgoing.size(), fans.size()});
    }

    // every copy comes from a corner of a deleted face (at most three per face), so this can only fail for a
    // mesh close to the id limit of fitsMeshIds()
    assert(positions_.size() + copyOrigins.size() < cInvalidIndex);
    const std::size_t newSlots = positions_.size() + copyOrigins.size();
    DeleteResult result;
    result.splitOrigin.reserve(copyOrigins.size());
    sReserveForAppend(positions_, copyOrigins.size());
    sReserveForAppend(vertexHalfedge_, copyOrigins.size());
    sReserveForAppend(vertexDeleted_, copyOrigins.size());
    vertexProperties_.appendCopies(copyOrigins);

    // nothing below allocates
    for (const Index origin : copyOrigins) {
        positions_.push_back(positions_[origin]);
        vertexHalfedge_.emplace_back();
        vertexDeleted_.push_back(0);
        result.splitOrigin.emplace_back(origin);
    }
    for (const FaceId f : batch) {
        for (const HalfedgeId h : faceHalfedges(f)) {
            links_(h).face = FaceId();
        }
        faceDeleted_[f.index()] = 1;
        ++deletedFaces_;
    }
    for (const EdgeId e : deadEdges) {
        edgeDeleted_[e.index()] = 1;
        ++deletedEdges_;
    }
    auto nextCopy = static_cast<Index>(newSlots - copyOrigins.size());
    std::size_t outgoingBegin = 0;
    std::size_t fansBegin = 0;
    for (std::size_t i = 0; i < touched.size(); ++i) {
        const VertexId v = touched[i];
        const auto vertexOutgoing =
            std::span(outgoing).subspan(outgoingBegin, plans[i].outgoingEnd - outgoingBegin);
        const auto vertexFans = std::span(fans).subspan(fansBegin, plans[i].fansEnd - fansBegin);
        outgoingBegin = plans[i].outgoingEnd;
        fansBegin = plans[i].fansEnd;
        if (vertexOutgoing.empty()) {
            vertexDeleted_[v.index()] = 1;
            ++deletedVertices_;
            vertexHalfedge_[v.index()] = HalfedgeId();
            continue;
        }
        const std::size_t n = vertexOutgoing.size();
        for (const Fan& fan : vertexFans) {
            link_(opposite(vertexOutgoing[fan.first]), vertexOutgoing[fan.last]);
        }
        vertexHalfedge_[v.index()] = vertexOutgoing[vertexFans.front().last];
        for (const Fan& fan : vertexFans.subspan(1)) {
            const VertexId copy(nextCopy++);
            vertexHalfedge_[copy.index()] = vertexOutgoing[fan.last];
            for (std::size_t k = fan.first;; k = (k + 1) % n) {
                links_(opposite(vertexOutgoing[k])).to = copy;
                if (k == fan.last) {
                    break;
                }
            }
        }
    }
    return result;
}

GarbageMaps Mesh::garbageCollect() {
    assert(deletedCountsMatchFlags_());
    std::vector<Index> vertexMap;
    std::vector<Index> edgeMap;
    std::vector<Index> faceMap;
    const std::size_t vertices = sCompactionMap(vertexDeleted_, vertexMap);
    const std::size_t edges = sCompactionMap(edgeDeleted_, edgeMap);
    const std::size_t faces = sCompactionMap(faceDeleted_, faceMap);
    std::vector<Index> halfedgeMap(halfedges_.size(), cInvalidIndex);
    for (std::size_t h = 0; h < halfedges_.size(); ++h) {
        if (edgeMap[h / 2] != cInvalidIndex) {
            halfedgeMap[h] = 2 * edgeMap[h / 2] + static_cast<Index>(h & 1U);
        }
    }

    GarbageMaps maps{sTyped<VertexId>(vertexMap), sTyped<EdgeId>(edgeMap), sTyped<FaceId>(faceMap)};

    // live elements refer only to live ones (validate()), so the maps cover every link that is kept
    for (HalfedgeLinks& links : halfedges_) {
        links = {sMapped(links.to, vertexMap), sMapped(links.next, halfedgeMap),
                 sMapped(links.prev, halfedgeMap), sMapped(links.face, faceMap)};
    }
    for (HalfedgeId& h : vertexHalfedge_) {
        h = sMapped(h, halfedgeMap);
    }
    for (HalfedgeId& h : faceHalfedge_) {
        h = sMapped(h, halfedgeMap);
    }
    sCompact(halfedges_, halfedgeMap, 2 * edges);
    sCompact(vertexHalfedge_, vertexMap, vertices);
    sCompact(faceHalfedge_, faceMap, faces);
    sCompact(positions_, vertexMap, vertices);
    vertexProperties_.compact(vertexMap, vertices);
    halfedgeProperties_.compact(halfedgeMap, 2 * edges);
    edgeProperties_.compact(edgeMap, edges);
    faceProperties_.compact(faceMap, faces);
    vertexDeleted_.assign(vertices, 0);
    edgeDeleted_.assign(edges, 0);
    faceDeleted_.assign(faces, 0);
    deletedVertices_.reset();
    deletedEdges_.reset();
    deletedFaces_.reset();
    assert(validate(*this));
    return maps;
}

}  // namespace Geom
