#pragma once

#include <algorithm>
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

/// A type a property can hold: a copyable object type, not `bool`.
///
/// `std::vector<bool>` has no contiguous storage to hand out as a span; use `std::uint8_t`.
template <class T>
concept PropertyValue = std::is_object_v<T> && !std::is_const_v<T> && !std::is_volatile_v<T> &&
                        std::copy_constructible<T> && std::is_copy_assignable_v<T> && !std::same_as<T, bool>;

/// A handle to one property of a Mesh; default-constructed it is invalid.
///
/// It is the number of the property's column, so it stays valid on copies of the mesh and after
/// garbageCollect(). Mesh checks a handle by slot and type only, so a handle from another mesh works on a
/// mesh that has a column of the same type in that slot.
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

/// The values of one property, indexed by element id (deleted slots included).
///
/// `T` is const for a const mesh. The view points into the mesh's storage, so it dangles after any call that
/// adds or removes slots (deleteFaces() appending vertex copies, garbageCollect()) or removes the property.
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

/// The properties of one kind of element: named, typed columns of equal length, the slot count of the kind.
///
/// Copying copies every column. A removed column leaves an empty slot that is never reused, so a stale handle
/// can't reach another property. Lookup by name is linear. Both are fine because properties are few and
/// long-lived.
class PropertyArrays {
   public:
    PropertyArrays() = default;
    PropertyArrays(const PropertyArrays& other);
    PropertyArrays& operator=(const PropertyArrays& other);
    PropertyArrays(PropertyArrays&&) noexcept = default;
    PropertyArrays& operator=(PropertyArrays&&) noexcept = default;
    ~PropertyArrays() = default;

    /// Adds a column of `size` values.
    ///
    /// \return The new column's slot, or `std::nullopt` when the name is taken.
    template <PropertyValue T>
    std::optional<Index> add(std::string name, std::size_t size, const T& init) {
        if (find_(name) != cInvalidIndex) {
            return std::nullopt;
        }
        columns_.push_back(std::make_unique<Column<T>>(std::move(name), std::vector<T>(size, init)));
        return static_cast<Index>(columns_.size() - 1);
    }
    /// The slot of the column with that name.
    ///
    /// \return `std::nullopt` when there is no such column or it holds another type.
    template <PropertyValue T>
    std::optional<Index> find(std::string_view name) const {
        const Index slot = find_(name);
        if (!has<T>(slot)) {
            return std::nullopt;
        }
        return slot;
    }
    /// Whether the slot holds a live column of type T.
    template <PropertyValue T>
    bool has(Index slot) const {
        return column_<T>(slot) != nullptr;
    }
    /// Removes the column; does nothing unless has<T>(slot).
    template <PropertyValue T>
    void remove(Index slot) {
        if (has<T>(slot)) {
            columns_[slot].reset();
        }
    }
    /// The column's values; empty unless has<T>(slot).
    template <PropertyValue T>
    std::span<T> values(Index slot) {
        auto* column = const_cast<Column<T>*>(std::as_const(*this).column_<T>(slot));
        return column != nullptr ? std::span<T>(column->values) : std::span<T>();
    }
    template <PropertyValue T>
    std::span<const T> values(Index slot) const {
        const auto* column = column_<T>(slot);
        return column != nullptr ? std::span<const T>(column->values) : std::span<const T>();
    }

    /// The names of the live columns, in the order they were added.
    std::vector<std::string> names() const;
    /// Appends to every column a copy of its value at each of `slots`, in order.
    ///
    /// Every column is reserved before any grows, so a failed reservation changes nothing. Allocation failure
    /// isn't recovered from, though, and copying a value such as a `std::string` may allocate too.
    void appendCopies(std::span<const Index> slots);
    /// Moves the value at old slot i to `map[i]`, then cuts every column to `size`.
    ///
    /// \param map One entry per old slot: cInvalidIndex drops the value, the others increase and are <= i.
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
        virtual void reserveForAppend(std::size_t extra) = 0;
        virtual void appendCopies(std::span<const Index> slots) = 0;
        virtual void compact(std::span<const Index> map, std::size_t size) = 0;

        std::string name;
    };

    template <class T>
    struct Column final : ColumnBase {
        Column(std::string name, std::vector<T> values)
            : ColumnBase(std::move(name)), values(std::move(values)) {}

        std::unique_ptr<ColumnBase> clone() const override { return std::make_unique<Column>(*this); }
        // the capacity at least doubles, so appending a few values per call stays amortised O(1) (a plain
        // reserve(size + extra) would make one-at-a-time deletion quadratic)
        void reserveForAppend(std::size_t extra) override {
            const std::size_t needed = values.size() + extra;
            if (needed > values.capacity()) {
                values.reserve(std::max(needed, 2 * values.capacity()));
            }
        }
        void appendCopies(std::span<const Index> slots) override {
            [[maybe_unused]] const std::size_t size = values.size();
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
    // nullptr unless the slot holds a live column of type T
    template <class T>
    const Column<T>* column_(Index slot) const {
        if (slot >= columns_.size() || columns_[slot] == nullptr) {
            return nullptr;
        }
        return dynamic_cast<const Column<T>*>(columns_[slot].get());
    }

    std::vector<std::unique_ptr<ColumnBase>> columns_;
};

}  // namespace Geom
