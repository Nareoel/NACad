#include "geom/core/DisjointSets.h"

#include <algorithm>
#include <numeric>

namespace Geom {

DisjointSets::DisjointSets(std::size_t count) : parent_(count) {
    std::iota(parent_.begin(), parent_.end(), std::size_t{0});
}

std::size_t DisjointSets::find(std::size_t element) {
    while (parent_[element] != element) {
        parent_[element] = parent_[parent_[element]];
        element = parent_[element];
    }
    return element;
}

void DisjointSets::unite(std::size_t a, std::size_t b) {
    const auto rootA = find(a);
    const auto rootB = find(b);
    parent_[std::max(rootA, rootB)] = std::min(rootA, rootB);
}

}  // namespace Geom
