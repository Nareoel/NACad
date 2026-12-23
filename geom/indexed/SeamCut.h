#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom {

// an edge that was cut open: the faces on one side use `original`, the faces on the other use `copy`, which
// sits exactly at the same positions; when only one end was split, the other end is the same in both
struct CutSeam {
    std::array<Index, 2> original;
    std::array<Index, 2> copy;
};

// splits vertices of a mesh one by one, keeping the faces around every vertex up to date. Expects valid
// indices and no repeated index within a face. Every `blocked` span must be sorted ascending.
class SeamCutter {
   public:
    explicit SeamCutter(IndexedMesh mesh);

    const IndexedMesh& mesh() const;
    IndexedMesh takeMesh();

    // ascending
    std::vector<Index> facesWithEdge(Index a, Index b) const;

    // the faces that use `vertex` and can be reached from `start` around it through edges with exactly two
    // faces, never entering a face of `blocked`; ascending
    std::vector<Index> fan(Index vertex, std::span<const Index> start, std::span<const Index> blocked = {});

    // gives `vertex` a new copy in the faces of fan(vertex, start, blocked); returns the copy, or `vertex`
    // itself when no face of `start` uses it
    Index splitVertex(Index vertex, std::span<const Index> start, std::span<const Index> blocked = {});

    // splits both ends of edge (a, b) for the faces reachable from `start`
    CutSeam cutEdge(Index a, Index b, std::span<const Index> start, std::span<const Index> blocked = {});

   private:
    // the faces of edge (a, b) when it has exactly two
    std::optional<std::array<Index, 2>> twoFacesOfEdge_(Index a, Index b) const;
    const std::vector<Index>& shorterFaceList_(Index a, Index b) const;
    void nextEpoch_();

    IndexedMesh mesh_;
    std::vector<std::vector<Index>> facesOfVertex_;  // ascending
    // a face is reached in the current fan() call when its stamp equals epoch_
    std::vector<std::uint32_t> reachedStamp_;
    std::uint32_t epoch_{0};
};

}  // namespace Geom
