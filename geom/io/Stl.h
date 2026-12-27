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

// Binary when the size is exactly 84 + 50 n (n = the face count at byte 80), even if the header starts with
// "solid"; otherwise Ascii when the text starts with "solid" (any case) after an optional UTF-8 BOM and
// whitespace; otherwise Binary, which readStl() then reports as Truncated or TrailingData
StlFormat detectStlFormat(std::span<const std::byte> bytes);

// reads binary or ASCII STL (detectStlFormat()) into a triangle soup: face f uses positions 3 f, 3 f + 1 and
// 3 f + 2, in file order, so Repair::repair() welds them. Stored normals and binary attributes are skipped,
// NaN/infinite coordinates are kept. Binary must be exactly 84 + 50 n bytes. ASCII keywords may have any
// case, several solid blocks are appended, the facet normal's three words aren't parsed, and the text must
// end with endsolid and its name line; after the last one only whitespace and control bytes (below 0x20, and
// 0x7F, e.g. Ctrl-Z or NUL padding) may follow. The solid name is the rest of the "solid" line, so a whole
// ASCII STL on one line isn't supported. ASCII coordinates are read as float32 (parseFloat32()) as the format
// defines, so both formats give the same mesh for the same data.
std::expected<IndexedMesh, ReadError> readStl(std::span<const std::byte> bytes);

// the mesh as STL: the corners of every face written out (soup) as float32, with each face's normal from the
// winding of those float32 positions (triangleNormal(), zero for a degenerate face), so writeStl(readStl(f))
// gives back the bytes of any f writeStl made; ASCII numbers are the shortest text of the float32 value.
// std::nullopt for an out-of-range index or more faces than a 32-bit count holds.
std::optional<std::vector<std::byte>> writeStl(const IndexedMesh& mesh, StlFormat format = StlFormat::Binary);

}  // namespace Geom
