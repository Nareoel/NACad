#include "geom/mesh/MeshValidate.h"
#include "geom/mesh/MeshBuild.h"
#include "mesh/MeshTestUtil.h"
#include "mesh/MeshTestAccess.h"
#include "repair/BrokenMeshes.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <string>
#include <utility>
#include <vector>

namespace {

using MeshTestUtil::meshOf;

using Geom::FaceId;
using Geom::HalfedgeId;
using Geom::Mesh;
using Geom::MeshTestAccess;
using Geom::VertexId;
using Kind = Geom::ValidationErrorKind;

// faces (0, 1, 2) and (2, 1, 3). Half-edges: to 1 0 2 1 0 2 3 1 2 3, next 2 5 4 6 0 9 8 1 3 7, prev
// 4 7 0 8 2 1 3 9 6 5, faces 0 - 0 1 0 - 1 - 1 -; vertex half-edges 5 1 9 7; face half-edges 0 3
Mesh sStrip() { return meshOf(TestMeshes::triangleStrip(2)); }

// h0 = 0 -> 1, h2 = 1 -> 2, h4 = 2 -> 0; the boundary h1 = 1 -> 0, h3 = 2 -> 1, h5 = 0 -> 2
Mesh sTriangle() { return meshOf(TestMeshes::triangleStrip(1)); }

// the strip's two faces joined across e1 into the quad h0 h6 h8 h4 (face 0); e1 becomes the 2-loop h2 h3
// (face 1)
Mesh sQuadStrip() {
    auto mesh = sStrip();
    MeshTestAccess::setNext(mesh, HalfedgeId(0), HalfedgeId(6));
    MeshTestAccess::setPrev(mesh, HalfedgeId(6), HalfedgeId(0));
    MeshTestAccess::setNext(mesh, HalfedgeId(8), HalfedgeId(4));
    MeshTestAccess::setPrev(mesh, HalfedgeId(4), HalfedgeId(8));
    for (const Geom::Index h : {2U, 3U}) {
        MeshTestAccess::setNext(mesh, HalfedgeId(h), HalfedgeId(h ^ 1U));
        MeshTestAccess::setPrev(mesh, HalfedgeId(h), HalfedgeId(h ^ 1U));
        MeshTestAccess::setFace(mesh, HalfedgeId(h), FaceId(1));
    }
    MeshTestAccess::setFace(mesh, HalfedgeId(6), FaceId(0));
    MeshTestAccess::setFace(mesh, HalfedgeId(8), FaceId(0));
    return mesh;
}

void sCheckError(const Mesh& mesh, Kind kind, Geom::Index element) {
    const auto result = Geom::validate(mesh);
    REQUIRE(!result.has_value());
    CHECK(result.error().kind == kind);
    CHECK(result.error().element == element);
}

}  // namespace

TEST_CASE("validate accepts every mesh buildMesh makes") {
    for (const auto& input :
         {TestMeshes::unitTetrahedron(), TestMeshes::unitCubeFan(), TestMeshes::unitCubeSymmetric(),
          TestMeshes::triangleStrip(1), TestMeshes::triangleStrip(4), TestMeshes::flatSheet(),
          BrokenMeshes::bowtie(), BrokenMeshes::twoTetsSharingVertex(), BrokenMeshes::pointsOnX({0.0, 1.0}),
          Geom::IndexedMesh{}}) {
        CHECK(Geom::validate(meshOf(input)).has_value());
    }
}

TEST_CASE("validate finds stored ids out of range") {
    SUBCASE("to") {
        auto mesh = sStrip();
        MeshTestAccess::setTo(mesh, HalfedgeId(3), VertexId(4));
        sCheckError(mesh, Kind::HalfedgeLinkOutOfRange, 3);
    }
    SUBCASE("next") {
        auto mesh = sStrip();
        MeshTestAccess::setNext(mesh, HalfedgeId(2), HalfedgeId());
        sCheckError(mesh, Kind::HalfedgeLinkOutOfRange, 2);
    }
    SUBCASE("prev") {
        auto mesh = sStrip();
        MeshTestAccess::setPrev(mesh, HalfedgeId(6), HalfedgeId(10));
        sCheckError(mesh, Kind::HalfedgeLinkOutOfRange, 6);
    }
    SUBCASE("face") {
        auto mesh = sStrip();
        MeshTestAccess::setFace(mesh, HalfedgeId(5), FaceId(2));
        sCheckError(mesh, Kind::HalfedgeLinkOutOfRange, 5);
    }
    SUBCASE("face half-edge") {
        auto mesh = sStrip();
        MeshTestAccess::setFaceHalfedge(mesh, FaceId(1), HalfedgeId(10));
        sCheckError(mesh, Kind::FaceHalfedgeOutOfRange, 1);
        MeshTestAccess::setFaceHalfedge(mesh, FaceId(1), HalfedgeId());
        sCheckError(mesh, Kind::FaceHalfedgeOutOfRange, 1);
    }
    SUBCASE("vertex half-edge") {
        auto mesh = sStrip();
        MeshTestAccess::setVertexHalfedge(mesh, VertexId(2), HalfedgeId(12));
        sCheckError(mesh, Kind::VertexHalfedgeOutOfRange, 2);
    }
}

