#include "geom/mesh/MeshProperties.h"

namespace Geom {

PropertyArrays::PropertyArrays(const PropertyArrays& other) {
    columns_.reserve(other.columns_.size());
    for (const auto& column : other.columns_) {
        columns_.push_back(column != nullptr ? column->clone() : nullptr);
    }
}

PropertyArrays& PropertyArrays::operator=(const PropertyArrays& other) {
    if (this != &other) {
        PropertyArrays copy(other);
        *this = std::move(copy);
    }
    return *this;
}

std::vector<std::string> PropertyArrays::names() const {
    std::vector<std::string> result;
    for (const auto& column : columns_) {
        if (column != nullptr) {
            result.push_back(column->name);
        }
    }
    return result;
}

void PropertyArrays::appendCopies(std::span<const Index> slots) {
    for (const auto& column : columns_) {
        if (column != nullptr) {
            column->reserveForAppend(slots.size());
        }
    }
    for (const auto& column : columns_) {
        if (column != nullptr) {
            column->appendCopies(slots);
        }
    }
}

void PropertyArrays::compact(std::span<const Index> map, std::size_t size) {
    for (const auto& column : columns_) {
        if (column != nullptr) {
            column->compact(map, size);
        }
    }
}

Index PropertyArrays::find_(std::string_view name) const {
    for (std::size_t slot = 0; slot < columns_.size(); ++slot) {
        if (columns_[slot] != nullptr && columns_[slot]->name == name) {
            return static_cast<Index>(slot);
        }
    }
    return cInvalidIndex;
}

}  // namespace Geom
