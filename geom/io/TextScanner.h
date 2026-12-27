#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "geom/core/Types.h"

namespace Geom {

// one statement of a line-based format (OBJ, MTL)
struct TextLine {
    std::string_view text;  // without line break; continued lines joined
    std::size_t offset{0};  // byte offset where its first physical line starts
    std::size_t line{0};    // 1-based line where it starts
};

// where a part of a statement is in the bytes
struct TextLocation {
    std::size_t offset{0};
    std::size_t line{0};
    bool operator==(const TextLocation&) const = default;
};

// the UTF-8 byte order mark some editors write at the start of a text file
inline constexpr std::string_view cUtf8Bom = "\xEF\xBB\xBF";

// splits text into words at ASCII whitespace (space, \t, \r, \n, \v, \f), so LF, CRLF and any spacing work,
// and keeps the byte offset and the 1-based line (counted at \n) of the last word for error messages. Lines
// end at \n only: a lone CR (old Mac line ends) is whitespace inside a line, not a line break. The bytes must
// outlive the scanner and the words it returns.
class TextScanner {
   public:
    // a UTF-8 BOM in the first three bytes is skipped (in both modes); offsets still count it
    explicit TextScanner(std::span<const std::byte> bytes);

    // the next word, or an empty view at the end of the text
    std::string_view next();
    // skips the rest of the current line, line break included, e.g. the name after an STL "solid"
    void skipLine();
    // whether only whitespace and control bytes (below 0x20, and 0x7F, e.g. Ctrl-Z or NUL padding) are left
    bool onlyControlLeft() const;

    // line mode for line-based formats: the next statement that holds more than whitespace, or std::nullopt
    // at the end. A physical line whose first non-whitespace character is '#' is a whole-line comment and
    // skipped; it never continues, even when it ends with a backslash. A '#' later on a line is text: the
    // readers decide (LineWords::next() stops at a word starting with '#', rest() keeps it). A backslash as
    // the last non-whitespace character of a line continues the statement on the next physical line, whatever
    // that line holds ('#' included): the backslash becomes a space and the lines are joined (into a buffer
    // owned by the scanner, valid until the next call; an uncontinued statement is a view into the bytes). A
    // backslash on the last line just ends it. No statement returned starts with '#' (one joined after blank
    // continued lines is skipped too). offset() and line() then give the statement's start.
    std::optional<TextLine> nextLine();
    // the offset and line of `part`, a view into the text of the last statement returned by nextLine() (an
    // empty view at its end included); exact also inside joined lines
    TextLocation locate(std::string_view part) const;

    // where the last word starts; at the end of the text the text size
    std::size_t offset() const { return offset_; }
    // the line of the last word; at the end of the text the line of the last word or skipped line content
    std::size_t line() const { return line_; }

   private:
    // a physical line of a joined statement: where it starts in joined_ and in the text
    struct Piece {
        std::size_t joinedOffset{0};
        std::size_t offset{0};
        std::size_t line{0};
    };

    // the next physical line without its line break and comment; moves position_ past the line break
    std::string_view takePhysicalLine_();

    std::string_view text_;
    std::size_t position_{0};
    std::size_t positionLine_{1};  // the line of position_
    std::size_t offset_{0};
    std::size_t line_{1};
    std::string joined_;
    std::vector<Piece> pieces_;  // empty when the last statement is a view into text_
};

// the words of one statement, split at ASCII whitespace. A word starting with '#' begins a trailing comment
// for next() and atEnd(), so number data ends there ("v 1 2 3 # note"), while rest() keeps it for names and
// paths ("usemtl Material #1"); a '#' inside a word ("3#x") is part of the word
class LineWords {
   public:
    explicit LineWords(std::string_view text) : text_(text) {}

    // the next word, or an empty view at the end of the text (pointing at its end) or at a trailing comment
    // (pointing at its '#', which isn't consumed)
    std::string_view next();
    // the rest of the text without leading and trailing whitespace (inner whitespace and any '#' kept), e.g.
    // a name with spaces; consumes it. An empty view at the end of the text when nothing is left
    std::string_view rest();
    // whether only whitespace, or a trailing comment, is left
    bool atEnd() const;

   private:
    std::string_view text_;
    std::size_t position_{0};
};

bool isAsciiSpace(char character);

// compares ASCII letters without case (no locale), e.g. "FACET" and "Facet" equal "facet", "facets" doesn't
bool equalsIgnoringCase(std::string_view word, std::string_view keyword);

// the whole word as a double, locale independent and the same natively and in wasm: one leading '+' is
// allowed, "nan", "inf" and "infinity" (any case) are accepted; partly read words ("1,5", "1.#QNAN") and
// values outside the double range ("1e400", "1e-400", where standard libraries disagree) give std::nullopt
std::optional<Scalar> parseScalar(std::string_view word);

// the whole word as the nearest float32, rounded once from the text (via a double it could round twice, and
// "7.038531e-26" would miss its float); accepts and rejects the same words as parseScalar(), so "1e400"
// fails, while a word beyond the float range gives +-inf and one below the smallest subnormal +-0
std::optional<float> parseFloat32(std::string_view word);

}  // namespace Geom
