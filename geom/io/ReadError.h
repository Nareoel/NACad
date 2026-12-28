#pragma once

#include <cstddef>
#include <string>

namespace Geom {

/// Why a reader rejected its input; each reader lists its own causes and offsets.
enum class ReadErrorKind {
    Empty,            ///< no bytes at all (STL only: an empty OBJ or MTL is a valid empty result)
    Truncated,        ///< binary data shorter than its header says, or than the header itself
    TrailingData,     ///< binary data longer than its header says
    UnexpectedToken,  ///< a word that can't stand here: another keyword, an unknown option, an extra word
    InvalidNumber,    ///< a word that should be a number isn't one, or is out of the range of its type
    UnexpectedEnd,    ///< the text or the statement ends before its data is complete
    /// More vertices or faces than the ids of the half-edge Mesh allow (fitsMeshIds()), or more OBJ material
    /// names than an Index counts.
    TooManyElements,
    InvalidIndex,    ///< an index that isn't a non-zero integer of at most 64 bits, or a malformed OBJ corner
    IndexOutOfRange  ///< an index that refers to no element, or to one beyond the 32-bit Index
};

/// The error type shared by every reader.
struct ReadError {
    ReadErrorKind kind{ReadErrorKind::Empty};
    std::size_t offset{0};  ///< byte offset where the problem was found
    std::size_t line{0};    ///< 1-based line for text formats, 0 for binary ones
    bool operator==(const ReadError&) const = default;
};

/// The error as text, e.g. "truncated at byte 650" or "invalid number at line 7".
///
/// It names the line when there is one, else the byte offset; for ReadErrorKind::Empty neither.
std::string describe(const ReadError& error);

}  // namespace Geom
