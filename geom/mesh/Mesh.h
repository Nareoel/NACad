#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "geom/mesh/MeshIds.h"
#include "geom/mesh/MeshProperties.h"
#include "geom/mesh/MeshRanges.h"
#include "geom/core/Types.h"

namespace Geom {

struct IndexedMesh;
struct MeshBuild;
struct BuildError;

/// What Mesh::deleteFaces() changed besides deleting.
struct DeleteResult {
    /// Per copy of a split vertex the vertex it was split off: copy k has the id vertex slot count before the
    /// call + k.
    std::vector<VertexId> splitOrigin;
};

/// Per element kind the map old id -> new id, invalid for a removed element.
struct GarbageMaps {
    std::vector<VertexId> vertex;
    std::vector<EdgeId> edge;
    std::vector<FaceId> face;

    /// The new id of an old half-edge: `2 edge[h / 2] + (h & 1)`, or invalid when it was removed.
    HalfedgeId halfedge(HalfedgeId h) const;
};

/// An index-based half-edge mesh of triangles, built by buildMesh() (MeshBuild.h).
///
/// - Half-edges come in pairs: `opposite(h) = h ^ 1` and `edge(h) = h >> 1`.
/// - A boundary half-edge has no face, and next/prev link the boundary half-edges into loops.
/// - A boundary vertex's halfedge() is its outgoing boundary half-edge; an isolated vertex has none.
/// - Deleting faces only flags elements: their slots stay until garbageCollect() removes them and renumbers.
///   Live elements never refer to deleted ones.
/// - Positions are a fixed member that callers may change; other per-element data goes in properties. The
///   topology changes only through deleteFaces() and garbageCollect().
///
/// It is a value type: a copy is deep, and a moved-from mesh is empty and valid.
///
/// \pre Ids passed to any member are valid and in range (asserted in debug builds).
class Mesh {
   public:
    /// An empty mesh, which is valid; only buildMesh() makes non-empty ones.
    Mesh() = default;

    /// \name Counts of live elements
    /// \{
    std::size_t vertexCount() const {
        return vertexSlotCount() - deletedCount_(deletedVertices_, vertexDeleted_);
    }
    std::size_t halfedgeCount() const { return 2 * edgeCount(); }
    std::size_t edgeCount() const { return edgeSlotCount() - deletedCount_(deletedEdges_, edgeDeleted_); }
    std::size_t faceCount() const { return faceSlotCount() - deletedCount_(deletedFaces_, faceDeleted_); }
    /// \}

    /// \name Counts of stored slots
    /// Deleted elements included: the bound for ids and the size of scratch arrays indexed by id.
    /// \{
    std::size_t vertexSlotCount() const { return positions_.size(); }
    std::size_t halfedgeSlotCount() const { return halfedges_.size(); }
    std::size_t edgeSlotCount() const { return halfedges_.size() / 2; }
    std::size_t faceSlotCount() const { return faceHalfedge_.size(); }
    /// \}

    bool isDeleted(VertexId v) const {
        assert(v.isValid() && v.index() < vertexDeleted_.size());
        return vertexDeleted_[v.index()] != 0;
    }
    /// A half-edge is deleted with its edge.
    bool isDeleted(HalfedgeId h) const { return isDeleted(edge(h)); }
    bool isDeleted(EdgeId e) const {
        assert(e.isValid() && e.index() < edgeDeleted_.size());
        return edgeDeleted_[e.index()] != 0;
    }
    bool isDeleted(FaceId f) const {
        assert(f.isValid() && f.index() < faceDeleted_.size());
        return faceDeleted_[f.index()] != 0;
    }
    /// Whether any slot is deleted, so garbageCollect() would renumber.
    bool hasGarbage() const {
        return vertexCount() != vertexSlotCount() || edgeCount() != edgeSlotCount() ||
               faceCount() != faceSlotCount();
    }

    /// \name Live elements
    /// The live ids in increasing order (MeshRanges.h). The mesh must outlive the range, so a temporary mesh
    /// is refused.
    /// \{
    // the casts are safe: the slot counts stay below cInvalidIndex (fitsMeshIds())
    ElementRange<VertexId> vertices() const& { return {*this, static_cast<Index>(vertexSlotCount())}; }
    ElementRange<HalfedgeId> halfedges() const& { return {*this, static_cast<Index>(halfedgeSlotCount())}; }
    ElementRange<EdgeId> edges() const& { return {*this, static_cast<Index>(edgeSlotCount())}; }
    ElementRange<FaceId> faces() const& { return {*this, static_cast<Index>(faceSlotCount())}; }
    ElementRange<VertexId> vertices() const&& = delete;
    ElementRange<HalfedgeId> halfedges() const&& = delete;
    ElementRange<EdgeId> edges() const&& = delete;
    ElementRange<FaceId> faces() const&& = delete;
    /// \}

