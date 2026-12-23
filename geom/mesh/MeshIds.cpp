#include "geom/mesh/MeshIds.h"

#include <ostream>

namespace Geom {

namespace {

std::ostream& sPrint(std::ostream& out, char prefix, Index index) {
    out << prefix;
    if (index == cInvalidIndex) {
        return out << '-';
    }
    return out << index;
}

}  // namespace

std::ostream& operator<<(std::ostream& out, VertexId id) { return sPrint(out, 'v', id.index()); }
std::ostream& operator<<(std::ostream& out, HalfedgeId id) { return sPrint(out, 'h', id.index()); }
std::ostream& operator<<(std::ostream& out, EdgeId id) { return sPrint(out, 'e', id.index()); }
std::ostream& operator<<(std::ostream& out, FaceId id) { return sPrint(out, 'f', id.index()); }

}  // namespace Geom
