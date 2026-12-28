#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/indexed/SeamCut.h"
#include "geom/core/Types.h"

namespace Geom::Repair {

/// Which way orient() turns a piece as a whole.
enum class OrientationPolicy {
    Outward,   ///< also flip a whole piece whose signed volume is clearly negative, open pieces included
    AsInFile,  ///< only make neighbours agree with the first face of each piece
};

struct OrientResult {
    IndexedMesh mesh;
    std::vector<std::uint8_t> faceFlipped;  ///< per face: 1 if corners 1 and 2 were swapped
    std::vector<CutSeam> cutSeams;          ///< one per cut edge; `original` is the side of the lower face
    std::size_t components{0};  ///< pieces connected across edges with exactly two faces, before any cut
    std::size_t flippedFaces{0};
    std::size_t orientationCuts{0};  ///< the number of cut seams
};

/// Makes neighbouring faces run along their shared edge in opposite directions.
///
/// - Pieces are connected across edges with exactly two faces. Faces are flipped to agree with the first face
///   of their piece.
/// - Where that contradicts itself (a Moebius strip), only the contradicting edges are cut open, with the
///   fewest new vertices. Of the fans around a vertex that border a cut edge, the one with the lowest face
///   keeps the vertex and every other one gets its own copy, appended to the positions. Fans that border no
///   cut edge keep the vertex too.
/// - With Outward, a piece is then flipped as a whole when its signed volume, measured from its bounding-box
///   centre, is below `-insideOutVolumeRatio` x its bounding-box volume. This applies to open pieces too: a
///   curved patch wound towards its concave side gets flipped.
///
/// \pre The indices are valid, no face repeats an index, and every edge has at most two faces (asserted), as
///     after cutNonManifoldEdges().
OrientResult orient(IndexedMesh mesh, OrientationPolicy policy, Scalar insideOutVolumeRatio);

}  // namespace Geom::Repair
