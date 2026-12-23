#include "geom/repair/FaceCleanup.h"
#include "geom/indexed/Normals.h"

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <utility>

namespace Geom::Repair {

namespace {

// 2^64 / golden ratio (Fibonacci hashing): spreads every input bit over the whole word
constexpr std::uint64_t cGoldenRatio64 = 0x9E3779B97F4A7C15u;

struct TriangleHash {
    std::size_t operator()(const Triangle& triangle) const noexcept {
        std::uint64_t hash = triangle[0];
        hash = hash * cGoldenRatio64 ^ triangle[1];
        hash = hash * cGoldenRatio64 ^ triangle[2];
        // size_t is 32-bit in wasm: fold the high half into the low half before it is cut off
        return static_cast<std::size_t>(hash ^ (hash >> 32));
    }
};

bool sHasRepeatedIndex(const Triangle& triangle) {
    return triangle[0] == triangle[1] || triangle[1] == triangle[2] || triangle[0] == triangle[2];
}

bool sIsCyclicRotation(const Triangle& a, const Triangle& b) {
    return b == a || b == Triangle{a[1], a[2], a[0]} || b == Triangle{a[2], a[0], a[1]};
}

Triangle sSorted(Triangle triangle) {
    std::ranges::sort(triangle);
    return triangle;
}

}  // namespace

DegenerateFacesResult removeDegenerateFaces(IndexedMesh mesh) {
    DegenerateFacesResult result;
    std::vector<Triangle> kept;
    kept.reserve(mesh.triangles.size());
    for (std::size_t face = 0; face < mesh.triangles.size(); ++face) {
        const Triangle& triangle = mesh.triangles[face];
        if (sHasRepeatedIndex(triangle)) {
            ++result.repeatedIndexFaces;
            continue;
        }
        if (crossProduct(mesh, triangle) == Vec3::Zero()) {
            ++result.zeroAreaFaces;
        }
        kept.push_back(triangle);
        result.faceMap.push_back(static_cast<Index>(face));
    }
    mesh.triangles = std::move(kept);
    result.mesh = std::move(mesh);
    return result;
}

DuplicateFacesResult removeDuplicateFaces(IndexedMesh mesh) {
    const auto faceCount = mesh.triangles.size();
    std::unordered_map<Triangle, Index, TriangleHash> groupOfKey;
    std::vector<Index> groupOfFace(faceCount);
    std::vector<Index> firstFaceOfGroup;
    std::vector<std::uint8_t> groupHasBothWindings;
    for (std::size_t face = 0; face < faceCount; ++face) {
        const auto [it, inserted] = groupOfKey.try_emplace(sSorted(mesh.triangles[face]),
                                                           static_cast<Index>(firstFaceOfGroup.size()));
        const Index group = it->second;
        if (inserted) {
            firstFaceOfGroup.push_back(static_cast<Index>(face));
            groupHasBothWindings.push_back(0);
        } else if (!sIsCyclicRotation(mesh.triangles[firstFaceOfGroup[group]], mesh.triangles[face])) {
            groupHasBothWindings[group] = 1;
        }
        groupOfFace[face] = group;
    }

    DuplicateFacesResult result;
    std::vector<Triangle> kept;
    kept.reserve(faceCount);
    for (std::size_t face = 0; face < faceCount; ++face) {
        const Index group = groupOfFace[face];
        if (groupHasBothWindings[group] != 0) {
            ++result.oppositeDuplicateFaces;
            continue;
        }
        if (firstFaceOfGroup[group] != face) {
            ++result.sameDuplicateFaces;
            continue;
        }
        kept.push_back(mesh.triangles[face]);
        result.faceMap.push_back(static_cast<Index>(face));
    }
    mesh.triangles = std::move(kept);
    result.mesh = std::move(mesh);
    return result;
}

UnreferencedVerticesResult removeUnreferencedVertices(IndexedMesh mesh) {
    UnreferencedVerticesResult result;
    result.vertexMap.assign(mesh.positions.size(), cInvalidIndex);
    std::vector<Vec3> used;
    for (auto& triangle : mesh.triangles) {
        for (auto& index : triangle) {
            if (result.vertexMap[index] == cInvalidIndex) {
                result.vertexMap[index] = static_cast<Index>(used.size());
                used.push_back(mesh.positions[index]);
            }
            index = result.vertexMap[index];
        }
    }
    result.unreferencedVertices = mesh.positions.size() - used.size();
    mesh.positions = std::move(used);
    result.mesh = std::move(mesh);
    return result;
}

}  // namespace Geom::Repair
