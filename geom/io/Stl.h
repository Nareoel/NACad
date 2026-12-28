#pragma once

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include "geom/indexed/IndexedMesh.h"
#include "geom/io/ReadError.h"

namespace Geom {

enum class StlFormat { Ascii, Binary };

/// Tells binary from ASCII STL; the first rule that fits decides.
///
/// - Binary when the size is exactly 84 + 50 n bytes (n = the little-endian face count at byte 80), even if
///   the header starts with `solid`.
/// - Ascii when the text starts with `solid` (any case) after an optional UTF-8 BOM and whitespace.
/// - Binary otherwise; readStl() then reports Truncated or TrailingData (or Empty for no bytes).
StlFormat detectStlFormat(std::span<const std::byte> bytes);

/// Reads binary or ASCII STL (see detectStlFormat()) into a triangle soup.
///
/// Face f uses positions 3 f, 3 f + 1 and 3 f + 2, in file order; Repair::repair() welds them. Stored normals
/// and binary attributes are skipped, NaN and infinite coordinates are kept. ASCII coordinates are read as
/// float32 (parseFloat32()), as the format defines, so both formats give the same mesh for the same data.
///
/// ASCII details:
/// - Keywords may have any case, and several `solid` blocks are appended to one mesh.
/// - The solid name is the rest of the `solid` line, so a whole ASCII STL on one line isn't supported. The
///   name after `endsolid` isn't compared with it.
/// - The three words of a facet normal must be there but aren't parsed.
/// - After the last `endsolid` line only whitespace and control bytes (below 0x20, and 0x7F, e.g. Ctrl-Z or
///   NUL padding) may follow.
///
/// Errors:
/// - Empty: no bytes at all.
/// - Truncated: binary shorter than 84 bytes, or than 84 + 50 n; the offset is the size.
/// - TrailingData: binary longer than 84 + 50 n bytes; the offset is 84 + 50 n.
/// - UnexpectedToken: an ASCII word other than the keyword that must stand there, also after the last
///   `endsolid` line.
/// - InvalidNumber: a vertex coordinate that parseFloat32() rejects.
/// - UnexpectedEnd: the text ends before `endsolid`.
/// - TooManyElements: more faces than fitsMeshIds() allows for the soup.
std::expected<IndexedMesh, ReadError> readStl(std::span<const std::byte> bytes);

/// Writes the mesh as STL, with the corners of every face written out (a soup) as float32.
///
/// The normals are the triangleNormal() of those float32 corners, zero for a degenerate face, so reading a
/// file writeStl() made and writing it in the same format with the same build gives the same bytes. Between
/// native and wasm builds a normal may rarely differ in its last float32 bit. A coordinate beyond the float
/// range becomes +-inf.
/// - Binary: the header is `NACad binary STL`, zero-padded (it never starts with `solid`), and every
///   attribute is 0.
/// - ASCII: one block from `solid NACad` to `endsolid NACad`. Numbers are the shortest text of the
///   float32 value.
///
/// \return `std::nullopt` for an out-of-range index or more faces than a 32-bit count holds.
std::optional<std::vector<std::byte>> writeStl(const IndexedMesh& mesh, StlFormat format = StlFormat::Binary);

}  // namespace Geom
