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

enum class Error {
    TooManyElements,  // too many vertices or faces for the ids of the half-edge Mesh (fitsMeshIds())
    TooManyCorruptFaces,
};

// the weld epsilon used when Options::weldEpsilon is empty, relative to the bounding-box diagonal of
// the vertices that faces use
constexpr Scalar cRelativeWeldEpsilon = 1e-6;

struct Options {
    std::optional<Scalar> weldEpsilon;  // absolute; <= 0 merges bit-identical positions only
    // clamped to [0, 1], NaN counts as 0: 0 = reject any corrupt face, 1 = never reject
    double maxCorruptFaceRatio{0.01};
    OrientationPolicy orientation{OrientationPolicy::Outward};
    Scalar insideOutVolumeRatio{0.1};
};

struct Report {
    std::size_t inputVertices{0};
    std::size_t inputFaces{0};
    std::size_t outputVertices{0};
    std::size_t outputFaces{0};
    std::size_t facesWithBadIndex{0};         // dropped
    std::size_t facesWithNonFiniteVertex{0};  // dropped
    std::size_t weldedVertices{0};
    std::size_t repeatedIndexFaces{0};  // dropped
    std::size_t zeroAreaFaces{0};       // kept
    std::size_t sameDuplicateFaces{0};
    std::size_t oppositeDuplicateFaces{0};
    std::size_t components{0};
    std::size_t flippedFaces{0};
    std::size_t orientationCuts{0};
    std::size_t unreferencedVertices{0};
    // the value actually used; 0 for exact merging (epsilon <= 0 or NaN, or a grid too fine for int64 cells)
    Scalar weldEpsilon{0};
    // the edges that had more than two faces and were cut down to at most two, in the output indices of the
    // vertices that kept the originals; sorted
    std::vector<std::array<Index, 2>> nonManifoldEdges;
    std::vector<Index> nonManifoldVertices;  // output indices, sorted; bowties, left for the half-edge mesh
    // output indices; non-manifold cuts first, then orientation cuts. A non-manifold seam may have one end
    // shared, when splitting that end would have torn an edge with two faces
    std::vector<CutSeam> cutSeams;
};

struct Result {
    IndexedMesh mesh;
    Report report;
    // input vertex -> output vertex, cInvalidIndex if removed. A vertex that a cut split maps to the output
    // vertex it kept; the copies the cut made are listed in report.cutSeams only
    std::vector<Index> vertexMap;
    std::vector<Index> faceMap;             // output face -> input face
    std::vector<std::uint8_t> faceFlipped;  // per output face: 1 if its corners 1 and 2 were swapped
};

// the corrupt-face counts are 0 for TooManyElements, which is checked before any face is looked at
struct Failure {
    Error error{Error::TooManyCorruptFaces};
    std::size_t facesWithBadIndex{0};
    std::size_t facesWithNonFiniteVertex{0};
    std::size_t totalFaces{0};
};

// fails with TooManyElements when the input breaks fitsMeshIds() (checked first); then dropCorruptFaces
// (fails when more than maxCorruptFaceRatio of the faces are corrupt) -> weld -> removeDegenerateFaces ->
// removeDuplicateFaces -> cutNonManifoldEdges -> orient -> findNonManifoldVertices ->
// removeUnreferencedVertices. Pass the mesh with std::move when the input isn't needed afterwards. The size
// limit is checked on the input only: in theory the seam copies could push buildMesh() of the output over it
// (about 4G elements).
std::expected<Result, Failure> repair(IndexedMesh mesh, const Options& options = {});

// the report repair() would give, without changing the mesh
std::expected<Report, Failure> analyze(const IndexedMesh& mesh, const Options& options = {});

}  // namespace Geom::Repair
