#include "geom/indexed/Normals.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <cmath>
#include <numbers>
#include <numeric>
#include <vector>

namespace {

const double cInvSqrt3 = 1.0 / std::sqrt(3.0);
const double cInvSqrt6 = 1.0 / std::sqrt(6.0);

void sCheckVec(const Geom::Vec3& actual, const Geom::Vec3& expected) {
    for (int i = 0; i < 3; ++i) {
        CAPTURE(i);
        CHECK(actual[i] == doctest::Approx(expected[i]).epsilon(1e-12));
    }
}

double sSum(const std::vector<double>& values) { return std::accumulate(values.begin(), values.end(), 0.0); }

// the cube's corner normal points away from the cube center
Geom::Vec3 sCubeCornerNormal(const Geom::Vec3& position) {
    return (position - Geom::Vec3::Constant(0.5)).cwiseSign() * cInvSqrt3;
}

Geom::IndexedMesh sScaled(Geom::IndexedMesh mesh, double scale) {
    for (auto& position : mesh.positions) {
        position *= scale;
    }
    return mesh;
}

}  // namespace

TEST_CASE("crossProduct is twice the area along the face normal") {
    const auto mesh = TestMeshes::unitTetrahedron();
    CHECK(Geom::crossProduct(mesh, mesh.triangles[0]) == Geom::Vec3(0, 0, -1));
    CHECK(Geom::crossProduct(mesh, mesh.triangles[3]) == Geom::Vec3(1, 1, 1));
    CHECK(Geom::crossProduct(mesh, {0, 0, 1}) == Geom::Vec3::Zero());
}

TEST_CASE("face areas and normals of the unit tetrahedron") {
    const auto mesh = TestMeshes::unitTetrahedron();
    const auto areas = Geom::faceAreas(mesh);
    const auto normals = Geom::faceNormals(mesh);
    REQUIRE(areas.has_value());
    REQUIRE(normals.has_value());
    REQUIRE(areas->size() == 4);
    REQUIRE(normals->size() == 4);

    const double expectedAreas[] = {0.5, 0.5, 0.5, std::sqrt(3.0) / 2.0};
    const Geom::Vec3 expectedNormals[] = {Geom::Vec3(0, 0, -1), Geom::Vec3(0, -1, 0), Geom::Vec3(-1, 0, 0),
                                          Geom::Vec3(1, 1, 1) * cInvSqrt3};
    for (std::size_t face = 0; face < 4; ++face) {
        CAPTURE(face);
        CHECK((*areas)[face] == doctest::Approx(expectedAreas[face]).epsilon(1e-12));
        sCheckVec((*normals)[face], expectedNormals[face]);
    }
    CHECK(sSum(*areas) == doctest::Approx(1.5 + std::sqrt(3.0) / 2.0).epsilon(1e-12));
}

TEST_CASE("face areas and normals of the regular tetrahedron") {
    const auto mesh = TestMeshes::regularTetrahedron();
    const auto areas = Geom::faceAreas(mesh);
    const auto normals = Geom::faceNormals(mesh);
    REQUIRE(areas.has_value());
    REQUIRE(normals.has_value());
    for (std::size_t face = 0; face < mesh.triangles.size(); ++face) {
        CAPTURE(face);
        // edge length 2 sqrt(2), so area sqrt(3) / 4 * 8
        CHECK((*areas)[face] == doctest::Approx(2.0 * std::sqrt(3.0)).epsilon(1e-12));
        // the normal of a face is minus the direction to the opposite corner
        Geom::Vec3 centroid = Geom::Vec3::Zero();
        for (const auto index : mesh.triangles[face]) {
            centroid += mesh.positions[index];
        }
        sCheckVec((*normals)[face], centroid.normalized());
    }
}

