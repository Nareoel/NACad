#include "geom/mesh/MeshProperties.h"
#include "geom/mesh/Mesh.h"
#include "geom/mesh/MeshBuild.h"
#include "geom/mesh/MeshValidate.h"
#include "mesh/MeshTestUtil.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using MeshTestUtil::meshOf;

using Geom::EdgeId;
using Geom::FaceId;
using Geom::HalfedgeId;
using Geom::Index;
using Geom::Mesh;
using Geom::VertexId;
using Names = std::vector<std::string>;

template <class T>
concept VertexPropertyType = requires(Mesh& mesh) { mesh.addVertexProperty<T>("p"); };

static_assert(VertexPropertyType<int> && VertexPropertyType<std::uint8_t> && VertexPropertyType<std::string>);
// std::vector<bool> can't hand out its values as a span
static_assert(!VertexPropertyType<bool>);
static_assert(!VertexPropertyType<const int> && !VertexPropertyType<int&>);
// views point into the mesh, so they can't be taken from a temporary one
template <class MeshT>
concept PropertyFrom =
    requires(MeshT&& mesh) { std::forward<MeshT>(mesh).property(Geom::VertexProperty<int>()); };
static_assert(PropertyFrom<Mesh&> && PropertyFrom<const Mesh&>);
static_assert(!PropertyFrom<Mesh> && !PropertyFrom<const Mesh>);
static_assert(std::is_same_v<decltype(std::declval<const Mesh&>().property(Geom::VertexProperty<int>())),
                             Geom::PropertyView<Geom::VertexTag, const int>>);
static_assert(std::is_same_v<decltype(std::declval<Mesh&>().property(Geom::FaceProperty<double>())),
                             Geom::PropertyView<Geom::FaceTag, double>>);

// value v of a vertex property: 10 v
Geom::VertexProperty<int> sNumberVertices(Mesh& mesh, const std::string& name) {
    const auto handle = mesh.addVertexProperty<int>(name);
    REQUIRE(handle.has_value());
    auto values = mesh.property(*handle);
    for (const VertexId v : mesh.vertices()) {
        values[v] = static_cast<int>(10 * v.index());
    }
    return *handle;
}

}  // namespace

TEST_CASE("properties are added, found, removed and added again by name") {
    auto mesh = meshOf(TestMeshes::unitTetrahedron());
    const auto weight = mesh.addVertexProperty<double>("weight", 0.5);
    REQUIRE(weight.has_value());
    CHECK(weight->isValid());
    CHECK(!Geom::VertexProperty<double>().isValid());
    CHECK(mesh.property(*weight).size() == 4);
    CHECK(mesh.property(*weight)[VertexId(3)] == 0.5);

    // the name is taken, whatever the type
    CHECK(!mesh.addVertexProperty<double>("weight").has_value());
    CHECK(!mesh.addVertexProperty<int>("weight").has_value());
    // but per kind
    CHECK(mesh.addFaceProperty<double>("weight").has_value());

    const auto found = mesh.findVertexProperty<double>("weight");
    REQUIRE(found.has_value());
    mesh.property(*found)[VertexId(1)] = 2.0;
    CHECK(mesh.property(*weight)[VertexId(1)] == 2.0);
    CHECK(!mesh.findVertexProperty<float>("weight").has_value());
    CHECK(!mesh.findVertexProperty<double>("height").has_value());
    CHECK(!mesh.findEdgeProperty<double>("weight").has_value());

    mesh.removeProperty(*weight);
    CHECK(!mesh.findVertexProperty<double>("weight").has_value());
    CHECK(mesh.vertexPropertyNames().empty());
    CHECK(mesh.facePropertyNames() == Names{"weight"});

    const auto again = mesh.addVertexProperty<int>("weight", 7);
    REQUIRE(again.has_value());
    CHECK(mesh.property(*again)[VertexId(0)] == 7);
    CHECK(mesh.findVertexProperty<int>("weight").has_value());
    CHECK(mesh.vertexPropertyNames() == Names{"weight"});
}

