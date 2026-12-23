#include "geom/repair/Repair.h"
#include "geom/core/BoundingBox.h"
#include "geom/repair/CorruptFaces.h"
#include "geom/repair/FaceCleanup.h"
#include "geom/repair/Manifold.h"
#include "geom/repair/Weld.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <utility>

namespace Geom::Repair {

namespace {

// stableNorm() keeps the diagonal of a huge box from overflowing to infinity
Scalar sUsedDiagonal(const IndexedMesh& mesh) {
    BoundingBox box;
    for (const auto& triangle : mesh.triangles) {
        for (const Index vertex : triangle) {
            box.extend(mesh.positions[vertex]);
        }
    }
    return box.sizes().stableNorm();
}

std::size_t sAllowedCorruptFaces(double ratio, std::size_t faces) {
    const double clamped = std::isnan(ratio) ? 0.0 : std::clamp(ratio, 0.0, 1.0);
    // the factor absorbs the rounding of the product, so that 0.29 x 100 allows 29 faces, not 28
    return static_cast<std::size_t>(std::floor(clamped * static_cast<double>(faces) * (1.0 + 1e-12)));
}

[[maybe_unused]] bool sIsValidPair(const std::array<Index, 2>& pair, std::size_t vertexCount) {
    return pair[0] < vertexCount && pair[1] < vertexCount;
}

std::array<Index, 2> sMapPair(const std::array<Index, 2>& pair, const std::vector<Index>& vertexMap) {
    return {vertexMap[pair[0]], vertexMap[pair[1]]};
}

}  // namespace

std::expected<Result, Failure> repair(IndexedMesh mesh, const Options& options) {
    Report report;
    report.inputVertices = mesh.positions.size();
    report.inputFaces = mesh.triangles.size();
    if (!fitsMeshIds(report.inputVertices, report.inputFaces)) {
        return std::unexpected(Failure{.error = Error::TooManyElements, .totalFaces = report.inputFaces});
    }

    auto corrupt = dropCorruptFaces(std::move(mesh));
    report.facesWithBadIndex = corrupt.facesWithBadIndex;
    report.facesWithNonFiniteVertex = corrupt.facesWithNonFiniteVertex;
    const auto corruptFaces = corrupt.facesWithBadIndex + corrupt.facesWithNonFiniteVertex;
    if (corruptFaces > sAllowedCorruptFaces(options.maxCorruptFaceRatio, report.inputFaces)) {
        return std::unexpected(Failure{Error::TooManyCorruptFaces, corrupt.facesWithBadIndex,
                                       corrupt.facesWithNonFiniteVertex, report.inputFaces});
    }

    report.weldEpsilon =
        options.weldEpsilon ? *options.weldEpsilon : cRelativeWeldEpsilon * sUsedDiagonal(corrupt.mesh);
    auto welded = weld(std::move(corrupt.mesh), report.weldEpsilon);
    report.weldedVertices = welded.weldedVertices;
    // a non-positive or NaN epsilon, or a grid too fine for int64 cells, merges bit-identical positions only
    if (!welded.usedGrid) {
        report.weldEpsilon = Scalar{0};
    }

    auto degenerate = removeDegenerateFaces(std::move(welded.mesh));
    report.repeatedIndexFaces = degenerate.repeatedIndexFaces;
    report.zeroAreaFaces = degenerate.zeroAreaFaces;

    auto duplicates = removeDuplicateFaces(std::move(degenerate.mesh));
    report.sameDuplicateFaces = duplicates.sameDuplicateFaces;
    report.oppositeDuplicateFaces = duplicates.oppositeDuplicateFaces;

    auto cut = cutNonManifoldEdges(std::move(duplicates.mesh));
    auto oriented = orient(std::move(cut.mesh), options.orientation, options.insideOutVolumeRatio);
    report.components = oriented.components;
    report.flippedFaces = oriented.flippedFaces;
    report.orientationCuts = oriented.orientationCuts;
    const auto nonManifoldVertices = findNonManifoldVertices(oriented.mesh);

    auto compact = removeUnreferencedVertices(std::move(oriented.mesh));
    report.unreferencedVertices = compact.unreferencedVertices;
    const auto& finalIndex = compact.vertexMap;

    for (const auto& edge : cut.nonManifoldEdges) {
        const auto mapped = sMapPair(edge, finalIndex);
        report.nonManifoldEdges.push_back({std::min(mapped[0], mapped[1]), std::max(mapped[0], mapped[1])});
    }
    std::ranges::sort(report.nonManifoldEdges);
    for (const Index vertex : nonManifoldVertices) {
        report.nonManifoldVertices.push_back(finalIndex[vertex]);
    }
    std::ranges::sort(report.nonManifoldVertices);
    for (const auto* seams : {&cut.cutSeams, &oriented.cutSeams}) {
        for (const auto& seam : *seams) {
            report.cutSeams.push_back({sMapPair(seam.original, finalIndex), sMapPair(seam.copy, finalIndex)});
            // both sides of a seam are used by faces, so neither can have been removed
            assert(sIsValidPair(report.cutSeams.back().original, compact.mesh.positions.size()));
            assert(sIsValidPair(report.cutSeams.back().copy, compact.mesh.positions.size()));
        }
    }

    Result result;
    result.vertexMap.reserve(welded.vertexMap.size());
    for (const Index vertex : welded.vertexMap) {
        result.vertexMap.push_back(finalIndex[vertex]);
    }
    result.faceMap.reserve(duplicates.faceMap.size());
    for (const Index face : duplicates.faceMap) {
        result.faceMap.push_back(corrupt.faceMap[degenerate.faceMap[face]]);
    }
    result.faceFlipped = std::move(oriented.faceFlipped);
    report.outputVertices = compact.mesh.positions.size();
    report.outputFaces = compact.mesh.triangles.size();
    // cutNonManifoldEdges guarantees it; checked in debug builds only, since it costs a full edge table
    assert(countNonManifoldEdges(compact.mesh) == 0);
    result.mesh = std::move(compact.mesh);
    result.report = std::move(report);
    return result;
}

std::expected<Report, Failure> analyze(const IndexedMesh& mesh, const Options& options) {
    return repair(mesh, options).transform([](Result&& result) { return std::move(result.report); });
}

}  // namespace Geom::Repair