TEST_CASE("face areas and normals of both cube triangulations") {
    for (const auto& mesh : {TestMeshes::unitCubeFan(), TestMeshes::unitCubeSymmetric()}) {
        const auto areas = Geom::faceAreas(mesh);
        const auto normals = Geom::faceNormals(mesh);
        REQUIRE(areas.has_value());
        REQUIRE(normals.has_value());
        REQUIRE(areas->size() == 12);
        CHECK(sSum(*areas) == doctest::Approx(6.0).epsilon(1e-12));
        for (std::size_t face = 0; face < 12; ++face) {
            CAPTURE(face);
            CHECK((*areas)[face] == doctest::Approx(0.5).epsilon(1e-12));
            const Geom::Vec3& normal = (*normals)[face];
            // a unit axis: one coordinate is +-1, the others 0
            CHECK(normal.cwiseAbs().maxCoeff() == doctest::Approx(1.0).epsilon(1e-12));
            CHECK(normal.cwiseAbs().sum() == doctest::Approx(1.0).epsilon(1e-12));
            // outward: points away from the cube center
            Geom::Vec3 centroid = Geom::Vec3::Zero();
            for (const auto index : mesh.triangles[face]) {
                centroid += mesh.positions[index] / 3.0;
            }
            CHECK(normal.dot(centroid - Geom::Vec3::Constant(0.5)) > 0.0);
        }
    }
}

TEST_CASE("degenerate triangles have zero area and a zero normal") {
    const Geom::IndexedMesh mesh{{Geom::Vec3(0, 0, 0), Geom::Vec3(1, 1, 1), Geom::Vec3(2, 2, 2)},
                                 {{0, 1, 2}, {0, 0, 1}, {2, 2, 2}}};
    const auto areas = Geom::faceAreas(mesh);
    const auto normals = Geom::faceNormals(mesh);
    REQUIRE(areas.has_value());
    REQUIRE(normals.has_value());
    for (std::size_t face = 0; face < 3; ++face) {
        CAPTURE(face);
        CHECK((*areas)[face] == 0.0);
        CHECK((*normals)[face] == Geom::Vec3::Zero());
    }
}

TEST_CASE("triangleNormal is the face normal of the triangle through three points") {
    using Geom::Vec3;
    CHECK(Geom::triangleNormal(Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(0, 1, 0)) == Vec3(0, 0, 1));
    CHECK(Geom::triangleNormal(Vec3(0, 0, 0), Vec3(0, 1, 0), Vec3(1, 0, 0)) == Vec3(0, 0, -1));
    CHECK(Geom::triangleNormal(Vec3(0, 0, 0), Vec3(1, 1, 1), Vec3(2, 2, 2)) == Vec3::Zero());
    CHECK(Geom::triangleNormal(Vec3(1, 1, 1), Vec3(1, 1, 1), Vec3(1, 1, 1)) == Vec3::Zero());
    sCheckVec(Geom::triangleNormal(Vec3(0, 0, 0), Vec3(1e-100, 0, 0), Vec3(0, 0, 1e-100)), Vec3(0, -1, 0));
    // faceNormals() gives exactly this for every face
    const auto mesh = TestMeshes::unitCubeSymmetric();
    const auto normals = Geom::faceNormals(mesh);
    REQUIRE(normals.has_value());
    for (std::size_t face = 0; face < mesh.triangles.size(); ++face) {
        const auto& [a, b, c] = mesh.triangles[face];
        CHECK((*normals)[face] ==
              Geom::triangleNormal(mesh.positions[a], mesh.positions[b], mesh.positions[c]));
    }
}

TEST_CASE("a tiny triangle still gets a unit normal") {
    // edges of 1e-100 give a cross product of ~1e-200, where normalized() loses its unit length
    const auto mesh = sScaled(TestMeshes::unitTetrahedron(), 1e-100);
    const auto normals = Geom::faceNormals(mesh);
    const auto vertex = Geom::vertexNormals(mesh);
    const auto angle = Geom::vertexNormals(mesh, Geom::NormalWeighting::Angle);
    REQUIRE(normals.has_value());
    REQUIRE(vertex.has_value());
    REQUIRE(angle.has_value());
    sCheckVec((*normals)[3], Geom::Vec3(1, 1, 1) * cInvSqrt3);
    for (std::size_t face = 0; face < 4; ++face) {
        CAPTURE(face);
        CHECK((*normals)[face].norm() == doctest::Approx(1.0).epsilon(1e-12));
    }
    sCheckVec((*vertex)[0], Geom::Vec3(-1, -1, -1) * cInvSqrt3);
    sCheckVec((*vertex)[1], Geom::Vec3(1, 0, 0));
    sCheckVec((*angle)[0], Geom::Vec3(-1, -1, -1) * cInvSqrt3);

    const auto areas = Geom::faceAreas(mesh);
    REQUIRE(areas.has_value());
    // Approx has an absolute tolerance of ~1e-12, so compare the ratio, not the 1e-200 value itself
    CHECK((*areas)[0] / 1e-200 == doctest::Approx(0.5).epsilon(1e-12));
}

