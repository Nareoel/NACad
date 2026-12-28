#pragma once

#include <cstddef>
#include <iterator>
#include <ranges>
#include <type_traits>

#include "geom/mesh/MeshIds.h"
#include "geom/core/Types.h"

namespace Geom {

class Mesh;

/// Walks the live ids below a slot count in increasing order, skipping deleted slots.
///
/// `MeshT` is always Mesh; it is a parameter only so that Mesh can return these ranges before it is complete.
template <class IdT, class MeshT = Mesh>
class ElementIterator {
   public:
    // NOLINTBEGIN(readability-identifier-naming): names required by the standard iterator concepts
    using value_type = IdT;
    using difference_type = std::ptrdiff_t;
    using iterator_concept = std::forward_iterator_tag;
    // NOLINTEND(readability-identifier-naming)

    ElementIterator() = default;
    ElementIterator(const MeshT* mesh, Index index, Index count) : mesh_(mesh), index_(index), count_(count) {
        skipDeleted_();
    }

    IdT operator*() const { return IdT(index_); }
    ElementIterator& operator++() {
        ++index_;
        skipDeleted_();
        return *this;
    }
    ElementIterator operator++(int) {
        const ElementIterator old = *this;
        ++*this;
        return old;
    }

    friend bool operator==(const ElementIterator& a, const ElementIterator& b) {
        return a.index_ == b.index_;
    }
    friend bool operator==(const ElementIterator& it, std::default_sentinel_t) {
        return it.index_ == it.count_;
    }

   private:
    void skipDeleted_() {
        while (index_ != count_ && mesh_->isDeleted(IdT(index_))) {
            ++index_;
        }
    }

    const MeshT* mesh_{nullptr};
    Index index_{0};
    Index count_{0};
};

/// The live elements of one kind, in id order.
///
/// It is a borrowed view: iterators stay valid after the range object is gone. Slots the mesh gains after the
/// range was made aren't visited.
///
/// \pre The mesh outlives the range and its iterators, and garbageCollect() isn't called while they are in
///     use.
template <class IdT, class MeshT = Mesh>
class ElementRange : public std::ranges::view_interface<ElementRange<IdT, MeshT>> {
   public:
    ElementRange() = default;
    ElementRange(const MeshT& mesh, Index slotCount) : mesh_(&mesh), slotCount_(slotCount) {}

    ElementIterator<IdT, MeshT> begin() const { return {mesh_, 0, slotCount_}; }
    std::default_sentinel_t end() const { return {}; }

   private:
    const MeshT* mesh_{nullptr};
    Index slotCount_{0};
};

/// Walks the outgoing half-edges of a vertex counter-clockwise, `h -> opposite(prev(h))`.
///
/// It starts at `halfedge(v)`, so a boundary vertex starts with its outgoing boundary half-edge. An isolated
/// vertex gives nothing. Per half-edge h it yields, depending on `IdT`:
/// - HalfedgeId: h itself.
/// - VertexId: `to(h)`.
/// - EdgeId: `edge(h)`.
/// - FaceId: `face(h)`. The boundary half-edge is skipped, so a boundary vertex yields valence - 1 faces.
///
/// `MeshT` is always Mesh, see ElementIterator.
///
/// \pre The mesh passes validate().
template <class IdT, class MeshT = Mesh>
class VertexRingIterator {
   public:
    // NOLINTBEGIN(readability-identifier-naming): names required by the standard iterator concepts
    using value_type = IdT;
    using difference_type = std::ptrdiff_t;
    using iterator_concept = std::forward_iterator_tag;
    // NOLINTEND(readability-identifier-naming)

    VertexRingIterator() = default;
    VertexRingIterator(const MeshT* mesh, HalfedgeId start) : mesh_(mesh), start_(start), current_(start) {
        skipBoundary_();
    }

    IdT operator*() const {
        if constexpr (std::is_same_v<IdT, HalfedgeId>) {
            return current_;
        } else if constexpr (std::is_same_v<IdT, VertexId>) {
            return mesh_->to(current_);
        } else if constexpr (std::is_same_v<IdT, EdgeId>) {
            return MeshT::edge(current_);
        } else {
            static_assert(std::is_same_v<IdT, FaceId>);
            return mesh_->face(current_);
        }
    }
    VertexRingIterator& operator++() {
        step_();
        skipBoundary_();
        return *this;
    }
    VertexRingIterator operator++(int) {
        const VertexRingIterator old = *this;
        ++*this;
        return old;
    }

    // within one lap only the first position hasn't started, and the end is back at the start
    friend bool operator==(const VertexRingIterator& a, const VertexRingIterator& b) {
        return a.current_ == b.current_ && a.started_ == b.started_;
    }
    friend bool operator==(const VertexRingIterator& it, std::default_sentinel_t) { return it.atEnd_(); }

   private:
    bool atEnd_() const { return !current_.isValid() || (started_ && current_ == start_); }
    void step_() {
        current_ = MeshT::opposite(mesh_->prev(current_));
        started_ = true;
    }
    void skipBoundary_() {
        if constexpr (std::is_same_v<IdT, FaceId>) {
            while (!atEnd_() && mesh_->isBoundary(current_)) {
                step_();
            }
        }
    }

    const MeshT* mesh_{nullptr};
    HalfedgeId start_;
    HalfedgeId current_;
    bool started_{false};
};

/// One lap around a vertex, see VertexRingIterator.
///
/// It is a borrowed view: iterators stay valid after the range object is gone.
///
/// \pre The mesh outlives the range and its iterators, and its topology doesn't change while they are in use.
template <class IdT, class MeshT = Mesh>
class VertexRing : public std::ranges::view_interface<VertexRing<IdT, MeshT>> {
   public:
    VertexRing() = default;
    VertexRing(const MeshT& mesh, HalfedgeId start) : mesh_(&mesh), start_(start) {}

    VertexRingIterator<IdT, MeshT> begin() const { return {mesh_, start_}; }
    std::default_sentinel_t end() const { return {}; }

   private:
    const MeshT* mesh_{nullptr};
    HalfedgeId start_;
};

}  // namespace Geom

// NOLINTBEGIN(readability-identifier-naming): specialisations of a standard variable template
template <class IdT, class MeshT>
inline constexpr bool std::ranges::enable_borrowed_range<Geom::ElementRange<IdT, MeshT>> = true;

template <class IdT, class MeshT>
inline constexpr bool std::ranges::enable_borrowed_range<Geom::VertexRing<IdT, MeshT>> = true;
// NOLINTEND(readability-identifier-naming)