TEST_CASE("each kind has its own properties sized to its slots, names in the order added") {
    auto mesh = meshOf(TestMeshes::triangleStrip(2));
    const auto a = mesh.addVertexProperty<int>("a");
    const auto b = mesh.addVertexProperty<std::string>("b", "x");
    const auto h = mesh.addHalfedgeProperty<float>("h", 1.5F);
    const auto e = mesh.addEdgeProperty<std::uint8_t>("e", 1);
    const auto f = mesh.addFaceProperty<std::vector<int>>("f", {1, 2});
    REQUIRE((a && b && h && e && f));
    CHECK(mesh.vertexPropertyNames() == Names{"a", "b"});
    CHECK(mesh.halfedgePropertyNames() == Names{"h"});
    CHECK(mesh.edgePropertyNames() == Names{"e"});
    CHECK(mesh.facePropertyNames() == Names{"f"});
    CHECK(mesh.property(*a).size() == 4);
    CHECK(mesh.property(*a)[VertexId(2)] == 0);
    CHECK(mesh.property(*b)[VertexId(2)] == "x");
    CHECK(mesh.property(*h).size() == 10);
    CHECK(mesh.property(*h)[HalfedgeId(9)] == 1.5F);
    CHECK(mesh.property(*e).size() == 5);
    CHECK(mesh.property(*e)[EdgeId(4)] == 1);
    CHECK(mesh.property(*f).size() == 2);
    CHECK(mesh.property(*f)[FaceId(1)] == std::vector<int>{1, 2});
    const Mesh& constMesh = mesh;
    CHECK(constMesh.property(*f).values().size() == 2);

    // a removed slot isn't reused: the names keep their order
    mesh.removeProperty(*a);
    CHECK(mesh.addVertexProperty<int>("c").has_value());
    CHECK(mesh.vertexPropertyNames() == Names{"b", "c"});
    CHECK(mesh.property(*b)[VertexId(0)] == "x");
    mesh.removeProperty(*h);
    mesh.removeProperty(*e);
    mesh.removeProperty(*f);
    CHECK(mesh.halfedgePropertyNames().empty());
    CHECK(mesh.edgePropertyNames().empty());
    CHECK(mesh.facePropertyNames().empty());
}

TEST_CASE("copies of a mesh have independent properties that the same handles reach") {
    auto mesh = meshOf(TestMeshes::unitTetrahedron());
    const auto numbers = sNumberVertices(mesh, "numbers");
    const auto label = mesh.addFaceProperty<std::string>("label", "face");
    REQUIRE(label.has_value());

    auto copy = mesh;
    copy.property(numbers)[VertexId(2)] = -1;
    copy.property(*label)[FaceId(0)] = "changed";
    CHECK(mesh.property(numbers)[VertexId(2)] == 20);
    CHECK(mesh.property(*label)[FaceId(0)] == "face");
    CHECK(copy.property(numbers)[VertexId(3)] == 30);

    Mesh assigned;
    assigned = copy;
    CHECK(assigned.property(numbers)[VertexId(2)] == -1);
    assigned = mesh;
    CHECK(assigned.property(numbers)[VertexId(2)] == 20);
    copy.removeProperty(numbers);
    CHECK(mesh.findVertexProperty<int>("numbers").has_value());
    CHECK(assigned.vertexPropertyNames() == Names{"numbers"});

    const Mesh moved = std::move(assigned);
    CHECK(moved.property(*label)[FaceId(3)] == "face");
}

