#pragma once

#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <ranges>
#include <utility>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/mesh/Mesh.h"
#include "geom/mesh/MeshBuild.h"
#include "geom/mesh/MeshIds.h"
#include "geom/mesh/MeshValidate.h"

// helpers shared by the mesh tests
namespace MeshTestUtil {

// the mesh buildMesh() makes of `input`; fails the test when it is rejected
inline Geom::Mesh meshOf(Geom::IndexedMesh input) {
    auto result = Geom::buildMesh(std::move(input));
    REQUIRE(result.has_value());
    return std::move(result->mesh);
}

template <class IdT>
std::vector<IdT> ids(std::initializer_list<Geom::Index> indices) {
    std::vector<IdT> result;
    for (const Geom::Index index : indices) {
        result.emplace_back(index);
    }
    return result;
}

// every stored link, flag and position of a mesh, deleted slots included, to compare two meshes exactly
struct MeshState {
    std::vector<Geom::VertexId> to;
    std::vector<Geom::HalfedgeId> next;
    std::vector<Geom::HalfedgeId> prev;
    std::vector<Geom::FaceId> face;
    std::vector<Geom::HalfedgeId> vertexHalfedge;
    std::vector<Geom::HalfedgeId> faceHalfedge;
    std::vector<bool> vertexDeleted;
    std::vector<bool> edgeDeleted;
    std::vector<bool> faceDeleted;
    std::vector<Geom::Vec3> positions;
    bool operator==(const MeshState&) const = default;
};

inline MeshState stateOf(const Geom::Mesh& mesh) {
    MeshState state;
    for (Geom::Index h = 0; h < mesh.halfedgeSlotCount(); ++h) {
        const Geom::HalfedgeId id(h);
        state.to.push_back(mesh.to(id));
        state.next.push_back(mesh.next(id));
        state.prev.push_back(mesh.prev(id));
        state.face.push_back(mesh.face(id));
    }
    for (Geom::Index e = 0; e < mesh.edgeSlotCount(); ++e) {
        state.edgeDeleted.push_back(mesh.isDeleted(Geom::EdgeId(e)));
    }
    for (Geom::Index v = 0; v < mesh.vertexSlotCount(); ++v) {
        state.vertexHalfedge.push_back(mesh.halfedge(Geom::VertexId(v)));
        state.vertexDeleted.push_back(mesh.isDeleted(Geom::VertexId(v)));
    }
    for (Geom::Index f = 0; f < mesh.faceSlotCount(); ++f) {
        state.faceHalfedge.push_back(mesh.halfedge(Geom::FaceId(f)));
        state.faceDeleted.push_back(mesh.isDeleted(Geom::FaceId(f)));
    }
    state.positions.assign(mesh.positions().begin(), mesh.positions().end());
    return state;
}

// the day-7a invariants of the ranges, circulators and face queries, over the live elements of a mesh that
// passes validate() (deleted slots may be present)
inline void checkMeshInvariants(const Geom::Mesh& mesh) {
    using Geom::FaceId;
    using Geom::Mesh;
    using Geom::VertexId;
    REQUIRE(Geom::validate(mesh).has_value());
    std::size_t valenceSum = 0;
    std::vector<std::size_t> faceSeen(mesh.faceSlotCount(), 0);
    for (const VertexId v : mesh.vertices()) {
        valenceSum += mesh.valence(v);
        const auto halfedges = mesh.halfedgesAround(v) | std::ranges::to<std::vector>();
        const auto vertices = mesh.verticesAround(v) | std::ranges::to<std::vector>();
        const auto edges = mesh.edgesAround(v) | std::ranges::to<std::vector>();
        REQUIRE(halfedges.size() == mesh.valence(v));
        REQUIRE(vertices.size() == halfedges.size());
        REQUIRE(edges.size() == halfedges.size());
        for (std::size_t k = 0; k < halfedges.size(); ++k) {
            CHECK(mesh.from(halfedges[k]) == v);
            CHECK(!mesh.isDeleted(halfedges[k]));
            CHECK(!mesh.isDeleted(vertices[k]));
            CHECK(mesh.to(halfedges[k]) == vertices[k]);
            CHECK(Mesh::edge(halfedges[k]) == edges[k]);
            // counter-clockwise: the next outgoing half-edge leaves through the face before this one
            CHECK(halfedges[(k + 1) % halfedges.size()] == Mesh::opposite(mesh.prev(halfedges[k])));
            // a manifold vertex has no ring vertex twice
            CHECK(std::ranges::count(vertices, vertices[k]) == 1);
        }
        // each face around v holds v and the ends of the two outgoing half-edges bounding it, in its own
        // corner order (counter-clockwise for the face)
        std::vector<FaceId> expectedFaces;
        for (std::size_t k = 0; k < halfedges.size(); ++k) {
            const FaceId f = mesh.face(halfedges[k]);
            if (!f.isValid()) {
                continue;
            }
            expectedFaces.push_back(f);
            const std::array<VertexId, 3> corners{v, vertices[k], vertices[(k + 1) % vertices.size()]};
            const auto faceCorners = mesh.faceVertices(f);
            bool rotation = false;
            for (std::size_t shift = 0; shift < 3; ++shift) {
                rotation = rotation ||
                           (faceCorners[shift] == corners[0] && faceCorners[(shift + 1) % 3] == corners[1] &&
                            faceCorners[(shift + 2) % 3] == corners[2]);
            }
            CHECK(rotation);
        }
        const auto faces = mesh.facesAround(v) | std::ranges::to<std::vector>();
        CHECK(faces == expectedFaces);
        CHECK(faces.size() + (mesh.isBoundary(v) ? 1 : 0) == mesh.valence(v));
        for (const FaceId f : faces) {
            REQUIRE(f.isValid());
            ++faceSeen[f.index()];
            CHECK(std::ranges::count(mesh.faceVertices(f), v) == 1);
        }
    }
    CHECK(valenceSum == mesh.halfedgeCount());
    for (const FaceId f : mesh.faces()) {
        CHECK(faceSeen[f.index()] == 3);
    }
    CHECK(std::ranges::distance(mesh.vertices()) == static_cast<std::ptrdiff_t>(mesh.vertexCount()));
    CHECK(std::ranges::distance(mesh.halfedges()) == static_cast<std::ptrdiff_t>(mesh.halfedgeCount()));
    CHECK(std::ranges::distance(mesh.edges()) == static_cast<std::ptrdiff_t>(mesh.edgeCount()));
    CHECK(std::ranges::distance(mesh.faces()) == static_cast<std::ptrdiff_t>(mesh.faceCount()));

    for (const FaceId f : mesh.faces()) {
        const auto halfedges = mesh.faceHalfedges(f);
        const auto vertices = mesh.faceVertices(f);
        const auto neighbours = mesh.faceNeighbours(f);
        CHECK(halfedges[0] == mesh.halfedge(f));
        for (int k = 0; k < 3; ++k) {
            CHECK(mesh.next(halfedges[k]) == halfedges[(k + 1) % 3]);
            CHECK(mesh.face(halfedges[k]) == f);
            CHECK(mesh.from(halfedges[k]) == vertices[k]);
            const FaceId g = neighbours[k];
            CHECK(g == mesh.face(Mesh::opposite(halfedges[k])));
            if (g.isValid()) {
                // symmetric: f is g's neighbour across the same edge
                const auto back = mesh.faceNeighbours(g);
                const auto across = mesh.faceHalfedges(g);
                bool found = false;
                for (int j = 0; j < 3; ++j) {
                    found = found || (back[j] == f && across[j] == Mesh::opposite(halfedges[k]));
                }
                CHECK(found);
            } else {
                CHECK(mesh.isBoundary(Mesh::edge(halfedges[k])));
            }
        }
    }
}

}  // namespace MeshTestUtil
