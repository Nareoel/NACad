#include "geom/io/TextScanner.h"
#include "io/StlSamples.h"

#include <doctest/doctest.h>
#include <bit>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

using StlSamples::bytesOf;

namespace {

struct Word {
    std::string text;
    std::size_t offset{0};
    std::size_t line{0};
    bool operator==(const Word&) const = default;
};

std::vector<Word> sWords(std::string_view text) {
    Geom::TextScanner scanner(bytesOf(text));
    std::vector<Word> words;
    for (auto word = scanner.next(); !word.empty(); word = scanner.next()) {
        words.push_back({std::string(word), scanner.offset(), scanner.line()});
    }
    return words;
}

}  // namespace

TEST_CASE("TextScanner splits at every ASCII whitespace and counts lines at LF") {
    CHECK(sWords("a bb\tccc\r\nd\v\fe\n\n  f") ==
          std::vector<Word>{
              {"a", 0, 1}, {"bb", 2, 1}, {"ccc", 5, 1}, {"d", 10, 2}, {"e", 13, 2}, {"f", 18, 4}});
    CHECK(sWords("").empty());
    CHECK(sWords(" \r\n\t ").empty());
    // non-ASCII bytes belong to words
    CHECK(sWords("\xC3\xA9t\xC3\xA9 x") == std::vector<Word>{{"\xC3\xA9t\xC3\xA9", 0, 1}, {"x", 6, 1}});
}

TEST_CASE("TextScanner reports the text size and the last word's line at the end") {
    Geom::TextScanner scanner(bytesOf("one\ntwo\n\n"));
    CHECK(scanner.next() == "one");
    CHECK(scanner.next() == "two");
    CHECK(scanner.line() == 2);
    CHECK(scanner.next().empty());
    CHECK(scanner.offset() == 9);
    CHECK(scanner.line() == 2);
    CHECK(scanner.next().empty());
    CHECK(scanner.offset() == 9);

    Geom::TextScanner empty(bytesOf(""));
    CHECK(empty.next().empty());
    CHECK(empty.offset() == 0);
    CHECK(empty.line() == 1);
}

TEST_CASE("TextScanner::skipLine skips the rest of the line, line break included") {
    Geom::TextScanner scanner(bytesOf("solid my part\r\nfacet\nsolid\nnext"));
    CHECK(scanner.next() == "solid");
    scanner.skipLine();
    CHECK(scanner.next() == "facet");
    CHECK(scanner.line() == 2);
    CHECK(scanner.offset() == 15);
    // at the end of a line only the line break is skipped
    CHECK(scanner.next() == "solid");
    scanner.skipLine();
    CHECK(scanner.next() == "next");
    CHECK(scanner.line() == 4);

    // the skipped content counts as the last line at the end of the text
    Geom::TextScanner named(bytesOf("endsolid\n  name of it"));
    CHECK(named.next() == "endsolid");
    named.skipLine();
    CHECK(named.line() == 1);
    named.skipLine();
    CHECK(named.line() == 2);
    CHECK(named.next().empty());
    CHECK(named.line() == 2);
    named.skipLine();
    CHECK(named.line() == 2);
}

TEST_CASE("isAsciiSpace accepts exactly space, tab, CR, LF, VT and FF") {
    std::string spaces;
    for (int code = 0; code < 256; ++code) {
        if (Geom::isAsciiSpace(static_cast<char>(code))) {
            spaces.push_back(static_cast<char>(code));
        }
    }
    CHECK(spaces == "\t\n\v\f\r ");
}

TEST_CASE("equalsIgnoringCase compares ASCII letters without case") {
    CHECK(Geom::equalsIgnoringCase("facet", "facet"));
    CHECK(Geom::equalsIgnoringCase("FACET", "facet"));
    CHECK(Geom::equalsIgnoringCase("Facet", "facet"));
    CHECK(Geom::equalsIgnoringCase("fAcEt", "FaCeT"));
    CHECK_FALSE(Geom::equalsIgnoringCase("facets", "facet"));
    CHECK_FALSE(Geom::equalsIgnoringCase("face", "facet"));
    CHECK_FALSE(Geom::equalsIgnoringCase("", "facet"));
    CHECK(Geom::equalsIgnoringCase("", ""));
    // only A-Z fold: '@' (before 'A') and '[' (after 'Z') stay apart from '`' and '{'
    CHECK_FALSE(Geom::equalsIgnoringCase("@[", "`{"));
    CHECK_FALSE(Geom::equalsIgnoringCase("\xC9", "\xE9"));
}