TEST_CASE("validate finds live elements that refer to deleted ones") {
    SUBCASE("a half-edge's to") {
        // h6 = 1 -> 3 is the first live half-edge into v3
        auto mesh = sStrip();
        MeshTestAccess::setDeleted(mesh, VertexId(3));
        sCheckError(mesh, Kind::HalfedgeLinkDeleted, 6);
    }
    SUBCASE("a half-edge's face") {
        auto mesh = sStrip();
        MeshTestAccess::setDeleted(mesh, FaceId(1));
        sCheckError(mesh, Kind::HalfedgeLinkDeleted, 3);
    }
    SUBCASE("a half-edge's next or prev") {
        // e4 = h8, h9; prev(h3) = h8 comes first, before next(h5) = h9
        auto mesh = sStrip();
        MeshTestAccess::setDeleted(mesh, Geom::EdgeId(4));
        sCheckError(mesh, Kind::HalfedgeLinkDeleted, 3);
    }
    SUBCASE("a face's half-edge") {
        // the strip without f1 has lost e3 = h6, h7 and e4 = h8, h9
        auto mesh = sStrip();
        mesh.deleteFace(FaceId(1));
        REQUIRE(Geom::validate(mesh).has_value());
        REQUIRE(mesh.isDeleted(HalfedgeId(6)));
        MeshTestAccess::setFaceHalfedge(mesh, FaceId(0), HalfedgeId(6));
        sCheckError(mesh, Kind::FaceHalfedgeDeleted, 0);
    }
    SUBCASE("a vertex's half-edge") {
        auto mesh = sStrip();
        mesh.deleteFace(FaceId(1));
        REQUIRE(Geom::validate(mesh).has_value());
        MeshTestAccess::setVertexHalfedge(mesh, VertexId(1), HalfedgeId(7));
        sCheckError(mesh, Kind::VertexHalfedgeDeleted, 1);
    }
    SUBCASE("ids out of range are reported first") {
        auto mesh = sStrip();
        MeshTestAccess::setDeleted(mesh, VertexId(3));
        MeshTestAccess::setVertexHalfedge(mesh, VertexId(2), HalfedgeId(12));
        sCheckError(mesh, Kind::VertexHalfedgeOutOfRange, 2);
    }
    SUBCASE("before the link checks") {
        auto mesh = sStrip();
        MeshTestAccess::setNext(mesh, HalfedgeId(0), HalfedgeId(4));
        MeshTestAccess::setDeleted(mesh, VertexId(3));
        sCheckError(mesh, Kind::HalfedgeLinkDeleted, 6);
    }
}

TEST_CASE("validate ignores the links of deleted elements") {
    auto mesh = sStrip();
    mesh.deleteFace(FaceId(1));
    REQUIRE(mesh.isDeleted(VertexId(3)));
    REQUIRE(Geom::validate(mesh).has_value());
    MeshTestAccess::setNext(mesh, HalfedgeId(6), HalfedgeId());
    MeshTestAccess::setPrev(mesh, HalfedgeId(9), HalfedgeId(40));
    MeshTestAccess::setTo(mesh, HalfedgeId(7), VertexId(50));
    MeshTestAccess::setFace(mesh, HalfedgeId(8), FaceId(0));
    MeshTestAccess::setFaceHalfedge(mesh, FaceId(1), HalfedgeId(60));
    MeshTestAccess::setVertexHalfedge(mesh, VertexId(3), HalfedgeId(0));
    CHECK(Geom::validate(mesh).has_value());
}

TEST_CASE("validate finds next and prev that don't match") {
    auto mesh = sStrip();
    // prev(next(h0)) = prev(h4) = h2
    MeshTestAccess::setNext(mesh, HalfedgeId(0), HalfedgeId(4));
    sCheckError(mesh, Kind::NextPrevMismatch, 0);
}

TEST_CASE("validate finds a loop whose half-edges don't join up") {
    auto mesh = sStrip();
    // h6 = 1 -> 3 now ends at 0, but next(h6) = h8 still starts at 3
    MeshTestAccess::setTo(mesh, HalfedgeId(6), VertexId(0));
    sCheckError(mesh, Kind::LoopNotConnected, 6);
}