TEST_CASE("a triangle whose cross product underflows is treated as degenerate") {
    // edges of 1e-200 give a cross product of 1e-400, which is 0 in double precision
    const auto mesh = sScaled(TestMeshes::unitTetrahedron(), 1e-200);
    const auto normals = Geom::faceNormals(mesh);
    REQUIRE(normals.has_value());
    for (const auto& normal : *normals) {
        CHECK(normal == Geom::Vec3::Zero());
    }
}

TEST_CASE("normals and areas of a mesh with a bad index are nullopt") {
    auto mesh = TestMeshes::unitTetrahedron();
    mesh.triangles.push_back({0, 1, 4});
    CHECK_FALSE(Geom::faceAreas(mesh).has_value());
    CHECK_FALSE(Geom::faceNormals(mesh).has_value());
    CHECK_FALSE(Geom::vertexNormals(mesh).has_value());
    CHECK_FALSE(Geom::vertexNormals(mesh, Geom::NormalWeighting::Angle).has_value());
}

TEST_CASE("normals and areas of an empty mesh are empty") {
    const Geom::IndexedMesh mesh;
    const auto areas = Geom::faceAreas(mesh);
    const auto normals = Geom::faceNormals(mesh);
    const auto vertex = Geom::vertexNormals(mesh);
    const auto angle = Geom::vertexNormals(mesh, Geom::NormalWeighting::Angle);
    REQUIRE(areas.has_value());
    REQUIRE(normals.has_value());
    REQUIRE(vertex.has_value());
    REQUIRE(angle.has_value());
    CHECK(areas->empty());
    CHECK(normals->empty());
    CHECK(vertex->empty());
    CHECK(angle->empty());
}

TEST_CASE("area-weighted vertex normals of the unit tetrahedron") {
    const auto normals = Geom::vertexNormals(TestMeshes::unitTetrahedron());
    REQUIRE(normals.has_value());
    REQUIRE(normals->size() == 4);
    sCheckVec((*normals)[0], Geom::Vec3(-1, -1, -1) * cInvSqrt3);
    // the slanted face has area sqrt(3) / 2, so it cancels the two axis faces exactly
    sCheckVec((*normals)[1], Geom::Vec3(1, 0, 0));
    sCheckVec((*normals)[2], Geom::Vec3(0, 1, 0));
    sCheckVec((*normals)[3], Geom::Vec3(0, 0, 1));
}

TEST_CASE("vertex normals of the regular tetrahedron point along the corners") {
    const auto mesh = TestMeshes::regularTetrahedron();
    for (const auto weighting : {Geom::NormalWeighting::Area, Geom::NormalWeighting::Angle}) {
        const auto normals = Geom::vertexNormals(mesh, weighting);
        REQUIRE(normals.has_value());
        for (std::size_t vertex = 0; vertex < mesh.positions.size(); ++vertex) {
            CAPTURE(vertex);
            sCheckVec((*normals)[vertex], mesh.positions[vertex] * cInvSqrt3);
        }
    }
}

TEST_CASE("area-weighted vertex normals of the fan-triangulated cube") {
    const auto normals = Geom::vertexNormals(TestMeshes::unitCubeFan(), Geom::NormalWeighting::Area);
    REQUIRE(normals.has_value());
    REQUIRE(normals->size() == 8);
    const Geom::Vec3 expected[] = {Geom::Vec3(-1, -1, -1) * cInvSqrt3, Geom::Vec3(2, -1, -1) * cInvSqrt6,
                                   Geom::Vec3(1, 1, -2) * cInvSqrt6,   Geom::Vec3(-1, 2, -1) * cInvSqrt6,
                                   Geom::Vec3(-1, -1, 2) * cInvSqrt6,  Geom::Vec3(1, -2, 1) * cInvSqrt6,
                                   Geom::Vec3(1, 1, 1) * cInvSqrt3,    Geom::Vec3(-2, 1, 1) * cInvSqrt6};
    for (std::size_t vertex = 0; vertex < 8; ++vertex) {
        CAPTURE(vertex);
        sCheckVec((*normals)[vertex], expected[vertex]);
    }
}