    VertexId to(HalfedgeId h) const { return links_(h).to; }
    VertexId from(HalfedgeId h) const { return links_(opposite(h)).to; }
    HalfedgeId next(HalfedgeId h) const { return links_(h).next; }
    HalfedgeId prev(HalfedgeId h) const { return links_(h).prev; }
    /// Invalid for a boundary half-edge.
    FaceId face(HalfedgeId h) const { return links_(h).face; }

    static HalfedgeId opposite(HalfedgeId h) {
        assert(h.isValid());
        return HalfedgeId(h.index() ^ 1U);
    }
    static EdgeId edge(HalfedgeId h) {
        assert(h.isValid());
        return EdgeId(h.index() >> 1U);
    }
    /// Half-edge `2 e + side` of the edge.
    ///
    /// \param side 0 or 1.
    static HalfedgeId halfedge(EdgeId e, unsigned side) {
        assert(e.isValid() && side < 2);
        return HalfedgeId(2 * e.index() + side);
    }
    /// An outgoing half-edge: the boundary one for a boundary vertex, invalid for an isolated one.
    HalfedgeId halfedge(VertexId v) const {
        assert(v.isValid() && v.index() < vertexHalfedge_.size());
        return vertexHalfedge_[v.index()];
    }
    /// The half-edge from corner 0 to corner 1 of the input triangle.
    HalfedgeId halfedge(FaceId f) const {
        assert(f.isValid() && f.index() < faceHalfedge_.size());
        return faceHalfedge_[f.index()];
    }

    bool isBoundary(HalfedgeId h) const { return !face(h).isValid(); }
    /// False for an isolated vertex.
    bool isBoundary(VertexId v) const;
    /// Whether either half is a boundary half-edge.
    bool isBoundary(EdgeId e) const;
    bool isIsolated(VertexId v) const { return !halfedge(v).isValid(); }

    /// \name Rings around a vertex
    /// Counter-clockwise from `halfedge(v)`, so the boundary half-edge comes first; empty for an isolated
    /// vertex (see VertexRingIterator). The mesh must outlive the range, so a temporary mesh is refused.
    /// \{
    VertexRing<HalfedgeId> halfedgesAround(VertexId v) const& { return {*this, halfedge(v)}; }
    VertexRing<VertexId> verticesAround(VertexId v) const& { return {*this, halfedge(v)}; }
    VertexRing<EdgeId> edgesAround(VertexId v) const& { return {*this, halfedge(v)}; }
    /// Skips the boundary gap, so a boundary vertex has `valence(v) - 1` faces.
    VertexRing<FaceId> facesAround(VertexId v) const& { return {*this, halfedge(v)}; }
    VertexRing<HalfedgeId> halfedgesAround(VertexId v) const&& = delete;
    VertexRing<VertexId> verticesAround(VertexId v) const&& = delete;
    VertexRing<EdgeId> edgesAround(VertexId v) const&& = delete;
    VertexRing<FaceId> facesAround(VertexId v) const&& = delete;
    /// \}

    /// The number of outgoing half-edges; 0 for an isolated vertex.
    std::size_t valence(VertexId v) const;

    /// The half-edges of the face, `halfedge(f)` first; half-edge k runs from corner k to corner k + 1.
    std::array<HalfedgeId, 3> faceHalfedges(FaceId f) const;
    /// The corners of the face; corner k is `from(faceHalfedges(f)[k])`.
    std::array<VertexId, 3> faceVertices(FaceId f) const;
    /// The neighbouring faces; neighbour k is across half-edge k, invalid across a boundary edge.
    std::array<FaceId, 3> faceNeighbours(FaceId f) const;

    const Vec3& position(VertexId v) const {
        assert(v.isValid() && v.index() < positions_.size());
        return positions_[v.index()];
    }
    Vec3& position(VertexId v) {
        assert(v.isValid() && v.index() < positions_.size());
        return positions_[v.index()];
    }
    /// One position per vertex slot, deleted ones included.
    ///
    /// deleteFaces() and garbageCollect() may leave the span dangling.
    std::span<const Vec3> positions() const { return positions_; }
    std::span<Vec3> positions() { return positions_; }

    /// Deletes the faces as one batch.
    ///
    /// - The result doesn't depend on the order of `faces`; repeats and already deleted faces are skipped.
    /// - Edges left without a face and vertices left without an edge are deleted too. Vertices isolated
    ///   before stay.
    /// - A vertex left with several fans is split: the fan with the lowest face keeps it, and every other fan
    ///   gets an appended copy with the same position and vertex properties. Copies are in vertex order, then
    ///   by lowest face.
    ///
    /// It takes O((B + ring sizes) log B) for B faces, so deleting one face per call stays cheap.
    ///
    /// \pre The mesh passes validate(); it still does afterwards.
    DeleteResult deleteFaces(std::span<const FaceId> faces);
    DeleteResult deleteFace(FaceId f) { return deleteFaces(std::span<const FaceId>(&f, 1)); }
    /// Removes the deleted slots, so afterwards the slot counts equal the live counts.
    ///
    /// The live elements and their property values keep their order. Every id, range, iterator and
    /// PropertyView taken before is stale; property handles stay valid.
    ///
    /// \pre The mesh passes validate().
    GarbageMaps garbageCollect();

