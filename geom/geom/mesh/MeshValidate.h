#pragma once

#include <expected>
#include <string>

#include "geom/mesh/Mesh.h"
#include "geom/core/Types.h"

namespace Geom {

// `element` is a half-edge, face or vertex index, as noted per kind
enum class ValidationErrorKind {
    HalfedgeLinkOutOfRange,     // half-edge: to, next or prev invalid or out of range, or face out of range
    FaceHalfedgeOutOfRange,     // face: halfedge(f) invalid or out of range
    VertexHalfedgeOutOfRange,   // vertex: halfedge(v) out of range
    HalfedgeLinkDeleted,        // half-edge: to, next, prev or face refers to a deleted element
    FaceHalfedgeDeleted,        // face: halfedge(f) is deleted
    VertexHalfedgeDeleted,      // vertex: halfedge(v) is deleted
    NextPrevMismatch,           // half-edge: prev(next(h)) != h or next(prev(h)) != h
    LoopNotConnected,           // half-edge: to(h) != from(next(h))
    MixedLoop,                  // half-edge: face(next(h)) != face(h)
    SelfLoopEdge,               // half-edge: to(h) == from(h)
    IsolatedEdge,               // half-edge: neither half of its edge has a face
    WrongFaceHalfedge,          // face: face(halfedge(f)) != f
    NotATriangle,               // face: its loop isn't 3 long, or a half-edge of the face lies outside it
    WrongVertexHalfedge,        // vertex: halfedge(v) doesn't leave v, or is invalid although one does
    VertexHalfedgeNotBoundary,  // vertex: has an outgoing boundary half-edge, but halfedge(v) isn't one
    NonManifoldVertex,          // vertex: more than one fan (a rotation that misses half-edges, or 2+ gaps)
};

struct ValidationError {
    ValidationErrorKind kind{ValidationErrorKind::HalfedgeLinkOutOfRange};
    Index element{cInvalidIndex};
};

// checks the links of the live elements of `mesh` in passes, roughly in the order of ValidationErrorKind, and
// returns the first offending element of the first failing pass; the links of deleted elements are not
// checked. Linear in the number of half-edge, vertex and face slots
std::expected<void, ValidationError> validate(const Mesh& mesh);

// e.g. "next/prev mismatch at h12"
std::string describe(const ValidationError& error);

}  // namespace Geom
