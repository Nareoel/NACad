#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

#include "geom/core/Types.h"

namespace Geom {

// splits text into words at ASCII whitespace (space, \t, \r, \n, \v, \f), so LF, CRLF and any spacing work,
// and keeps the byte offset and the 1-based line (counted at \n) of the last word for error messages. The
// bytes must outlive the scanner and the words it returns.
class TextScanner {
   public:
    explicit TextScanner(std::span<const std::byte> bytes);

    // the next word, or an empty view at the end of the text
    std::string_view next();
    // skips the rest of the current line, line break included, e.g. the name after an STL "solid"
    void skipLine();

    // where the last word starts; at the end of the text the text size
    std::size_t offset() const { return offset_; }
    // the line of the last word; at the end of the text the line of the last word or skipped line content
    std::size_t line() const { return line_; }

   private:
    std::string_view text_;
    std::size_t position_{0};
    std::size_t positionLine_{1};  // the line of position_
    std::size_t offset_{0};
    std::size_t line_{1};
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
