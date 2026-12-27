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

// the content of an OBJ file. Entries keep the file's order and numbering (the k-th v line is position k, the
// same for vt and vn; unused and duplicate entries stay), polygons are split into triangles. The corner and
// face arrays are always parallel to mesh.triangles, with cInvalidIndex where a corner has no vt or vn (also
// when the file has none at all) and for faces before the first usemtl.
struct ObjData {
    IndexedMesh mesh;
    std::vector<Vec2> texCoords;                        // vt (u, v)
    std::vector<Vec3> normals;                          // vn, as written (not normalized)
    std::vector<std::array<Index, 3>> cornerTexCoords;  // per triangle corner, index into texCoords
    std::vector<std::array<Index, 3>> cornerNormals;    // per triangle corner, index into normals
    std::vector<Index> faceMaterials;                   // per triangle, index into materialNames
    std::vector<std::string> materialNames;             // in the order of their first usemtl
    std::vector<std::string> materialLibraries;         // mtllib names as written, in file order
    // compares values: NaN differs from itself, -0.0 equals +0.0
    bool operator==(const ObjData&) const = default;
};

// reads OBJ text. v, vt, vn, f, usemtl and mtllib are read, directives in any case; every other line (o, g,
// s, l, p, curves, unknown words) is skipped. Numbers are doubles (parseScalar()): v takes at least 3 (more,
// such as w or a colour, must be numbers and are dropped), vt 1 to 3 (kept as (u, v), v = 0 when missing),
// vn exactly 3. A face corner is v, v/vt, v//vn or v/vt/vn (the forms may mix within a face); indices are
// 1-based, negative ones count back from the latest entry so far, positive ones may refer to entries defined
// later and are checked at the end of the file, except one above 4294967295 (0-based >= cInvalidIndex),
// which fails at once. A polygon of n >= 3 corners becomes the fan (c0, ck, ck+1), k = 1 .. n - 2, with
// every corner's vt and vn; repeated corners are kept (repair() drops what degenerates). usemtl takes the
// rest of the line as the material name, mtllib the rest of the line as one library name, '#' included
// ("usemtl Material #1", "mtllib a#b.mtl"); a backslash at the end of a line always continues it, even after
// another one: "usemtl a\\" before a blank line or the end of the text gives the name "a\", before data it
// joins that data into the name; writeObj() refuses names that end in a backslash. Whole-line comments,
// backslash continuations and a leading UTF-8 BOM follow TextScanner; in v, vt, vn and f a word starting with
// '#' ends the data ("v 1 2 3 # note"), while a '#' inside a word ("3#x") makes it a bad number or corner. An
// empty file, or one without data, gives an empty ObjData. Errors: a missing number, corner or name ->
// UnexpectedEnd, a bad number -> InvalidNumber, extra words after vt or vn -> UnexpectedToken, a malformed
// corner or index -> InvalidIndex, an index that refers to nothing -> IndexOutOfRange (errors found while
// reading come first; forward references are checked after the last line), more than fitsMeshIds() allows
// (or more material names than an Index counts) -> TooManyElements.
std::expected<ObjData, ReadError> readObj(std::span<const std::byte> bytes);

// OBJ text with LF line ends: "# NACad", the mtllib lines, every v, vt and vn (unused ones too), then the
// faces with 1-based indices in the shortest form each corner needs, and "usemtl name" whenever the material
// changes. Numbers are the shortest std::to_chars text of each double (non-finite ones as nan, -nan, inf,
// -inf), so readObj(writeObj(d)) gives d back bit for bit (except a NaN's sign and payload) and the text is
// the same natively and in wasm. Material names that were never used get a usemtl line in their place in the
// order (before the face that needs a later one, or at the end), so materialNames round-trip too.
// std::nullopt for data that can't be written and read back the same: an out-of-range index, corner or face
// arrays of the wrong length, a face without a material after one with a material, a duplicate material name,
// or a name that is empty, has leading or trailing whitespace or a line break, or ends with a backslash ('#'
// is fine: the line starts with usemtl or mtllib, so readObj() keeps it in the name).
std::optional<std::vector<std::byte>> writeObj(const ObjData& data);

// the mesh as OBJ: the header, v lines and f lines only; std::nullopt for an out-of-range index
std::optional<std::vector<std::byte>> writeObj(const IndexedMesh& mesh);

}  // namespace Geom