    /// \name Properties
    /// Named, typed values per vertex, half-edge, edge or face, one per slot.
    ///
    /// - Handles stay valid on copies of the mesh (which copy the values) and after garbageCollect() (which
    ///   compacts them), until removeProperty(). Hold handles, never pointers or references into the values.
    /// - The vertex copies deleteFaces() makes get their original's values.
    /// - Lifetime rule: properties are only for long-lived data that must survive edits, garbage collection
    ///   and copies, such as a selection. Whoever adds a property removes it. Scratch data of an algorithm
    ///   goes in a local `std::vector` sized by the slot count instead.
    /// \{

    /// Adds a property with every value set to `init`.
    ///
    /// \return `std::nullopt` when a property of this element kind already has the name.
    template <PropertyValue T>
    std::optional<VertexProperty<T>> addVertexProperty(std::string name, const T& init = T{}) {
        return addProperty_<VertexTag>(std::move(name), init);
    }
    template <PropertyValue T>
    std::optional<HalfedgeProperty<T>> addHalfedgeProperty(std::string name, const T& init = T{}) {
        return addProperty_<HalfedgeTag>(std::move(name), init);
    }
    template <PropertyValue T>
    std::optional<EdgeProperty<T>> addEdgeProperty(std::string name, const T& init = T{}) {
        return addProperty_<EdgeTag>(std::move(name), init);
    }
    template <PropertyValue T>
    std::optional<FaceProperty<T>> addFaceProperty(std::string name, const T& init = T{}) {
        return addProperty_<FaceTag>(std::move(name), init);
    }
    /// Finds a property by name.
    ///
    /// \return `std::nullopt` when it is missing or holds another type.
    template <PropertyValue T>
    std::optional<VertexProperty<T>> findVertexProperty(std::string_view name) const {
        return findProperty_<VertexTag, T>(name);
    }
    template <PropertyValue T>
    std::optional<HalfedgeProperty<T>> findHalfedgeProperty(std::string_view name) const {
        return findProperty_<HalfedgeTag, T>(name);
    }
    template <PropertyValue T>
    std::optional<EdgeProperty<T>> findEdgeProperty(std::string_view name) const {
        return findProperty_<EdgeTag, T>(name);
    }
    template <PropertyValue T>
    std::optional<FaceProperty<T>> findFaceProperty(std::string_view name) const {
        return findProperty_<FaceTag, T>(name);
    }
    /// Whether the handle's slot holds a live property of its type.
    ///
    /// False for a default-constructed handle or a removed property. A handle from another mesh is checked
    /// only by slot and type.
    template <class Tag, PropertyValue T>
    bool hasProperty(Property<Tag, T> handle) const {
        return properties_<Tag>().template has<T>(handle.slot_);
    }
    /// Removes the property; does nothing unless hasProperty(handle).
    template <class Tag, PropertyValue T>
    void removeProperty(Property<Tag, T> handle) {
        properties_<Tag>().template remove<T>(handle.slot_);
    }
    /// The values of the property; an empty view (size 0) unless hasProperty(handle).
    ///
    /// The view points into the mesh, so a temporary mesh is refused.
    template <class Tag, PropertyValue T>
    PropertyView<Tag, T> property(Property<Tag, T> handle) & {
        return PropertyView<Tag, T>(properties_<Tag>().template values<T>(handle.slot_));
    }
    template <class Tag, PropertyValue T>
    PropertyView<Tag, const T> property(Property<Tag, T> handle) const& {
        return PropertyView<Tag, const T>(properties_<Tag>().template values<T>(handle.slot_));
    }
    template <class Tag, PropertyValue T>
    PropertyView<Tag, T> property(Property<Tag, T> handle) && = delete;
    template <class Tag, PropertyValue T>
    PropertyView<Tag, const T> property(Property<Tag, T> handle) const&& = delete;
    /// The names of the properties, in the order they were added.
    std::vector<std::string> vertexPropertyNames() const { return vertexProperties_.names(); }
    std::vector<std::string> halfedgePropertyNames() const { return halfedgeProperties_.names(); }
    std::vector<std::string> edgePropertyNames() const { return edgeProperties_.names(); }
    std::vector<std::string> facePropertyNames() const { return faceProperties_.names(); }
    /// \}

