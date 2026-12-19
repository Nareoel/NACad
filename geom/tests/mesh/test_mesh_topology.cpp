#include "geom/mesh/MeshTopology.h"
#include "geom/mesh/MeshBuild.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

Geom::Mesh sMesh(const Geom::IndexedMesh& input) {
    auto result = Geom::buildMesh(input);
    REQUIRE(result.has_value());
    return std::move(result->mesh);
}

// an open cylinder: a ring of four quads between the squares 0..3 (z = 0) and 4..7 (z = 1)
Geom::IndexedMesh sTube() {
    Geom::IndexedMesh mesh;
    for (int z = 0; z < 2; ++z) {
        mesh.positions.emplace_back(0, 0, z);
        mesh.positions.emplace_back(1, 0, z);
        mesh.positions.emplace_back(1, 1, z);
        mesh.positions.emplace_back(0, 1, z);
    }
    for (Geom::Index k = 0; k < 4; ++k) {
        const Geom::Index a = k;
        const Geom::Index b = (k + 1) % 4;
        mesh.triangles.push_back({a, b, b + 4});
        mesh.triangles.push_back({a, b + 4, a + 4});
    }
    return mesh;
}

struct Topology {
    std::int64_t euler{0};
    std::size_t components{0};
    std::size_t boundaryLoops{0};
    std::size_t isolated{0};
};

Topology sTopology(const Geom::IndexedMesh& input) {
    const auto mesh = sMesh(input);
    return {Geom::eulerCharacteristic(mesh), Geom::componentCount(mesh), Geom::boundaryLoopCount(mesh),
            Geom::isolatedVertexCount(mesh)};
}

}  // namespace

TEST_CASE("mesh topology of small meshes") {
    auto cubeWithOrphans = TestMeshes::unitCubeFan();
    cubeWithOrphans.positions.insert(cubeWithOrphans.positions.end(),
                                     {Geom::Vec3(5, 5, 5), Geom::Vec3(6, 6, 6)});
    const std::vector<std::tuple<std::string, Geom::IndexedMesh, Topology>> cases{
        {"empty", {}, {0, 0, 0, 0}},
        {"points", BrokenMeshes::pointsOnX({0.0, 1.0}), {0, 0, 0, 2}},
        {"tetrahedron", TestMeshes::unitTetrahedron(), {2, 1, 0, 0}},
        {"cube", TestMeshes::unitCubeSymmetric(), {2, 1, 0, 0}},
        {"cube with two orphans", cubeWithOrphans, {2, 1, 0, 2}},
        {"triangle", TestMeshes::triangleStrip(1), {1, 1, 1, 0}},
        {"sheet", TestMeshes::flatSheet(), {1, 1, 1, 0}},
        {"tube", sTube(), {0, 1, 2, 0}},
        {"bowtie, split", BrokenMeshes::bowtie(), {2, 2, 2, 0}},
        {"two tetrahedra sharing a vertex, split", BrokenMeshes::twoTetsSharingVertex(), {4, 2, 0, 0}}};
    for (const auto& [name, input, expected] : cases) {
        CAPTURE(name);
        const auto actual = sTopology(input);
        CHECK(actual.euler == expected.euler);
        CHECK(actual.components == expected.components);
        CHECK(actual.boundaryLoops == expected.boundaryLoops);
        CHECK(actual.isolated == expected.isolated);
    }
}

TEST_CASE("componentCount counts interleaved pieces once each") {
    // vertices 0, 2, 4 and 1, 3, 5
    const Geom::IndexedMesh input{BrokenMeshes::momentCurvePoints(6), {{0, 2, 4}, {1, 3, 5}}};
    const auto mesh = sMesh(input);
    CHECK(Geom::componentCount(mesh) == 2);
    CHECK(Geom::boundaryLoopCount(mesh) == 2);
    CHECK(Geom::eulerCharacteristic(mesh) == 2);
}