TEST_CASE("area-weighted vertex normals of the symmetric cube point along the diagonals") {
    const auto mesh = TestMeshes::unitCubeSymmetric();
    const auto normals = Geom::vertexNormals(mesh);
    REQUIRE(normals.has_value());
    for (std::size_t vertex = 0; vertex < 8; ++vertex) {
        CAPTURE(vertex);
        sCheckVec((*normals)[vertex], sCubeCornerNormal(mesh.positions[vertex]));
    }
}

TEST_CASE("vertex normals are unit length, and zero for an isolated vertex") {
    for (const auto weighting : {Geom::NormalWeighting::Area, Geom::NormalWeighting::Angle}) {
        for (auto mesh : {TestMeshes::unitTetrahedron(), TestMeshes::regularTetrahedron(),
                          TestMeshes::unitCubeFan(), TestMeshes::unitCubeSymmetric()}) {
            mesh.positions.emplace_back(5.0, 5.0, 5.0);
            const auto normals = Geom::vertexNormals(mesh, weighting);
            REQUIRE(normals.has_value());
            REQUIRE(normals->size() == mesh.positions.size());
            CHECK(normals->back() == Geom::Vec3::Zero());
            for (std::size_t vertex = 0; vertex + 1 < normals->size(); ++vertex) {
                CAPTURE(vertex);
                CHECK((*normals)[vertex].norm() == doctest::Approx(1.0).epsilon(1e-12));
            }
        }
    }
}

TEST_CASE("degenerate triangles add nothing to vertex normals") {
    auto mesh = TestMeshes::unitTetrahedron();
    mesh.triangles.push_back({1, 1, 2});
    mesh.triangles.push_back({0, 1, 1});
    for (const auto weighting : {Geom::NormalWeighting::Area, Geom::NormalWeighting::Angle}) {
        const auto normals = Geom::vertexNormals(mesh, weighting);
        const auto expected = Geom::vertexNormals(TestMeshes::unitTetrahedron(), weighting);
        REQUIRE(normals.has_value());
        REQUIRE(expected.has_value());
        for (std::size_t vertex = 0; vertex < 4; ++vertex) {
            CAPTURE(vertex);
            sCheckVec((*normals)[vertex], (*expected)[vertex]);
        }
    }
}

TEST_CASE("angle-weighted vertex normals of the unit tetrahedron") {
    const auto normals = Geom::vertexNormals(TestMeshes::unitTetrahedron(), Geom::NormalWeighting::Angle);
    REQUIRE(normals.has_value());
    sCheckVec((*normals)[0], Geom::Vec3(-1, -1, -1) * cInvSqrt3);

    // V1 has corner angles pi/4 in the -z and -y faces and pi/3 in the slanted face
    const double slanted = std::numbers::pi / 3.0 * cInvSqrt3;
    const double axis = slanted - std::numbers::pi / 4.0;
    const Geom::Vec3 v1 = Geom::Vec3(slanted, axis, axis).normalized();
    sCheckVec((*normals)[1], v1);
    CHECK(v1.x() == doctest::Approx(0.921024).epsilon(1e-6));
    CHECK(v1.y() == doctest::Approx(-0.275421).epsilon(1e-6));
    sCheckVec((*normals)[2], Geom::Vec3(axis, slanted, axis).normalized());
    sCheckVec((*normals)[3], Geom::Vec3(axis, axis, slanted).normalized());
}

TEST_CASE("angle-weighted vertex normals of both cube triangulations point along the diagonals") {
    for (const auto& mesh : {TestMeshes::unitCubeFan(), TestMeshes::unitCubeSymmetric()}) {
        const auto normals = Geom::vertexNormals(mesh, Geom::NormalWeighting::Angle);
        REQUIRE(normals.has_value());
        for (std::size_t vertex = 0; vertex < 8; ++vertex) {
            CAPTURE(vertex);
            sCheckVec((*normals)[vertex], sCubeCornerNormal(mesh.positions[vertex]));
        }
    }
}
