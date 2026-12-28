#pragma once

#include <expected>
#include <string>

#include "geom/mesh/Mesh.h"
#include "geom/core/Types.h"

namespace Geom {

/// What is wrong with a mesh, in the order validate() looks for it.
///
/// SelfLoopEdge and IsolatedEdge share a pass, as do WrongFaceHalfedge and NotATriangle.
/// ValidationError::element is the index of a half-edge, face or vertex, as noted per kind.
enum class ValidationErrorKind {
    HalfedgeLinkOutOfRange,     ///< half-edge: to, next or prev invalid or out of range, or face out of range
    FaceHalfedgeOutOfRange,     ///< face: halfedge(f) invalid or out of range
    VertexHalfedgeOutOfRange,   ///< vertex: halfedge(v) out of range
    HalfedgeLinkDeleted,        ///< half-edge: to, next, prev or face refers to a deleted element
    FaceHalfedgeDeleted,        ///< face: halfedge(f) is deleted
    VertexHalfedgeDeleted,      ///< vertex: halfedge(v) is deleted
    NextPrevMismatch,           ///< half-edge: prev(next(h)) != h or next(prev(h)) != h
    LoopNotConnected,           ///< half-edge: to(h) != from(next(h))
    MixedLoop,                  ///< half-edge: face(next(h)) != face(h)
    SelfLoopEdge,               ///< half-edge: to(h) == from(h)
    IsolatedEdge,               ///< half-edge: neither half of its edge has a face
    WrongFaceHalfedge,          ///< face: face(halfedge(f)) != f
    NotATriangle,               ///< face: its loop isn't 3 long, or a half-edge of the face lies outside it
    WrongVertexHalfedge,        ///< vertex: halfedge(v) doesn't leave v, or is invalid although one does
    VertexHalfedgeNotBoundary,  ///< vertex: has an outgoing boundary half-edge, but halfedge(v) isn't one
    NonManifoldVertex,          ///< vertex: more than one fan (a rotation that misses half-edges, or 2+ gaps)
};

/// The first violation validate() found.
struct ValidationError {
    ValidationErrorKind kind{ValidationErrorKind::HalfedgeLinkOutOfRange};
    Index element{cInvalidIndex};
};

/// Checks the links of the live elements; the own links of deleted elements are not checked.
///
/// It returns the first offending element of the first failing check, see ValidationErrorKind. The time is
/// linear in the number of half-edge, vertex and face slots. It is safe on corrupt links.
std::expected<void, ValidationError> validate(const Mesh& mesh);

/// The error as text, e.g. "next/prev mismatch at h12".
std::string describe(const ValidationError& error);

}  // namespace Geom
