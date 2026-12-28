#include "geom/repair/Weld.h"
#include "geom/core/BoundingBox.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>

namespace Geom::Repair {

namespace {

using CellKey = std::array<std::int64_t, 3>;
using BitsKey = std::array<std::uint64_t, 3>;

// cells a hair larger than epsilon, so rounding in the cell coordinates can't put two points within epsilon
// two cells apart
constexpr Scalar cCellScale = 1.0 + 0x1p-16;
// keeps the cell coordinates and their neighbours far inside int64
constexpr Scalar cMaxCellCoordinate = 0x1p62;
// 2^64 / golden ratio ("Fibonacci hashing", also used by boost::hash_combine): multiplying spreads every
// input bit over the whole word, so similar keys land in different buckets
constexpr std::uint64_t cGoldenRatio64 = 0x9E3779B97F4A7C15u;

struct CellHash {
    // Teschner et al. 2003, "Optimized Spatial Hashing for Collision Detection of Deformable Objects"
    std::size_t operator()(const CellKey& cell) const noexcept {
        const auto x = static_cast<std::uint64_t>(cell[0]) * 73856093u;
        const auto y = static_cast<std::uint64_t>(cell[1]) * 19349663u;
        const auto z = static_cast<std::uint64_t>(cell[2]) * 83492791u;
        return static_cast<std::size_t>(x ^ y ^ z);
    }
};

struct BitsHash {
    std::size_t operator()(const BitsKey& bits) const noexcept {
        std::uint64_t hash = bits[0];
        hash = hash * cGoldenRatio64 ^ bits[1];
        hash = hash * cGoldenRatio64 ^ bits[2];
        // size_t is 32-bit in wasm: fold the high half into the low half before it is cut off
        return static_cast<std::size_t>(hash ^ (hash >> 32));
    }
};

using ExactMap = std::unordered_map<BitsKey, Index, BitsHash>;

Index sAppend(std::vector<Vec3>& welded, const Vec3& position) {
    welded.push_back(position);
    return static_cast<Index>(welded.size() - 1);
}

// stableNorm() neither overflows for huge nor underflows for tiny differences
bool sWithin(const Vec3& a, const Vec3& b, Scalar epsilon) { return (a - b).stableNorm() <= epsilon; }

BitsKey sBits(const Vec3& position) {
    BitsKey bits{};
    for (int axis = 0; axis < 3; ++axis) {
        const Scalar value = position[axis] == Scalar{0} ? Scalar{0} : position[axis];
        bits[axis] = std::bit_cast<std::uint64_t>(value);
    }
    return bits;
}

Index sWeldExactly(ExactMap& vertexOfBits, std::vector<Vec3>& welded, const Vec3& position) {
    const auto [it, inserted] = vertexOfBits.try_emplace(sBits(position), cInvalidIndex);
    if (inserted) {
        it->second = sAppend(welded, position);
    }
    return it->second;
}

// empty when the cell coordinates leave the safe range, which only an unreferenced vertex can do
std::optional<CellKey> sCell(const Vec3& position, const Vec3& origin, Scalar cellSize) {
    CellKey cell{};
    for (int axis = 0; axis < 3; ++axis) {
        const Scalar coordinate = std::floor((position[axis] - origin[axis]) / cellSize);
        if (!(std::abs(coordinate) <= cMaxCellCoordinate)) {
            return std::nullopt;
        }
        cell[axis] = static_cast<std::int64_t>(coordinate);
    }
    return cell;
}

std::vector<Index> sWeldOnGrid(const std::vector<Vec3>& positions, const Vec3& origin, Scalar epsilon,
                               std::vector<Vec3>& welded) {
    const Scalar cellSize = epsilon * cCellScale;
    std::unordered_map<CellKey, std::vector<Index>, CellHash> grid;
    ExactMap outsideGrid;
    std::vector<Index> vertexMap;
    vertexMap.reserve(positions.size());
    for (const auto& position : positions) {
        if (!position.allFinite()) {
            vertexMap.push_back(sAppend(welded, position));
            continue;
        }
        const auto cell = sCell(position, origin, cellSize);
        if (!cell) {
            vertexMap.push_back(sWeldExactly(outsideGrid, welded, position));
            continue;
        }
        Index match = cInvalidIndex;
        for (std::int64_t dx = -1; dx <= 1; ++dx) {
            for (std::int64_t dy = -1; dy <= 1; ++dy) {
                for (std::int64_t dz = -1; dz <= 1; ++dz) {
                    const auto it = grid.find({(*cell)[0] + dx, (*cell)[1] + dy, (*cell)[2] + dz});
                    if (it == grid.end()) {
                        continue;
                    }
                    for (const Index candidate : it->second) {
                        if (candidate < match && sWithin(welded[candidate], position, epsilon)) {
                            match = candidate;
                        }
                    }
                }
            }
        }
        if (match == cInvalidIndex) {
            match = sAppend(welded, position);
            grid[*cell].push_back(match);
        }
        vertexMap.push_back(match);
    }
    return vertexMap;
}

std::vector<Index> sWeldExact(const std::vector<Vec3>& positions, std::vector<Vec3>& welded) {
    ExactMap vertexOfBits;
    std::vector<Index> vertexMap;
    vertexMap.reserve(positions.size());
    for (const auto& position : positions) {
        vertexMap.push_back(position.allFinite() ? sWeldExactly(vertexOfBits, welded, position)
                                                 : sAppend(welded, position));
    }
    return vertexMap;
}

}  // namespace

WeldResult weld(IndexedMesh mesh, Scalar epsilon) {
    // only vertices that faces use, so an unused outlier can't force the exact path for the whole mesh
    BoundingBox box;
    for (const auto& triangle : mesh.triangles) {
        for (const Index vertex : triangle) {
            if (mesh.positions[vertex].allFinite()) {
                box.extend(mesh.positions[vertex]);
            }
        }
    }
    // the division is NaN or infinite when the box overflows, and the comparison then picks the exact path
    const bool useGrid = epsilon > Scalar{0} && box.sizes().maxCoeff() / epsilon <= cMaxCellCoordinate;

    WeldResult result;
    result.usedGrid = useGrid;
    std::vector<Vec3> welded;
    result.vertexMap = useGrid ? sWeldOnGrid(mesh.positions, box.min(), epsilon, welded)
                               : sWeldExact(mesh.positions, welded);
    result.weldedVertices = mesh.positions.size() - welded.size();
    for (auto& triangle : mesh.triangles) {
        for (auto& index : triangle) {
            index = result.vertexMap[index];
        }
    }
    mesh.positions = std::move(welded);
    result.mesh = std::move(mesh);
    return result;
}

}  // namespace Geom::Repair
