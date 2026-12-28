#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "geom/core/Types.h"

namespace Geom {

/// One statement of a line-based format (OBJ, MTL).
struct TextLine {
    /// Without the line feed, continued lines joined; the `\r` of a CRLF stays as trailing whitespace.
    std::string_view text;
    std::size_t offset{0};  ///< byte offset where its first physical line starts
    std::size_t line{0};    ///< 1-based line where it starts
};

/// Where a part of a statement is in the bytes: byte offset and 1-based line.
struct TextLocation {
    std::size_t offset{0};
    std::size_t line{0};
    bool operator==(const TextLocation&) const = default;
};

/// The UTF-8 byte order mark some editors write at the start of a text file.
inline constexpr std::string_view cUtf8Bom = "\xEF\xBB\xBF";

/// Splits text into words or statements and tracks where they are, for error messages.
///
/// - Words end at ASCII whitespace (space, `\t`, `\r`, `\n`, `\v`, `\f`), so LF, CRLF and any spacing work.
/// - Lines are counted at `\n` only: a lone CR (old Mac line ends) is whitespace inside a line, not a line
///   break.
/// - A UTF-8 BOM in the first three bytes is skipped. Offsets still count it, and a BOM anywhere else is
///   data.
///
/// next() and skipLine() read words, nextLine() reads the statements of line-based formats.
///
/// \pre The bytes outlive the scanner and the views it returns.
class TextScanner {
   public:
    explicit TextScanner(std::span<const std::byte> bytes);

    /// The next word, or an empty view at the end of the text.
    std::string_view next();
    /// Skips the rest of the current line, line break included, e.g. the name after an STL `solid`.
    void skipLine();
    /// Whether only whitespace and control bytes (below 0x20, and 0x7F, e.g. Ctrl-Z or NUL padding) are left.
    bool onlyControlLeft() const;

    /// The next statement that holds more than whitespace, or `std::nullopt` at the end of the text.
    ///
    /// - A physical line whose first non-whitespace character is `#` is a whole-line comment. It is skipped
    ///   and never continues, even when it ends with a backslash.
    /// - A `#` later on a line is text, and the readers decide what it means: LineWords::next() stops at a
    ///   word starting with `#`, LineWords::rest() keeps it.
    /// - A backslash as the last non-whitespace character of a line becomes a space and joins the next
    ///   physical line, whatever that line holds (`#` included). On the last line it just ends the statement.
    /// - No returned statement starts with `#`: one joined after blank continued lines is skipped too.
    ///
    /// An uncontinued statement is a view into the bytes; a joined one lives in the scanner and is valid
    /// until the next call. Afterwards offset() and line() give the statement's start.
    std::optional<TextLine> nextLine();
    /// The offset and line of `part` in the bytes, exact also inside joined lines.
    ///
    /// \param part A view into the text of the last statement nextLine() returned; an empty view at its end
    ///     is fine.
    TextLocation locate(std::string_view part) const;

    /// Where the last word or statement starts; at the end of the text the text size.
    std::size_t offset() const { return offset_; }
    /// The 1-based line of the last word or statement.
    ///
    /// At the end of the text it is the last line where a word, a statement or skipLine() found content.
    std::size_t line() const { return line_; }

   private:
    // a physical line of a joined statement: where it starts in joined_ and in the text
    struct Piece {
        std::size_t joinedOffset{0};
        std::size_t offset{0};
        std::size_t line{0};
    };

    // the next physical line without its line break; moves position_ past the line break
    std::string_view takePhysicalLine_();

    std::string_view text_;
    std::size_t position_{0};
    std::size_t positionLine_{1};  // the line of position_
    std::size_t offset_{0};
    std::size_t line_{1};
    std::string joined_;
    std::vector<Piece> pieces_;  // empty when the last statement is a view into text_
};

/// The words of one statement, split at ASCII whitespace.
///
/// For next() and atEnd() a word starting with `#` begins a trailing comment, so number data ends there
/// (`v 1 2 3 # note`). rest() keeps it, for names and paths (`usemtl Material #1`). A `#` inside a word
/// (`3#x`) is part of the word.
class LineWords {
   public:
    explicit LineWords(std::string_view text) : text_(text) {}

    /// The next word, or an empty view when there is none.
    ///
    /// The empty view points at the end of the text, or at the `#` of a trailing comment, which isn't
    /// consumed.
    std::string_view next();
    /// Consumes and returns the rest of the text without leading and trailing whitespace, e.g. a name with
    /// spaces.
    ///
    /// Inner whitespace and any `#` are kept. When nothing is left it is an empty view at the end of the
    /// text.
    std::string_view rest();
    /// Whether only whitespace or a trailing comment is left.
    bool atEnd() const;

   private:
    std::string_view text_;
    std::size_t position_{0};
};

/// Whether the character is a space, `\t`, `\r`, `\n`, `\v` or `\f`.
bool isAsciiSpace(char character);

/// Compares two words ignoring the case of ASCII letters, independent of the locale.
bool equalsIgnoringCase(std::string_view word, std::string_view keyword);

/// Reads the whole word as a double, independent of the locale and the same natively and in wasm.
///
/// One leading `+` is allowed, and `nan`, `inf` and `infinity` are accepted in any case.
///
/// \return `std::nullopt` for a word that is only partly a number (`1,5`, `1.#QNAN`) or outside the double
///     range (`1e400`, `1e-400`, where standard libraries disagree on the value).
std::optional<Scalar> parseScalar(std::string_view word);

/// Reads the whole word as the nearest float32, rounded once from the text.
///
/// Going through a double could round twice: `7.038531e-26` would miss its float. A word beyond the float
/// range gives +-inf, one below the smallest subnormal +-0.
///
/// \return `std::nullopt` for the words parseScalar() rejects, `1e400` included.
std::optional<float> parseFloat32(std::string_view word);

}  // namespace Geom
