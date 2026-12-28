#include "geom/indexed/SeamCut.h"

#include <algorithm>
#include <cassert>
#include <utility>

namespace Geom {

namespace {

bool sUses(const Triangle& triangle, Index vertex) {
    return triangle[0] == vertex || triangle[1] == vertex || triangle[2] == vertex;
}

}  // namespace

SeamCutter::SeamCutter(IndexedMesh mesh)
    : mesh_(std::move(mesh)),
      facesOfVertex_(mesh_.positions.size()),
      reachedStamp_(mesh_.triangles.size(), 0) {
    for (std::size_t face = 0; face < mesh_.triangles.size(); ++face) {
        for (const Index vertex : mesh_.triangles[face]) {
            facesOfVertex_[vertex].push_back(static_cast<Index>(face));
        }
    }
}

const IndexedMesh& SeamCutter::mesh() const { return mesh_; }

IndexedMesh SeamCutter::takeMesh() {
    facesOfVertex_.clear();
    reachedStamp_.clear();
    return std::move(mesh_);
}

const std::vector<Index>& SeamCutter::shorterFaceList_(Index a, Index b) const {
    const auto& facesOfA = facesOfVertex_[a];
    const auto& facesOfB = facesOfVertex_[b];
    return facesOfA.size() <= facesOfB.size() ? facesOfA : facesOfB;
}

std::vector<Index> SeamCutter::facesWithEdge(Index a, Index b) const {
    std::vector<Index> faces;
    for (const Index face : shorterFaceList_(a, b)) {
        if (sUses(mesh_.triangles[face], a) && sUses(mesh_.triangles[face], b)) {
            faces.push_back(face);
        }
    }
    return faces;
}

std::optional<std::array<Index, 2>> SeamCutter::twoFacesOfEdge_(Index a, Index b) const {
    std::array<Index, 2> faces{};
    std::size_t count = 0;
    for (const Index face : shorterFaceList_(a, b)) {
        if (sUses(mesh_.triangles[face], a) && sUses(mesh_.triangles[face], b)) {
            if (count == 2) {
                return std::nullopt;
            }
            faces[count++] = face;
        }
    }
    return count == 2 ? std::optional(faces) : std::nullopt;
}

void SeamCutter::nextEpoch_() {
    if (++epoch_ == 0) {
        std::ranges::fill(reachedStamp_, 0);
        epoch_ = 1;
    }
}

// a walk over the faces around `vertex`. The stamps mark reached faces without clearing a set per call, and
// an edge's faces are looked up in the shorter face list of its two ends
std::vector<Index> SeamCutter::fan(Index vertex, std::span<const Index> start,
                                   std::span<const Index> blocked) {
    assert(std::ranges::is_sorted(blocked));
    nextEpoch_();
    std::vector<Index> reached;
    for (const Index face : start) {
        if (reachedStamp_[face] != epoch_ && sUses(mesh_.triangles[face], vertex)) {
            reachedStamp_[face] = epoch_;
            reached.push_back(face);
        }
    }
    for (std::size_t next = 0; next < reached.size(); ++next) {
        const Triangle triangle = mesh_.triangles[reached[next]];
        for (const Index other : triangle) {
            if (other == vertex) {
                continue;
            }
            const auto faces = twoFacesOfEdge_(vertex, other);
            if (!faces) {
                continue;
            }
            for (const Index face : *faces) {
                if (reachedStamp_[face] != epoch_ && !std::ranges::binary_search(blocked, face)) {
                    reachedStamp_[face] = epoch_;
                    reached.push_back(face);
                }
            }
        }
    }
    std::ranges::sort(reached);
    return reached;
}

Index SeamCutter::splitVertex(Index vertex, std::span<const Index> start, std::span<const Index> blocked) {
    auto reached = fan(vertex, start, blocked);
    if (reached.empty()) {
        return vertex;
    }
    const auto copy = static_cast<Index>(mesh_.positions.size());
    const Vec3 position = mesh_.positions[vertex];
    mesh_.positions.push_back(position);
    for (const Index face : reached) {
        std::ranges::replace(mesh_.triangles[face], vertex, copy);
    }
    std::erase_if(facesOfVertex_[vertex],
                  [&reached](Index face) { return std::ranges::binary_search(reached, face); });
    facesOfVertex_.push_back(std::move(reached));
    return copy;
}

CutSeam SeamCutter::cutEdge(Index a, Index b, std::span<const Index> start, std::span<const Index> blocked) {
    const Index aCopy = splitVertex(a, start, blocked);
    const Index bCopy = splitVertex(b, start, blocked);
    return {{a, b}, {aCopy, bCopy}};
}

}  // namespace Geom
