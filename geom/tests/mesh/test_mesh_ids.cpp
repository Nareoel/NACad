#include "geom/mesh/MeshIds.h"
#include "geom/mesh/Mesh.h"

#include <doctest/doctest.h>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_set>

namespace {

template <class T>
std::string sPrinted(T value) {
    std::ostringstream out;
    out << value;
    return out.str();
}

}  // namespace

TEST_CASE("an Id default-constructs to invalid and keeps its index") {
    constexpr Geom::VertexId cInvalid;
    static_assert(!cInvalid.isValid());
    static_assert(cInvalid.index() == Geom::cInvalidIndex);
    constexpr Geom::VertexId cThree(3);
    static_assert(cThree.isValid());
    static_assert(cThree.index() == 3);
    static_assert(!std::is_convertible_v<Geom::Index, Geom::VertexId>);
    static_assert(!std::is_same_v<Geom::VertexId, Geom::FaceId>);
    CHECK(Geom::FaceId(0).isValid());
}

TEST_CASE("Ids compare by index") {
    CHECK(Geom::HalfedgeId(2) == Geom::HalfedgeId(2));
    CHECK(Geom::HalfedgeId(2) != Geom::HalfedgeId(3));
    CHECK(Geom::HalfedgeId(2) < Geom::HalfedgeId(3));
    CHECK(Geom::HalfedgeId(4) > Geom::HalfedgeId(3));
    // invalid sorts last
    CHECK(Geom::HalfedgeId(3) < Geom::HalfedgeId());
}

TEST_CASE("Ids work as keys of unordered containers") {
    std::unordered_set<Geom::EdgeId> edges{Geom::EdgeId(1), Geom::EdgeId(5), Geom::EdgeId(1)};
    CHECK(edges.size() == 2);
    CHECK(edges.contains(Geom::EdgeId(5)));
    CHECK(!edges.contains(Geom::EdgeId()));
    CHECK(std::hash<Geom::EdgeId>{}(Geom::EdgeId(7)) == std::hash<Geom::Index>{}(7));
}

TEST_CASE("Ids print with a letter for their kind") {
    CHECK(sPrinted(Geom::VertexId(3)) == "v3");
    CHECK(sPrinted(Geom::HalfedgeId(7)) == "h7");
    CHECK(sPrinted(Geom::EdgeId(2)) == "e2");
    CHECK(sPrinted(Geom::FaceId(0)) == "f0");
    CHECK(sPrinted(Geom::VertexId()) == "v-");
    CHECK(sPrinted(Geom::HalfedgeId()) == "h-");
    CHECK(sPrinted(Geom::EdgeId()) == "e-");
    CHECK(sPrinted(Geom::FaceId()) == "f-");
}

TEST_CASE("half-edge ids pair up per edge") {
    using Geom::EdgeId;
    using Geom::HalfedgeId;
    using Geom::Mesh;
    CHECK(Mesh::opposite(HalfedgeId(6)) == HalfedgeId(7));
    CHECK(Mesh::opposite(HalfedgeId(7)) == HalfedgeId(6));
    CHECK(Mesh::edge(HalfedgeId(6)) == EdgeId(3));
    CHECK(Mesh::edge(HalfedgeId(7)) == EdgeId(3));
    CHECK(Mesh::halfedge(EdgeId(3), 0) == HalfedgeId(6));
    CHECK(Mesh::halfedge(EdgeId(3), 1) == HalfedgeId(7));
    CHECK(Mesh::halfedge(EdgeId(0), 1) == HalfedgeId(1));
}
