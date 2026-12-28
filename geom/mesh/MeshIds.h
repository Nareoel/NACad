#pragma once

#include <compare>
#include <cstddef>
#include <functional>
#include <iosfwd>

#include "geom/core/Types.h"

namespace Geom {

/// A typed index of one kind of mesh element; default-constructed it is invalid.
template <class Tag>
class Id {
   public:
    constexpr Id() = default;
    constexpr explicit Id(Index index) : index_(index) {}

    constexpr Index index() const { return index_; }
    constexpr bool isValid() const { return index_ != cInvalidIndex; }

    friend constexpr auto operator<=>(Id, Id) = default;

   private:
    Index index_{cInvalidIndex};
};

struct VertexTag;
struct HalfedgeTag;
struct EdgeTag;
struct FaceTag;

using VertexId = Id<VertexTag>;
using HalfedgeId = Id<HalfedgeTag>;
using EdgeId = Id<EdgeTag>;
using FaceId = Id<FaceTag>;

/// Prints an id as `v3`, `h7`, `e2` or `f0`; an invalid one as `v-`, `h-`, `e-` or `f-`.
std::ostream& operator<<(std::ostream& out, VertexId id);
std::ostream& operator<<(std::ostream& out, HalfedgeId id);
std::ostream& operator<<(std::ostream& out, EdgeId id);
std::ostream& operator<<(std::ostream& out, FaceId id);

}  // namespace Geom

template <class Tag>
struct std::hash<Geom::Id<Tag>> {
    std::size_t operator()(Geom::Id<Tag> id) const noexcept { return std::hash<Geom::Index>{}(id.index()); }
};
