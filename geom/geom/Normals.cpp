#include "geom/Normals.h"

#include <cmath>

namespace Geom {

namespace {

// its length is twice the triangle area; take it with stableNorm(), since norm() underflows for tiny faces
Vec3 sCrossProduct(const IndexedMesh& mesh, const Triangle& triangle) {
    const Vec3& p0 = mesh.positions[triangle[0]];
    return (mesh.positions[triangle[1]] - p0).cross(mesh.positions[triangle[2]] - p0);
}

// normalized() returns non-unit vectors below ~1e-154; stableNormalized() divides 0 by 0 for zero
Vec3 sSafeNormalized(const Vec3& v) {
    if (v.cwiseAbs().maxCoeff() == Scalar{0}) {
        return Vec3::Zero();
    }
    return v.stableNormalized();
}

// atan2 stays accurate near 0 and pi, unlike acos; stableNorm() keeps tiny triangles from underflowing to 0
Scalar sAngle(const Vec3& a, const Vec3& b) { return std::atan2(a.cross(b).stableNorm(), a.dot(b)); }

}  // namespace

std::optional<std::vector<Scalar>> faceAreas(const IndexedMesh& mesh) {
    if (!hasValidIndices(mesh)) {
        return std::nullopt;
    }
    std::vector<Scalar> areas;
    areas.reserve(mesh.triangles.size());
    for (const auto& triangle : mesh.triangles) {
        areas.push_back(sCrossProduct(mesh, triangle).stableNorm() / Scalar{2});
    }
    return areas;
}

std::optional<std::vector<Vec3>> faceNormals(const IndexedMesh& mesh) {
    if (!hasValidIndices(mesh)) {
        return std::nullopt;
    }
    std::vector<Vec3> normals;
    normals.reserve(mesh.triangles.size());
    for (const auto& triangle : mesh.triangles) {
        normals.push_back(sSafeNormalized(sCrossProduct(mesh, triangle)));
    }
    return normals;
}

std::optional<std::vector<Vec3>> vertexNormals(const IndexedMesh& mesh, NormalWeighting weighting) {
    if (!hasValidIndices(mesh)) {
        return std::nullopt;
    }
    std::vector<Vec3> normals(mesh.positions.size(), Vec3::Zero());
    for (const auto& triangle : mesh.triangles) {
        const Vec3 cross = sCrossProduct(mesh, triangle);
        if (weighting == NormalWeighting::Area) {
            for (const auto index : triangle) {
                normals[index] += cross;
            }
            continue;
        }
        const Vec3 faceNormal = sSafeNormalized(cross);
        for (int corner = 0; corner < 3; ++corner) {
            const Vec3& p = mesh.positions[triangle[corner]];
            const Vec3 a = mesh.positions[triangle[(corner + 1) % 3]] - p;
            const Vec3 b = mesh.positions[triangle[(corner + 2) % 3]] - p;
            normals[triangle[corner]] += sAngle(a, b) * faceNormal;
        }
    }
    for (auto& normal : normals) {
        normal = sSafeNormalized(normal);
    }
    return normals;
}

}  // namespace Geom