TEST_CASE("bowtie copies take their original's vertex property values") {
    auto mesh = meshOf(TestMeshes::flatSheet());
    const auto numbers = sNumberVertices(mesh, "numbers");
    const auto tag = mesh.addFaceProperty<int>("tag", 3);
    REQUIRE(tag.has_value());
    const auto result = mesh.deleteFace(FaceId(3));
    REQUIRE(Geom::validate(mesh).has_value());
    REQUIRE(result.splitOrigin.size() == 2);
    const auto values = mesh.property(numbers);
    CHECK(values.size() == 11);
    CHECK(values[VertexId(9)] == 10);
    CHECK(values[VertexId(10)] == 50);
    CHECK(values[VertexId(1)] == 10);
    // deletion only flags: the other kinds keep their size
    CHECK(mesh.property(*tag).size() == 8);
    CHECK(mesh.vertexPropertyNames() == Names{"numbers"});
    CHECK(mesh.facePropertyNames() == Names{"tag"});
}

TEST_CASE("garbageCollect compacts the properties of every kind") {
    auto mesh = meshOf(TestMeshes::flatSheet());
    const auto numbers = sNumberVertices(mesh, "numbers");
    const auto halfedgeIds = mesh.addHalfedgeProperty<Index>("halfedge ids");
    const auto edgeIds = mesh.addEdgeProperty<Index>("edge ids");
    const auto faceIds = mesh.addFaceProperty<Index>("face ids");
    REQUIRE((halfedgeIds && edgeIds && faceIds));
    for (const HalfedgeId h : mesh.halfedges()) {
        mesh.property(*halfedgeIds)[h] = h.index();
    }
    for (const EdgeId e : mesh.edges()) {
        mesh.property(*edgeIds)[e] = e.index();
    }
    for (const FaceId f : mesh.faces()) {
        mesh.property(*faceIds)[f] = f.index();
    }
    mesh.deleteFaces(std::vector{FaceId(2), FaceId(3)});
    REQUIRE(Geom::validate(mesh).has_value());
    const auto names = std::pair(mesh.vertexPropertyNames(), mesh.facePropertyNames());
    const auto maps = mesh.garbageCollect();
    CHECK(std::pair(mesh.vertexPropertyNames(), mesh.facePropertyNames()) == names);
    CHECK(mesh.halfedgePropertyNames() == Names{"halfedge ids"});
    CHECK(mesh.edgePropertyNames() == Names{"edge ids"});

    // each value moved with its element: the property holds the old id
    CHECK(mesh.property(numbers).size() == 8);
    CHECK(mesh.property(*halfedgeIds).size() == 26);
    CHECK(mesh.property(*edgeIds).size() == 13);
    CHECK(mesh.property(*faceIds).size() == 6);
    for (Index v = 0; v < maps.vertex.size(); ++v) {
        if (maps.vertex[v].isValid()) {
            CHECK(mesh.property(numbers)[maps.vertex[v]] == static_cast<int>(10 * v));
        }
    }
    for (Index e = 0; e < maps.edge.size(); ++e) {
        if (maps.edge[e].isValid()) {
            CHECK(mesh.property(*edgeIds)[maps.edge[e]] == e);
            CHECK(mesh.property(*halfedgeIds)[maps.halfedge(HalfedgeId(2 * e + 1))] == 2 * e + 1);
        }
    }
    CHECK(mesh.property(*faceIds)[FaceId(2)] == 4);
    CHECK(mesh.property(numbers)[VertexId(2)] == 30);
}

TEST_CASE("removing a property twice, or through an invalid handle, does nothing") {
    auto mesh = meshOf(TestMeshes::unitTetrahedron());
    const auto a = mesh.addVertexProperty<int>("a");
    const auto b = mesh.addVertexProperty<int>("b", 4);
    REQUIRE((a && b));
    mesh.removeProperty(*a);
    mesh.removeProperty(*a);
    mesh.removeProperty(Geom::VertexProperty<int>());
    mesh.removeProperty(Geom::FaceProperty<int>());
    CHECK(mesh.vertexPropertyNames() == Names{"b"});
    CHECK(mesh.property(*b)[VertexId(3)] == 4);
}