TEST_CASE("parseScalar reads whole words as doubles") {
    CHECK(Geom::parseScalar("1.5") == 1.5);
    CHECK(Geom::parseScalar("-2") == -2.0);
    CHECK(Geom::parseScalar(".5") == 0.5);
    CHECK(Geom::parseScalar("5.") == 5.0);
    CHECK(Geom::parseScalar("1.0E5") == 1.0e5);
    CHECK(Geom::parseScalar("-2.5e-3") == -2.5e-3);
    CHECK(Geom::parseScalar("0.1") == 0.1);
    CHECK(Geom::parseScalar("1e-310") == 1e-310);  // subnormal, still in range
    const auto negativeZero = Geom::parseScalar("-0");
    REQUIRE(negativeZero.has_value());
    CHECK(std::signbit(*negativeZero));
}

TEST_CASE("parseScalar accepts one leading plus") {
    CHECK(Geom::parseScalar("+1.0") == 1.0);
    CHECK(Geom::parseScalar("+.25e1") == 2.5);
    CHECK_FALSE(Geom::parseScalar("+").has_value());
    CHECK_FALSE(Geom::parseScalar("++1").has_value());
    CHECK_FALSE(Geom::parseScalar("+-1").has_value());
    CHECK_FALSE(Geom::parseScalar("-+1").has_value());
}

TEST_CASE("parseScalar accepts nan and infinity in any case") {
    for (const std::string_view word : {"nan", "NaN", "-nan", "+nan"}) {
        CAPTURE(word);
        const auto value = Geom::parseScalar(word);
        REQUIRE(value.has_value());
        CHECK(std::isnan(*value));
    }
    constexpr double cInf = std::numeric_limits<double>::infinity();
    CHECK(Geom::parseScalar("inf") == cInf);
    CHECK(Geom::parseScalar("-INF") == -cInf);
    CHECK(Geom::parseScalar("Infinity") == cInf);
    CHECK(Geom::parseScalar("+inf") == cInf);
}

TEST_CASE("parseScalar rejects partly read words, garbage and values outside the double range") {
    for (const std::string_view word :
         {"", "1,5", "1.#QNAN", "-1.#IND", "1.5x", "abc", "1e", "0x10", "1 ", " 1", "--1", "1e400", "-1e400",
          "1e-400", "-1e-400", "infx", "nanx"}) {
        CAPTURE(word);
        CHECK_FALSE(Geom::parseScalar(word).has_value());
    }
}

TEST_CASE("parseFloat32 rounds the text once to the nearest float") {
    CHECK(Geom::parseFloat32("1.5") == 1.5F);
    CHECK(Geom::parseFloat32("+0.1") == 0.1F);
    CHECK(Geom::parseFloat32("-2.5e-3") == -2.5e-3F);
    // via a double these round twice and miss by one ulp
    CHECK(Geom::parseFloat32("7.038531e-26") == std::bit_cast<float>(0x15ae43fdU));
    CHECK(Geom::parseFloat32("-7.038531e-26") == std::bit_cast<float>(0x95ae43fdU));
    CHECK(Geom::parseFloat32("1.00000005960464477539062500000001") == std::bit_cast<float>(0x3f800001U));
    CHECK(Geom::parseFloat32("1.000000059604644775390625") == 1.0F);  // exactly halfway: to even
    CHECK(Geom::parseFloat32("3.4028235e38") == std::numeric_limits<float>::max());
    CHECK(Geom::parseFloat32("3.40282356e38") == std::numeric_limits<float>::max());
    CHECK(Geom::parseFloat32("1e-45") == std::numeric_limits<float>::denorm_min());
    const auto negativeZero = Geom::parseFloat32("-0");
    REQUIRE(negativeZero.has_value());
    CHECK(std::signbit(*negativeZero));
}

TEST_CASE("parseFloat32 gives +-inf beyond the float range and +-0 below it") {
    constexpr float cInf = std::numeric_limits<float>::infinity();
    CHECK(Geom::parseFloat32("1e39") == cInf);
    CHECK(Geom::parseFloat32("-1e39") == -cInf);
    CHECK(Geom::parseFloat32("3.5e38") == cInf);
    const auto tiny = Geom::parseFloat32("1e-50");
    REQUIRE(tiny.has_value());
    CHECK(*tiny == 0.0F);
    CHECK_FALSE(std::signbit(*tiny));
    const auto negativeTiny = Geom::parseFloat32("-1e-50");
    REQUIRE(negativeTiny.has_value());
    CHECK(*negativeTiny == 0.0F);
    CHECK(std::signbit(*negativeTiny));
}

TEST_CASE("parseFloat32 accepts nan and inf and rejects what parseScalar rejects") {
    const auto nan = Geom::parseFloat32("-NaN");
    REQUIRE(nan.has_value());
    CHECK(std::isnan(*nan));
    CHECK(Geom::parseFloat32("+Infinity") == std::numeric_limits<float>::infinity());
    CHECK(Geom::parseFloat32("-inf") == -std::numeric_limits<float>::infinity());
    for (const std::string_view word :
         {"", "+", "+-1", "1,5", "1.#QNAN", "1.5x", "abc", " 1", "1e400", "1e-400"}) {
        CAPTURE(word);
        CHECK_FALSE(Geom::parseFloat32(word).has_value());
    }
}
