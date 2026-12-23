#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/indexed/SeamCut.h"
#include "geom/core/Types.h"

namespace Geom::Repair {

enum class OrientationPolicy {
    Outward,   // also flip a whole piece whose signed volume is clearly negative, open pieces included
    AsInFile,  // only make neighbours agree with the first face of each piece
};

struct OrientResult {
    IndexedMesh mesh;
    std::vector<std::uint8_t> faceFlipped;  // per face: 1 if corners 1 and 2 were swapped
    std::vector<CutSeam> cutSeams;          // one per cut edge; `original` is the side of the lower face
    std::size_t components{0};  // pieces connected across edges with exactly two faces, before any cut
    std::size_t flippedFaces{0};
    std::size_t orientationCuts{0};
};

// walks each piece breadth-first from its first face across edges with exactly two faces and flips neighbours
// so that they run along each shared edge in opposite directions. Edges where the walk contradicts itself (a
// Moebius strip) are cut: around every vertex of such an edge the faces split into fans, with the cut edges
// and the edges without exactly two faces as borders; of the fans that border a cut edge, the one with the
// lowest face keeps the vertex and every other one gets its own copy. So only the contradicting edges open,
// with the fewest new vertices. With Outward, a piece whose signed volume, measured from its bounding-box
// centre, is below -insideOutVolumeRatio x its bounding-box volume is then flipped as a whole; this applies
// to open pieces too (a curved patch wound towards its concave side gets flipped). Expects valid indices, no
// repeated index within a face and at most two faces per edge (cutNonManifoldEdges guarantees that).
OrientResult orient(IndexedMesh mesh, OrientationPolicy policy, Scalar insideOutVolumeRatio);

}  // namespace Geom::Repair