TEST_CASE("handles that don't refer to a live property of their type are refused in every build") {
    auto mesh = meshOf(TestMeshes::unitTetrahedron());
    const auto a = mesh.addVertexProperty<int>("a", 1);
    const auto b = mesh.addVertexProperty<double>("b", 2.0);
    REQUIRE((a && b));
    CHECK(mesh.hasProperty(*a));
    CHECK(mesh.hasProperty(*b));
    const Mesh& constMesh = mesh;
    const auto checkRefused = [&mesh, &constMesh](auto handle) {
        CHECK(!mesh.hasProperty(handle));
        CHECK(mesh.property(handle).size() == 0);
        CHECK(mesh.property(handle).values().empty());
        CHECK(constMesh.property(handle).size() == 0);
        mesh.removeProperty(handle);
    };

    SUBCASE("default-constructed") {
        checkRefused(Geom::VertexProperty<int>());
        checkRefused(Geom::EdgeProperty<std::string>());
    }
    SUBCASE("removed") {
        mesh.removeProperty(*a);
        checkRefused(*a);
    }
    SUBCASE("another mesh: a slot this mesh doesn't have") {
        auto other = meshOf(TestMeshes::unitTetrahedron());
        REQUIRE(other.addVertexProperty<int>("x").has_value());
        REQUIRE(other.addVertexProperty<int>("y").has_value());
        const auto z = other.addVertexProperty<int>("z");
        REQUIRE(z.has_value());
        checkRefused(*z);
    }
    SUBCASE("another mesh: a column of another type in that slot") {
        auto other = meshOf(TestMeshes::unitCubeFan());
        const auto x = other.addVertexProperty<std::string>("x", "eight");
        REQUIRE(x.has_value());
        checkRefused(*x);
        // its own mesh still has it
        CHECK(other.hasProperty(*x));
        CHECK(other.property(*x)[VertexId(7)] == "eight");
    }
    SUBCASE("the same slot read as another type") {
        auto other = meshOf(TestMeshes::unitTetrahedron());
        REQUIRE(other.addVertexProperty<int>("x").has_value());
        const auto y = other.addVertexProperty<float>("y");
        REQUIRE(y.has_value());
        checkRefused(*y);
    }
    // the live properties are untouched
    CHECK(mesh.hasProperty(*b));
    CHECK(mesh.property(*b)[VertexId(3)] == 2.0);
    CHECK(mesh.vertexPropertyNames().back() == "b");
}

TEST_CASE("a handle from another mesh with the same type in its slot reaches this mesh's property") {
    auto mesh = meshOf(TestMeshes::unitTetrahedron());
    auto other = meshOf(TestMeshes::unitCubeFan());
    const auto mine = mesh.addVertexProperty<int>("mine", 4);
    const auto theirs = other.addVertexProperty<int>("theirs", 8);
    REQUIRE((mine && theirs));
    CHECK(mesh.hasProperty(*theirs));
    CHECK(mesh.property(*theirs).size() == 4);
    CHECK(mesh.property(*theirs)[VertexId(0)] == 4);
}

TEST_CASE("garbageCollect after removing a middle property keeps the others and their handles") {
    auto mesh = meshOf(TestMeshes::flatSheet());
    const auto first = sNumberVertices(mesh, "first");
    const auto middle = mesh.addVertexProperty<double>("middle", 1.0);
    const auto last = mesh.addVertexProperty<std::string>("last", "x");
    REQUIRE((middle && last));
    mesh.property(*last)[VertexId(3)] = "three";
    mesh.removeProperty(*middle);
    mesh.deleteFaces(std::vector{FaceId(2), FaceId(3)});
    REQUIRE(Geom::validate(mesh).has_value());
    mesh.garbageCollect();
    CHECK(mesh.vertexPropertyNames() == Names{"first", "last"});
    CHECK(mesh.property(first).size() == 8);
    CHECK(mesh.property(*last).size() == 8);
    // old v3 is v2 now
    CHECK(mesh.property(first)[VertexId(2)] == 30);
    CHECK(mesh.property(*last)[VertexId(2)] == "three");
    CHECK(mesh.property(*last)[VertexId(3)] == "x");
    CHECK(!mesh.findVertexProperty<double>("middle").has_value());
}