TEST_CASE("validate finds a loop with more than one face") {
    auto mesh = sStrip();
    MeshTestAccess::setFace(mesh, HalfedgeId(2), FaceId(1));
    sCheckError(mesh, Kind::MixedLoop, 0);
}

TEST_CASE("validate finds an edge from a vertex to itself") {
    // vertex 1 merged into 0: h0 = 0 -> 0, and the loops still join up
    auto mesh = sTriangle();
    MeshTestAccess::setTo(mesh, HalfedgeId(0), VertexId(0));
    MeshTestAccess::setTo(mesh, HalfedgeId(3), VertexId(0));
    sCheckError(mesh, Kind::SelfLoopEdge, 0);
}

TEST_CASE("validate finds an edge with no face on either side") {
    auto mesh = sTriangle();
    for (const Geom::Index h : {0U, 2U, 4U}) {
        MeshTestAccess::setFace(mesh, HalfedgeId(h), FaceId());
    }
    sCheckError(mesh, Kind::IsolatedEdge, 0);
}

TEST_CASE("validate finds a face whose half-edge lies in another face") {
    auto mesh = sStrip();
    MeshTestAccess::setFaceHalfedge(mesh, FaceId(0), HalfedgeId(3));
    sCheckError(mesh, Kind::WrongFaceHalfedge, 0);
}

TEST_CASE("validate finds faces that aren't triangles") {
    SUBCASE("a quad") { sCheckError(sQuadStrip(), Kind::NotATriangle, 0); }
    SUBCASE("a second loop with the same face") {
        // the boundary loop of a single triangle claims its face too
        auto mesh = sTriangle();
        for (const Geom::Index h : {1U, 3U, 5U}) {
            MeshTestAccess::setFace(mesh, HalfedgeId(h), FaceId(0));
        }
        sCheckError(mesh, Kind::NotATriangle, 0);
    }
}

TEST_CASE("validate finds a vertex half-edge that doesn't leave its vertex") {
    SUBCASE("another vertex's half-edge") {
        auto mesh = sStrip();
        MeshTestAccess::setVertexHalfedge(mesh, VertexId(0), HalfedgeId(1));
        sCheckError(mesh, Kind::WrongVertexHalfedge, 0);
    }
    SUBCASE("none although half-edges leave the vertex") {
        auto mesh = sStrip();
        MeshTestAccess::setVertexHalfedge(mesh, VertexId(3), HalfedgeId());
        sCheckError(mesh, Kind::WrongVertexHalfedge, 3);
    }
}

TEST_CASE("validate finds a boundary vertex whose half-edge is interior") {
    auto mesh = sStrip();
    MeshTestAccess::setVertexHalfedge(mesh, VertexId(0), HalfedgeId(0));
    sCheckError(mesh, Kind::VertexHalfedgeNotBoundary, 0);
}

TEST_CASE("validate finds a vertex with two fans that have gaps") {
    // the split bowtie with its copy 5 merged back into vertex 0: two outgoing boundary half-edges
    auto mesh = meshOf(BrokenMeshes::bowtie());
    REQUIRE(mesh.vertexCount() == 6);
    for (Geom::Index h = 0; h < mesh.halfedgeCount(); ++h) {
        if (mesh.to(HalfedgeId(h)) == VertexId(5)) {
            MeshTestAccess::setTo(mesh, HalfedgeId(h), VertexId(0));
        }
    }
    MeshTestAccess::setVertexHalfedge(mesh, VertexId(5), HalfedgeId());
    sCheckError(mesh, Kind::NonManifoldVertex, 0);
}

TEST_CASE("validate finds a vertex with two closed fans") {
    // the split tetrahedra with copy 7 merged back into vertex 0: no boundary half-edge to count, so only the
    // rotation around vertex 0 (which stays in one tetrahedron) shows the second fan
    auto mesh = meshOf(BrokenMeshes::twoTetsSharingVertex());
    REQUIRE(mesh.vertexCount() == 8);
    for (Geom::Index h = 0; h < mesh.halfedgeCount(); ++h) {
        REQUIRE(!mesh.isBoundary(HalfedgeId(h)));
        if (mesh.to(HalfedgeId(h)) == VertexId(7)) {
            MeshTestAccess::setTo(mesh, HalfedgeId(h), VertexId(0));
        }
    }
    MeshTestAccess::setVertexHalfedge(mesh, VertexId(7), HalfedgeId());
    sCheckError(mesh, Kind::NonManifoldVertex, 0);
}

