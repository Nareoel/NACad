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
    const auto halfedges = mesh.halfedgeCount();
    for (Index h = 0; h < halfedges; ++h) {
        const HalfedgeId id(h);
        const FaceId face = mesh.face(id);
        if (!sInRange(mesh.to(id).index(), mesh.vertexCount()) ||
            !sInRange(mesh.next(id).index(), halfedges) || !sInRange(mesh.prev(id).index(), halfedges) ||
            (face.isValid() && !sInRange(face.index(), mesh.faceCount()))) {
            return sError(Kind::HalfedgeLinkOutOfRange, h);
        }
    }
    for (Index f = 0; f < mesh.faceCount(); ++f) {
        if (!sInRange(mesh.halfedge(FaceId(f)).index(), halfedges)) {
            return sError(Kind::FaceHalfedgeOutOfRange, f);
        }
    }
    for (Index v = 0; v < mesh.vertexCount(); ++v) {
        const HalfedgeId h = mesh.halfedge(VertexId(v));
        if (h.isValid() && !sInRange(h.index(), halfedges)) {
            return sError(Kind::VertexHalfedgeOutOfRange, v);
        }
    }
    return {};
}

std::expected<void, ValidationError> sCheckHalfedges(const Mesh& mesh) {
    // one pass per check (the last pass checks both edge kinds), so later checks can rely on the earlier ones
    // everywhere
    for (Index h = 0; h < mesh.halfedgeCount(); ++h) {
        const HalfedgeId id(h);
        if (mesh.prev(mesh.next(id)) != id || mesh.next(mesh.prev(id)) != id) {
            return sError(Kind::NextPrevMismatch, h);
        }
    }
    for (Index h = 0; h < mesh.halfedgeCount(); ++h) {
        const HalfedgeId id(h);
        if (mesh.to(id) != mesh.from(mesh.next(id))) {
            return sError(Kind::LoopNotConnected, h);
        }
    }
    for (Index h = 0; h < mesh.halfedgeCount(); ++h) {
        const HalfedgeId id(h);
        if (mesh.face(mesh.next(id)) != mesh.face(id)) {
            return sError(Kind::MixedLoop, h);
        }
    }
    for (Index h = 0; h < mesh.halfedgeCount(); ++h) {
        const HalfedgeId id(h);
        if (mesh.to(id) == mesh.from(id)) {
            return sError(Kind::SelfLoopEdge, h);
        }
        if (mesh.isBoundary(id) && mesh.isBoundary(Mesh::opposite(id))) {
            return sError(Kind::IsolatedEdge, h);
        }
    }
    return {};
}

std::expected<void, ValidationError> sCheckFaces(const Mesh& mesh) {
    for (Index f = 0; f < mesh.faceCount(); ++f) {
        const HalfedgeId h = mesh.halfedge(FaceId(f));
        if (mesh.face(h) != FaceId(f)) {
            return sError(Kind::WrongFaceHalfedge, f);
        }
        const HalfedgeId second = mesh.next(h);
        const HalfedgeId third = mesh.next(second);
        if (second == h || third == h || mesh.next(third) != h) {
            return sError(Kind::NotATriangle, f);
        }
    }
    // a half-edge of f outside the loop of halfedge(f) means f has a second loop
    for (Index h = 0; h < mesh.halfedgeCount(); ++h) {
        const HalfedgeId id(h);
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
    std::vector<Index> outDegree(mesh.vertexCount(), 0);
    std::vector<Index> boundaryOutDegree(mesh.vertexCount(), 0);
    for (Index h = 0; h < mesh.halfedgeCount(); ++h) {
        const Index from = mesh.from(HalfedgeId(h)).index();
        ++outDegree[from];
        boundaryOutDegree[from] += mesh.isBoundary(HalfedgeId(h)) ? 1 : 0;
    }
    for (Index v = 0; v < mesh.vertexCount(); ++v) {
        const HalfedgeId h = mesh.halfedge(VertexId(v));
        if (h.isValid() ? mesh.from(h) != VertexId(v) : outDegree[v] != 0) {
            return sError(Kind::WrongVertexHalfedge, v);
        }
    }
    for (Index h = 0; h < mesh.halfedgeCount(); ++h) {
        const HalfedgeId id(h);
        if (mesh.isBoundary(id) && !mesh.isBoundary(mesh.halfedge(mesh.from(id)))) {
            return sError(Kind::VertexHalfedgeNotBoundary, mesh.from(id).index());
        }
    }
    for (Index v = 0; v < mesh.vertexCount(); ++v) {
        const HalfedgeId start = mesh.halfedge(VertexId(v));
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
