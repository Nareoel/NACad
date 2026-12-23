#include "geom/mesh/MeshValidate.h"
#include "geom/mesh/MeshIds.h"

#include <sstream>
#include <vector>

namespace Geom {

namespace {

using Kind = ValidationErrorKind;

std::unexpected<ValidationError> sError(Kind kind, Index element) {
    return std::unexpected(ValidationError{kind, element});
}

bool sInRange(Index id, std::size_t count) { return id < count; }

std::expected<void, ValidationError> sCheckRanges(const Mesh& mesh) {
    const auto halfedges = mesh.halfedgeSlotCount();
    for (const HalfedgeId id : mesh.halfedges()) {
        const FaceId face = mesh.face(id);
        if (!sInRange(mesh.to(id).index(), mesh.vertexSlotCount()) ||
            !sInRange(mesh.next(id).index(), halfedges) || !sInRange(mesh.prev(id).index(), halfedges) ||
            (face.isValid() && !sInRange(face.index(), mesh.faceSlotCount()))) {
            return sError(Kind::HalfedgeLinkOutOfRange, id.index());
        }
    }
    for (const FaceId f : mesh.faces()) {
        if (!sInRange(mesh.halfedge(f).index(), halfedges)) {
            return sError(Kind::FaceHalfedgeOutOfRange, f.index());
        }
    }
    for (const VertexId v : mesh.vertices()) {
        const HalfedgeId h = mesh.halfedge(v);
        if (h.isValid() && !sInRange(h.index(), halfedges)) {
            return sError(Kind::VertexHalfedgeOutOfRange, v.index());
        }
    }
    return {};
}

// after this, every link of a live element leads to a live element, so the later passes walk live ones only
std::expected<void, ValidationError> sCheckDeleted(const Mesh& mesh) {
    for (const HalfedgeId id : mesh.halfedges()) {
        const FaceId face = mesh.face(id);
        if (mesh.isDeleted(mesh.to(id)) || mesh.isDeleted(mesh.next(id)) || mesh.isDeleted(mesh.prev(id)) ||
            (face.isValid() && mesh.isDeleted(face))) {
            return sError(Kind::HalfedgeLinkDeleted, id.index());
        }
    }
    for (const FaceId f : mesh.faces()) {
        if (mesh.isDeleted(mesh.halfedge(f))) {
            return sError(Kind::FaceHalfedgeDeleted, f.index());
        }
    }
    for (const VertexId v : mesh.vertices()) {
        const HalfedgeId h = mesh.halfedge(v);
        if (h.isValid() && mesh.isDeleted(h)) {
            return sError(Kind::VertexHalfedgeDeleted, v.index());
        }
    }
    return {};
}

std::expected<void, ValidationError> sCheckHalfedges(const Mesh& mesh) {
    // one pass per check (the last pass checks both edge kinds), so later checks can rely on the earlier ones
    // everywhere
    for (const HalfedgeId id : mesh.halfedges()) {
        if (mesh.prev(mesh.next(id)) != id || mesh.next(mesh.prev(id)) != id) {
            return sError(Kind::NextPrevMismatch, id.index());
        }
    }
    for (const HalfedgeId id : mesh.halfedges()) {
        if (mesh.to(id) != mesh.from(mesh.next(id))) {
            return sError(Kind::LoopNotConnected, id.index());
        }
    }
    for (const HalfedgeId id : mesh.halfedges()) {
        if (mesh.face(mesh.next(id)) != mesh.face(id)) {
            return sError(Kind::MixedLoop, id.index());
        }
    }
    for (const HalfedgeId id : mesh.halfedges()) {
        if (mesh.to(id) == mesh.from(id)) {
            return sError(Kind::SelfLoopEdge, id.index());
        }
        if (mesh.isBoundary(id) && mesh.isBoundary(Mesh::opposite(id))) {
            return sError(Kind::IsolatedEdge, id.index());
        }
    }
    return {};
}

std::expected<void, ValidationError> sCheckFaces(const Mesh& mesh) {
    for (const FaceId f : mesh.faces()) {
        const HalfedgeId h = mesh.halfedge(f);
        if (mesh.face(h) != f) {
            return sError(Kind::WrongFaceHalfedge, f.index());
        }
        const HalfedgeId second = mesh.next(h);
        const HalfedgeId third = mesh.next(second);
        if (second == h || third == h || mesh.next(third) != h) {
            return sError(Kind::NotATriangle, f.index());
        }
    }
    // a half-edge of f outside the loop of halfedge(f) means f has a second loop
    for (const HalfedgeId id : mesh.halfedges()) {
        const FaceId face = mesh.face(id);
        if (!face.isValid()) {
            continue;
        }
        const HalfedgeId first = mesh.halfedge(face);
        if (id != first && id != mesh.next(first) && id != mesh.prev(first)) {
            return sError(Kind::NotATriangle, face.index());
        }
    }
    return {};
}

std::expected<void, ValidationError> sCheckVertices(const Mesh& mesh) {
    std::vector<Index> outDegree(mesh.vertexSlotCount(), 0);
    std::vector<Index> boundaryOutDegree(mesh.vertexSlotCount(), 0);
    for (const HalfedgeId id : mesh.halfedges()) {
        const Index from = mesh.from(id).index();
        ++outDegree[from];
        boundaryOutDegree[from] += mesh.isBoundary(id) ? 1 : 0;
    }
    for (const VertexId id : mesh.vertices()) {
        const HalfedgeId h = mesh.halfedge(id);
        if (h.isValid() ? mesh.from(h) != id : outDegree[id.index()] != 0) {
            return sError(Kind::WrongVertexHalfedge, id.index());
        }
    }
    for (const HalfedgeId id : mesh.halfedges()) {
        if (mesh.isBoundary(id) && !mesh.isBoundary(mesh.halfedge(mesh.from(id)))) {
            return sError(Kind::VertexHalfedgeNotBoundary, mesh.from(id).index());
        }
    }
    for (const VertexId id : mesh.vertices()) {
        const Index v = id.index();
        const HalfedgeId start = mesh.halfedge(id);
        if (!start.isValid()) {
            continue;
        }
        // two fans with gaps can be chained into one rotation cycle by crossed boundary links, so the cycle
        // test below alone misses them; a single fan has at most one gap
        if (boundaryOutDegree[v] > 1) {
            return sError(Kind::NonManifoldVertex, v);
        }
        // the counter-clockwise step h -> opposite(prev(h)) of the circulators is a permutation of v's
        // outgoing half-edges; one fan = one cycle through all. Bounded by the out-degree, since links may be
        // corrupt
        Index visited = 0;
        HalfedgeId h = start;
        do {
            h = Mesh::opposite(mesh.prev(h));
            ++visited;
        } while (h != start && visited < outDegree[v]);
        if (h != start || visited != outDegree[v]) {
            return sError(Kind::NonManifoldVertex, v);
        }
    }
    return {};
}

struct KindText {
    const char* text;
    char element;
};

KindText sText(Kind kind) {
    switch (kind) {
        case Kind::HalfedgeLinkOutOfRange:
            return {"half-edge link out of range", 'h'};
        case Kind::FaceHalfedgeOutOfRange:
            return {"face half-edge out of range", 'f'};
        case Kind::VertexHalfedgeOutOfRange:
            return {"vertex half-edge out of range", 'v'};
        case Kind::HalfedgeLinkDeleted:
            return {"half-edge link to a deleted element", 'h'};
        case Kind::FaceHalfedgeDeleted:
            return {"face half-edge deleted", 'f'};
        case Kind::VertexHalfedgeDeleted:
            return {"vertex half-edge deleted", 'v'};
        case Kind::NextPrevMismatch:
            return {"next/prev mismatch", 'h'};
        case Kind::LoopNotConnected:
            return {"loop not connected", 'h'};
        case Kind::MixedLoop:
            return {"loop with mixed faces", 'h'};
        case Kind::SelfLoopEdge:
            return {"edge from a vertex to itself", 'h'};
        case Kind::IsolatedEdge:
            return {"edge without faces", 'h'};
        case Kind::WrongFaceHalfedge:
            return {"face half-edge not in the face", 'f'};
        case Kind::NotATriangle:
            return {"face not a triangle", 'f'};
        case Kind::WrongVertexHalfedge:
            return {"vertex half-edge not leaving the vertex", 'v'};
        case Kind::VertexHalfedgeNotBoundary:
            return {"vertex half-edge not on the boundary", 'v'};
        case Kind::NonManifoldVertex:
            return {"vertex with more than one fan", 'v'};
    }
    return {"unknown error", '?'};
}

}  // namespace

std::expected<void, ValidationError> validate(const Mesh& mesh) {
    if (auto result = sCheckRanges(mesh); !result) {
        return result;
    }
    if (auto result = sCheckDeleted(mesh); !result) {
        return result;
    }
    if (auto result = sCheckHalfedges(mesh); !result) {
        return result;
    }
    if (auto result = sCheckFaces(mesh); !result) {
        return result;
    }
    return sCheckVertices(mesh);
}

std::string describe(const ValidationError& error) {
    const auto [text, element] = sText(error.kind);
    std::ostringstream out;
    out << text << " at " << element;
    if (error.element == cInvalidIndex) {
        out << '-';
    } else {
        out << error.element;
    }
    return out.str();
}

}  // namespace Geom