TEST_CASE("validate finds two fans chained into one rotation by crossed boundary links") {
    // the bowtie merged as in the test with gaps, then the two boundary half-edges entering vertex 0 swap
    // their next half-edges, so walking around vertex 0 passes through both fans and visits every outgoing
    // half-edge
    auto mesh = meshOf(BrokenMeshes::bowtie());
    for (Geom::Index h = 0; h < mesh.halfedgeCount(); ++h) {
        if (mesh.to(HalfedgeId(h)) == VertexId(5)) {
            MeshTestAccess::setTo(mesh, HalfedgeId(h), VertexId(0));
        }
    }
    MeshTestAccess::setVertexHalfedge(mesh, VertexId(5), HalfedgeId());
    std::vector<HalfedgeId> entering;
    for (Geom::Index h = 0; h < mesh.halfedgeCount(); ++h) {
        if (mesh.isBoundary(HalfedgeId(h)) && mesh.to(HalfedgeId(h)) == VertexId(0)) {
            entering.push_back(HalfedgeId(h));
        }
    }
    REQUIRE(entering.size() == 2);
    const HalfedgeId next0 = mesh.next(entering[0]);
    const HalfedgeId next1 = mesh.next(entering[1]);
    MeshTestAccess::setNext(mesh, entering[0], next1);
    MeshTestAccess::setPrev(mesh, next1, entering[0]);
    MeshTestAccess::setNext(mesh, entering[1], next0);
    MeshTestAccess::setPrev(mesh, next0, entering[1]);
    // the counter-clockwise rotation alone can't tell: it is one cycle through all four outgoing half-edges
    HalfedgeId h = mesh.halfedge(VertexId(0));
    int visited = 0;
    do {
        h = Mesh::opposite(mesh.prev(h));
        ++visited;
    } while (h != mesh.halfedge(VertexId(0)) && visited < 10);
    REQUIRE(visited == 4);
    sCheckError(mesh, Kind::NonManifoldVertex, 0);
}

TEST_CASE("describe names the problem and the element") {
    const std::vector<std::pair<Geom::ValidationError, std::string>> cases{
        {{Kind::HalfedgeLinkOutOfRange, 3}, "half-edge link out of range at h3"},
        {{Kind::FaceHalfedgeOutOfRange, 1}, "face half-edge out of range at f1"},
        {{Kind::VertexHalfedgeOutOfRange, 2}, "vertex half-edge out of range at v2"},
        {{Kind::HalfedgeLinkDeleted, 5}, "half-edge link to a deleted element at h5"},
        {{Kind::FaceHalfedgeDeleted, 4}, "face half-edge deleted at f4"},
        {{Kind::VertexHalfedgeDeleted, 8}, "vertex half-edge deleted at v8"},
        {{Kind::NextPrevMismatch, 12}, "next/prev mismatch at h12"},
        {{Kind::LoopNotConnected, 6}, "loop not connected at h6"},
        {{Kind::MixedLoop, 0}, "loop with mixed faces at h0"},
        {{Kind::SelfLoopEdge, 0}, "edge from a vertex to itself at h0"},
        {{Kind::IsolatedEdge, 4}, "edge without faces at h4"},
        {{Kind::WrongFaceHalfedge, 0}, "face half-edge not in the face at f0"},
        {{Kind::NotATriangle, 7}, "face not a triangle at f7"},
        {{Kind::WrongVertexHalfedge, 3}, "vertex half-edge not leaving the vertex at v3"},
        {{Kind::VertexHalfedgeNotBoundary, 0}, "vertex half-edge not on the boundary at v0"},
        {{Kind::NonManifoldVertex, 9}, "vertex with more than one fan at v9"},
        {{Kind::NonManifoldVertex, Geom::cInvalidIndex}, "vertex with more than one fan at v-"},
        {{static_cast<Kind>(99), 1}, "unknown error at ?1"}};
    for (const auto& [error, text] : cases) {
        CHECK(Geom::describe(error) == text);
    }
}

TEST_CASE("toIndexedMesh refuses a mesh whose faces aren't triangles") {
    CHECK(!Geom::toIndexedMesh(sQuadStrip()).has_value());
    // face 1 alone as a 2-loop, face 0 still a triangle
    auto mesh = sStrip();
    MeshTestAccess::setNext(mesh, HalfedgeId(6), HalfedgeId(3));
    MeshTestAccess::setPrev(mesh, HalfedgeId(3), HalfedgeId(6));
    CHECK(!Geom::toIndexedMesh(mesh).has_value());
    // a 1-loop
    MeshTestAccess::setNext(mesh, HalfedgeId(3), HalfedgeId(3));
    MeshTestAccess::setFaceHalfedge(mesh, FaceId(1), HalfedgeId(3));
    CHECK(!Geom::toIndexedMesh(mesh).has_value());
}
