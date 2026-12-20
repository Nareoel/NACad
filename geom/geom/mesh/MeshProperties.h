#pragma once

#include <cassert>
#include <concepts>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "geom/mesh/MeshIds.h"
#include "geom/core/Types.h"

namespace Geom {

class Mesh;

// a type a property can hold: a copyable object type, not bool (std::vector<bool> has no contiguous storage
// to hand out as a span; use std::uint8_t)
template <class T>
concept PropertyValue = std::is_object_v<T> && !std::is_const_v<T> && !std::is_volatile_v<T> &&
                        std::copy_constructible<T> && std::is_copy_assignable_v<T> && !std::same_as<T, bool>;

// a handle to one property of a Mesh: the number of its column, so it stays valid on copies of the mesh and
// after garbageCollect(). Default-constructed it is invalid
template <class Tag, PropertyValue T>
class Property {
   public:
    Property() = default;

    bool isValid() const { return slot_ != cInvalidIndex; }

   private:
    explicit Property(Index slot) : slot_(slot) {}
    friend class Mesh;

    Index slot_{cInvalidIndex};
};

template <class T>
using VertexProperty = Property<VertexTag, T>;
template <class T>
using HalfedgeProperty = Property<HalfedgeTag, T>;
template <class T>
using EdgeProperty = Property<EdgeTag, T>;
template <class T>
using FaceProperty = Property<FaceTag, T>;

// the values of one property, indexed by element id (deleted slots included); T is const for a const mesh.
// It points into the mesh's storage, so any call that adds or removes slots (deleteFaces() appending bowtie
// copies, garbageCollect()) or removes the property leaves it dangling
template <class Tag, class T>
class PropertyView {
   public:
    explicit PropertyView(std::span<T> values) : values_(values) {}

    T& operator[](Id<Tag> id) const {
        assert(id.isValid() && id.index() < values_.size());
        return values_[id.index()];
    }
    std::size_t size() const { return values_.size(); }
    std::span<T> values() const { return values_; }

   private:
    std::span<T> values_;
};

// the properties of one kind of element: named, typed columns of equal length (the slot count of the kind).
// Copying deep-copies every column. A removed column leaves an empty slot that is never reused, so a stale
// handle can't reach another property
class PropertyArrays {
   public:
    PropertyArrays() = default;
    PropertyArrays(const PropertyArrays& other);
    PropertyArrays& operator=(const PropertyArrays& other);
    PropertyArrays(PropertyArrays&&) noexcept = default;
    PropertyArrays& operator=(PropertyArrays&&) noexcept = default;
    ~PropertyArrays() = default;

    // the new column's slot, std::nullopt when the name is taken
    template <PropertyValue T>
    std::optional<Index> add(std::string name, std::size_t size, const T& init) {
        if (find_(name) != cInvalidIndex) {
            return std::nullopt;
        }
        columns_.push_back(std::make_unique<Column<T>>(std::move(name), std::vector<T>(size, init)));
        return static_cast<Index>(columns_.size() - 1);
    }
    // std::nullopt when there is no column of that name or it holds another type
    template <PropertyValue T>
    std::optional<Index> find(std::string_view name) const {
        const Index slot = find_(name);
        if (slot == cInvalidIndex || dynamic_cast<const Column<T>*>(columns_[slot].get()) == nullptr) {
            return std::nullopt;
        }
        return slot;
    }
    // does nothing when the slot is out of range or already removed
    template <PropertyValue T>
    void remove(Index slot) {
        if (slot >= columns_.size() || columns_[slot] == nullptr) {
            return;
        }
        static_cast<void>(column_<T>(slot));
        columns_[slot].reset();
    }
    template <PropertyValue T>
    std::vector<T>& values(Index slot) {
        return column_<T>(slot).values;
    }
    template <PropertyValue T>
    const std::vector<T>& values(Index slot) const {
        return column_<T>(slot).values;
    }

    // in the order they were added
    std::vector<std::string> names() const;
    // appends to every column a copy of its value at each of `slots`, in order
    void appendCopies(std::span<const Index> slots);
    // moves the value at old slot i to map[i] (map[i] <= i and increasing, cInvalidIndex drops it), then cuts
    // every column to `size`
    void compact(std::span<const Index> map, std::size_t size);

   private:
    struct ColumnBase {
        explicit ColumnBase(std::string name) : name(std::move(name)) {}
        ColumnBase(const ColumnBase&) = default;
        ColumnBase(ColumnBase&&) = delete;
        ColumnBase& operator=(const ColumnBase&) = delete;
        ColumnBase& operator=(ColumnBase&&) = delete;
        virtual ~ColumnBase() = default;

        virtual std::unique_ptr<ColumnBase> clone() const = 0;
        virtual void appendCopies(std::span<const Index> slots) = 0;
        virtual void compact(std::span<const Index> map, std::size_t size) = 0;

        std::string name;
    };

    template <class T>
    struct Column final : ColumnBase {
        Column(std::string name, std::vector<T> values)
            : ColumnBase(std::move(name)), values(std::move(values)) {}

        std::unique_ptr<ColumnBase> clone() const override { return std::make_unique<Column>(*this); }
        void appendCopies(std::span<const Index> slots) override {
            const std::size_t size = values.size();
            values.reserve(size + slots.size());
            for (const Index slot : slots) {
                assert(slot < size);
                values.push_back(values[slot]);
            }
        }
        void compact(std::span<const Index> map, std::size_t size) override {
            assert(map.size() == values.size() && size <= values.size());
            for (std::size_t i = 0; i < map.size(); ++i) {
                if (map[i] != cInvalidIndex && map[i] != i) {
                    values[map[i]] = std::move(values[i]);
                }
            }
            values.erase(values.begin() + static_cast<std::ptrdiff_t>(size), values.end());
        }

        std::vector<T> values;
    };

    // cInvalidIndex when no live column has that name
    Index find_(std::string_view name) const;
    // the column must be live and hold T (asserted in debug builds)
    template <class T>
    const Column<T>& column_(Index slot) const {
        assert(slot < columns_.size() && columns_[slot] != nullptr);
        assert(dynamic_cast<const Column<T>*>(columns_[slot].get()) != nullptr);
        return static_cast<const Column<T>&>(*columns_[slot]);
    }
    template <class T>
    Column<T>& column_(Index slot) {
        assert(slot < columns_.size() && columns_[slot] != nullptr);
        assert(dynamic_cast<Column<T>*>(columns_[slot].get()) != nullptr);
        return static_cast<Column<T>&>(*columns_[slot]);
    }

    std::vector<std::unique_ptr<ColumnBase>> columns_;
};

}  // namespace Geom
