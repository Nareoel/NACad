#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/indexed/SeamCut.h"
#include "geom/core/Types.h"
#include "geom/repair/Orientation.h"

namespace Geom::Repair {

/// Why repair() failed.
enum class Error {
    TooManyElements,      ///< too many vertices or faces for the ids of the half-edge Mesh, see fitsMeshIds()
    TooManyCorruptFaces,  ///< more than Options::maxCorruptFaceRatio allows
};

/// The weld epsilon used when Options::weldEpsilon is empty, relative to the bounding-box diagonal of the
/// vertices that faces use, so unused outliers don't inflate it.
constexpr Scalar cRelativeWeldEpsilon = 1e-6;

struct Options {
    /// The absolute weld distance; empty means the relative default, see cRelativeWeldEpsilon. <= 0 or NaN
    /// merges bit-identical positions only.
    std::optional<Scalar> weldEpsilon;
    /// The share of corrupt faces allowed, clamped to [0, 1], NaN = 0: 0 rejects any corrupt face, 1 never
    /// rejects. Exactly the ratio passes: the allowed number is `floor(ratio * faces * (1 + 1e-12))`.
    double maxCorruptFaceRatio{0.01};
    OrientationPolicy orientation{OrientationPolicy::Outward};
    /// How clearly negative the volume of a piece must be for Outward to flip it, see orient().
    Scalar insideOutVolumeRatio{0.1};
};

/// What each step of repair() found and changed; vertex indices are output indices.
struct Report {
    std::size_t inputVertices{0};
    std::size_t inputFaces{0};
    std::size_t outputVertices{0};
    std::size_t outputFaces{0};
    std::size_t facesWithBadIndex{0};         ///< dropped
    std::size_t facesWithNonFiniteVertex{0};  ///< dropped
    std::size_t weldedVertices{0};            ///< merged into another vertex
    std::size_t repeatedIndexFaces{0};        ///< dropped
    std::size_t zeroAreaFaces{0};             ///< kept
    std::size_t sameDuplicateFaces{0};        ///< dropped, see removeDuplicateFaces()
    std::size_t oppositeDuplicateFaces{0};    ///< dropped, see removeDuplicateFaces()
    std::size_t components{0};                ///< pieces before the orientation cuts, see OrientResult
    std::size_t flippedFaces{0};
    std::size_t orientationCuts{0};
    std::size_t unreferencedVertices{0};  ///< dropped
    /// The epsilon actually used; 0 when only bit-identical positions were merged, see weld().
    Scalar weldEpsilon{0};
    /// The edges that had more than two faces and were cut down to at most two, sorted. Each is given by the
    /// output indices of its two original vertices; the output may have no edge between them.
    std::vector<std::array<Index, 2>> nonManifoldEdges;
    /// The bowties, sorted; they are left for buildMesh() to split.
    std::vector<Index> nonManifoldVertices;
    /// The seams of the non-manifold cuts, then those of the orientation cuts. A non-manifold seam may have
    /// one end shared, when splitting that end would have torn an edge with two faces.
    std::vector<CutSeam> cutSeams;
};

/// The repaired mesh and how it relates to the input.
struct Result {
    IndexedMesh mesh;
    Report report;
    /// Input vertex -> output vertex, cInvalidIndex if removed. A vertex that a cut split maps to the output
    /// vertex it kept; the copies are listed in `report.cutSeams` only.
    std::vector<Index> vertexMap;
    std::vector<Index> faceMap;             ///< output face -> input face
    std::vector<std::uint8_t> faceFlipped;  ///< per output face: 1 if its corners 1 and 2 were swapped
};

/// Why repair() failed, with the corrupt faces it counted.
///
/// The corrupt-face counts are 0 for TooManyElements, which is checked before any face is looked at.
struct Failure {
    Error error{Error::TooManyCorruptFaces};
    std::size_t facesWithBadIndex{0};
    std::size_t facesWithNonFiniteVertex{0};
    std::size_t totalFaces{0};
};

/// Turns a triangle soup into a mesh that buildMesh() accepts.
///
/// The steps, in this order; each function documents what it changes:
/// - check fitsMeshIds(), else fail with TooManyElements;
/// - dropCorruptFaces(), and fail with TooManyCorruptFaces when there were too many;
/// - weld(), removeDegenerateFaces(), removeDuplicateFaces();
/// - cutNonManifoldEdges(), orient();
/// - findNonManifoldVertices(), which only reports;
/// - removeUnreferencedVertices().
///
/// It never fails because of the mesh's shape. In the output every edge has at most two faces, which run
/// along it in opposite directions, and no face repeats an index. The result is byte-identical natively and
/// in wasm, unless the signed volume of a piece is within rounding error of the flip threshold (see
/// orient()).
///
/// The size limit is checked on the input only: in theory the copies made by the cuts could push the output
/// over buildMesh()'s limit (about 4G elements).
///
/// \param mesh Pass it with `std::move` when it isn't needed afterwards.
std::expected<Result, Failure> repair(IndexedMesh mesh, const Options& options = {});

/// The report repair() would give, without changing the mesh.
///
/// It runs the whole repair on a copy, so it costs as much.
std::expected<Report, Failure> analyze(const IndexedMesh& mesh, const Options& options = {});

}  // namespace Geom::Repair
