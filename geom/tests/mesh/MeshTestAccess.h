#pragma once

#include "geom/mesh/Mesh.h"
#include "geom/mesh/MeshIds.h"

namespace Geom {

// overwrites one stored link or deletion flag of a Mesh without fixing the others, to build the corrupt
// meshes validate() must reject; a friend of Mesh
struct MeshTestAccess {
    static void setTo(Mesh& mesh, HalfedgeId h, VertexId to) { mesh.halfedges_[h.index()].to = to; }
    static void setNext(Mesh& mesh, HalfedgeId h, HalfedgeId next) { mesh.halfedges_[h.index()].next = next; }
    static void setPrev(Mesh& mesh, HalfedgeId h, HalfedgeId prev) { mesh.halfedges_[h.index()].prev = prev; }
    static void setFace(Mesh& mesh, HalfedgeId h, FaceId face) { mesh.halfedges_[h.index()].face = face; }
    static void setVertexHalfedge(Mesh& mesh, VertexId v, HalfedgeId h) {
        mesh.vertexHalfedge_[v.index()] = h;
    }
    static void setFaceHalfedge(Mesh& mesh, FaceId f, HalfedgeId h) { mesh.faceHalfedge_[f.index()] = h; }
    // flags one element deleted (and counts it) without touching any link
    static void setDeleted(Mesh& mesh, VertexId v) {
        mesh.vertexDeleted_[v.index()] = 1;
        ++mesh.deletedVertices_;
    }
    static void setDeleted(Mesh& mesh, EdgeId e) {
        mesh.edgeDeleted_[e.index()] = 1;
        ++mesh.deletedEdges_;
    }
    static void setDeleted(Mesh& mesh, FaceId f) {
        mesh.faceDeleted_[f.index()] = 1;
        ++mesh.deletedFaces_;
    }
};

}  // namespace Geom
