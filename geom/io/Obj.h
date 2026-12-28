#pragma once

#include <array>
#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "geom/core/Types.h"
#include "geom/indexed/IndexedMesh.h"
#include "geom/io/ReadError.h"

namespace Geom {

/// The content of an OBJ file, with polygons split into triangles.
///
/// Entries keep the file's order and numbering: the k-th `v` line is position k, the same for `vt` and `vn`,
/// and unused and duplicate entries stay. The corner and face arrays are always parallel to `mesh.triangles`.
struct ObjData {
    IndexedMesh mesh;
    std::vector<Vec2> texCoords;  ///< `vt` as (u, v)
    std::vector<Vec3> normals;    ///< `vn` as written (not normalized)
    /// Per triangle corner the index into texCoords, cInvalidIndex where the corner has no `vt`.
    std::vector<std::array<Index, 3>> cornerTexCoords;
    /// Per triangle corner the index into normals, cInvalidIndex where the corner has no `vn`.
    std::vector<std::array<Index, 3>> cornerNormals;
    /// Per triangle the index into materialNames, cInvalidIndex before the first `usemtl`.
    std::vector<Index> faceMaterials;
    std::vector<std::string> materialNames;      ///< in the order of their first `usemtl`
    std::vector<std::string> materialLibraries;  ///< `mtllib` names as written, in file order
    /// Compares values: NaN differs from itself, -0.0 equals +0.0.
    bool operator==(const ObjData&) const = default;
};

/// Reads OBJ text; an empty file, or one without data, gives an empty ObjData.
///
/// Directives (in any case; every other line, such as `o`, `g`, `s`, `l`, `p` or curves, is skipped):
/// - `v`: at least 3 numbers. More, such as w or a colour, must be numbers too and are dropped.
/// - `vt`: 1 to 3 numbers, kept as (u, v) with v = 0 when missing.
/// - `vn`: exactly 3 numbers.
/// - `f`: at least 3 corners `v`, `v/vt`, `v//vn` or `v/vt/vn`; the forms may mix within a face. A polygon
///   becomes the fan (c0, ck, ck+1), k = 1 .. n - 2, with every corner's vt and vn. Repeated corners are kept
///   (Repair::repair() drops what degenerates).
/// - `usemtl`, `mtllib`: the trimmed rest of the line is one name, `#` included (`usemtl Material #1`,
///   `mtllib a#b.mtl`).
///
/// Numbers are doubles, see parseScalar(). Indices are 1-based and may have one leading `+`. Negative ones
/// count back from the latest entry so far; positive ones may refer to entries defined later.
///
/// Whole-line comments, backslash continuations and a leading UTF-8 BOM follow TextScanner:
/// - In `v`, `vt`, `vn` and `f` a word starting with `#` ends the data (`v 1 2 3 # note`), while a `#` inside
///   a word (`3#x`) makes it a bad number or corner.
/// - A backslash at the end of a line always continues it, even after another one: a `usemtl` name ending in
///   two backslashes keeps one before a blank line or the end of the text, and otherwise takes in the next
///   line.
///
/// Errors, each at its exact offset and line, also on continued lines:
/// - UnexpectedEnd: a missing number, corner or name, at the statement's end or its trailing comment.
/// - InvalidNumber: a word that isn't a number.
/// - UnexpectedToken: an extra word after `vt` or `vn`.
/// - InvalidIndex: a malformed corner (at the corner), or an index that isn't a non-zero integer of at most
///   64 bits (at the index).
/// - IndexOutOfRange: an index that refers to nothing. A negative one that reaches before the first entry and
///   one above 4294967295 (0-based >= cInvalidIndex) fail at once; other positive ones are checked after the
///   last line, so errors found while reading come first.
/// - TooManyElements: more vertices or triangles than fitsMeshIds() allows, or more material names than an
///   Index counts.
std::expected<ObjData, ReadError> readObj(std::span<const std::byte> bytes);

/// Writes OBJ text that readObj() reads back as the same data, bit for bit (except a NaN's sign and payload).
///
/// The text has LF line ends and is the same natively and in wasm. In order:
/// - `# NACad` and the `mtllib` lines;
/// - every `v`, `vt` and `vn`, unused ones too. Numbers are the shortest text of each double, non-finite ones
///   `nan`, `-nan`, `inf` or `-inf`;
/// - the faces, with 1-based indices in the shortest form each corner needs, and a `usemtl` line whenever the
///   material changes. Names no face has used yet get a `usemtl` line in their place in the order (before
///   the face that needs a later one, or at the end), so materialNames round-trips.
///
/// \return `std::nullopt` for data that wouldn't read back the same:
/// - an out-of-range index, or corner or face arrays of the wrong length;
/// - a face without a material after one with a material;
/// - a duplicate material name;
/// - a material or library name that is empty, has leading or trailing whitespace or a line break, or ends
///   with a backslash (`#` is fine).
std::optional<std::vector<std::byte>> writeObj(const ObjData& data);

/// Writes the mesh as OBJ: the `# NACad` header, `v` lines and `f` lines only.
///
/// \return `std::nullopt` for an out-of-range index.
std::optional<std::vector<std::byte>> writeObj(const IndexedMesh& mesh);

}  // namespace Geom