   private:
    struct HalfedgeLinks {
        VertexId to;
        HalfedgeId next;
        HalfedgeId prev;
        FaceId face;
    };
    static_assert(sizeof(HalfedgeLinks) == 16);

    // the only way to a non-empty mesh: buildMesh() computes the links and moves them in here
    Mesh(std::vector<HalfedgeLinks> halfedges, std::vector<HalfedgeId> vertexHalfedge,
         std::vector<HalfedgeId> faceHalfedge, std::vector<Vec3> positions);

    friend std::expected<MeshBuild, BuildError> buildMesh(IndexedMesh input);
    // overwrites single links, so the validate() tests can corrupt a mesh
    friend struct MeshTestAccess;

    const HalfedgeLinks& links_(HalfedgeId h) const {
        assert(h.isValid() && h.index() < halfedges_.size());
        return halfedges_[h.index()];
    }
    HalfedgeLinks& links_(HalfedgeId h) {
        assert(h.isValid() && h.index() < halfedges_.size());
        return halfedges_[h.index()];
    }
    void link_(HalfedgeId h, HalfedgeId next) {
        links_(h).next = next;
        links_(next).prev = h;
    }
    // empty flags mean no deleted elements, whatever the count (a self-move may empty the vectors but keeps
    // the counts)
    static std::size_t deletedCount_(std::size_t count, const std::vector<std::uint8_t>& flags) {
        return flags.empty() ? 0 : count;
    }
    // debug check: every deleted count equals the number of its set flags
    bool deletedCountsMatchFlags_() const;

    template <class Tag>
    PropertyArrays& properties_() {
        return const_cast<PropertyArrays&>(std::as_const(*this).properties_<Tag>());
    }
    template <class Tag>
    const PropertyArrays& properties_() const {
        if constexpr (std::is_same_v<Tag, VertexTag>) {
            return vertexProperties_;
        } else if constexpr (std::is_same_v<Tag, HalfedgeTag>) {
            return halfedgeProperties_;
        } else if constexpr (std::is_same_v<Tag, EdgeTag>) {
            return edgeProperties_;
        } else {
            static_assert(std::is_same_v<Tag, FaceTag>);
            return faceProperties_;
        }
    }
    template <class Tag>
    std::size_t slotCount_() const {
        if constexpr (std::is_same_v<Tag, VertexTag>) {
            return vertexSlotCount();
        } else if constexpr (std::is_same_v<Tag, HalfedgeTag>) {
            return halfedgeSlotCount();
        } else if constexpr (std::is_same_v<Tag, EdgeTag>) {
            return edgeSlotCount();
        } else {
            static_assert(std::is_same_v<Tag, FaceTag>);
            return faceSlotCount();
        }
    }
    template <class Tag, class T>
    std::optional<Property<Tag, T>> addProperty_(std::string name, const T& init) {
        const auto slot = properties_<Tag>().add(std::move(name), slotCount_<Tag>(), init);
        return slot ? std::optional(Property<Tag, T>(*slot)) : std::nullopt;
    }
    template <class Tag, class T>
    std::optional<Property<Tag, T>> findProperty_(std::string_view name) const {
        const auto slot = properties_<Tag>().template find<T>(name);
        return slot ? std::optional(Property<Tag, T>(*slot)) : std::nullopt;
    }

    std::vector<HalfedgeLinks> halfedges_;
    std::vector<HalfedgeId> vertexHalfedge_;
    std::vector<HalfedgeId> faceHalfedge_;
    std::vector<Vec3> positions_;
    // 1 = deleted, one per slot
    std::vector<std::uint8_t> vertexDeleted_;
    std::vector<std::uint8_t> edgeDeleted_;
    std::vector<std::uint8_t> faceDeleted_;
    // the number of set flags. A move leaves the source at 0, as it leaves the source's vectors empty, so a
    // moved-from mesh is an empty, valid mesh
    class DeletedCount {
       public:
        DeletedCount() = default;
        DeletedCount(const DeletedCount&) = default;
        DeletedCount& operator=(const DeletedCount&) = default;
        DeletedCount(DeletedCount&& other) noexcept : value_(std::exchange(other.value_, 0)) {}
        DeletedCount& operator=(DeletedCount&& other) noexcept {
            value_ = std::exchange(other.value_, 0);
            return *this;
        }
        ~DeletedCount() = default;

        operator std::size_t() const { return value_; }
        DeletedCount& operator++() {
            ++value_;
            return *this;
        }
        void reset() { value_ = 0; }

       private:
        std::size_t value_{0};
    };
    DeletedCount deletedVertices_;
    DeletedCount deletedEdges_;
    DeletedCount deletedFaces_;
    PropertyArrays vertexProperties_;
    PropertyArrays halfedgeProperties_;
    PropertyArrays edgeProperties_;
    PropertyArrays faceProperties_;
};

}  // namespace Geom
