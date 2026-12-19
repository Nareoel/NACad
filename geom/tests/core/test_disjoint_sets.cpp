#include "geom/core/DisjointSets.h"

#include <doctest/doctest.h>

TEST_CASE("DisjointSets starts with singletons and joins sets under their smallest element") {
    Geom::DisjointSets sets(6);
    for (std::size_t element = 0; element < 6; ++element) {
        CHECK(sets.find(element) == element);
    }
    sets.unite(4, 2);
    sets.unite(5, 4);
    CHECK(sets.find(5) == 2);
    CHECK(sets.find(4) == 2);
    sets.unite(3, 1);
    sets.unite(5, 3);
    for (const std::size_t element : {1, 2, 3, 4, 5}) {
        CHECK(sets.find(element) == 1);
    }
    CHECK(sets.find(0) == 0);
    sets.unite(2, 2);
    CHECK(sets.find(2) == 1);
}

TEST_CASE("DisjointSets compresses a long chain") {
    constexpr std::size_t cCount = 1000;
    Geom::DisjointSets sets(cCount);
    for (std::size_t element = cCount - 1; element > 0; --element) {
        sets.unite(element, element - 1);
    }
    CHECK(sets.find(cCount - 1) == 0);
    CHECK(sets.find(cCount / 2) == 0);
}
