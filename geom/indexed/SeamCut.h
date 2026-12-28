#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/core/Types.h"

namespace Geom {

/// An edge that was cut open.
///
/// The faces on one side use `original`, the faces on the other side use `copy`, which sits exactly at the
/// same positions. When only one end was split, the other end is the same in both. The names only tell the
/// sides apart: a vertex of `original` may itself be a copy that another cut made.
struct CutSeam {
    std::array<Index, 2> original;
    std::array<Index, 2> copy;
};

/// Splits vertices of a mesh one by one, keeping the faces around every vertex up to date.
///
/// \pre The mesh has valid indices and no repeated index within a face. Every `blocked` span is sorted
///     ascending.
class SeamCutter {
   public:
    explicit SeamCutter(IndexedMesh mesh);

    const IndexedMesh& mesh() const;
    /// Moves the mesh out; the cutter must not be used afterwards.
    IndexedMesh takeMesh();

    /// The faces that use both vertices, ascending.
    std::vector<Index> facesWithEdge(Index a, Index b) const;

    /// The faces around `vertex` that can be reached from `start`, ascending.
    ///
    /// The walk crosses edges with exactly two faces only and never enters a face of `blocked`. Faces of
    /// `start` that don't use `vertex` are ignored.
    std::vector<Index> fan(Index vertex, std::span<const Index> start, std::span<const Index> blocked = {});

    /// Gives `vertex` a new copy in the faces of `fan(vertex, start, blocked)`.
    ///
    /// \return The copy, or `vertex` itself when no face of `start` uses it.
    Index splitVertex(Index vertex, std::span<const Index> start, std::span<const Index> blocked = {});

    /// Splits both ends of edge (a, b) for the faces reachable from `start`, `a` first, see splitVertex().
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
