#pragma once

#include <cstddef>
#include <vector>

namespace Geom {

/// Union-find over the elements 0 .. count - 1.
///
/// The root of a set is always its smallest element, so results don't depend on the order of unite() calls.
class DisjointSets {
   public:
    explicit DisjointSets(std::size_t count);

    std::size_t find(std::size_t element);
    void unite(std::size_t a, std::size_t b);

   private:
    std::vector<std::size_t> parent_;
};

}  // namespace Geom
