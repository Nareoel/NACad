#include "geom/io/TextScanner.h"
#include "io/IoTestUtil.h"

#include <doctest/doctest.h>
#include <bit>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using IoTestUtil::bytesOf;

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

struct Statement {
    std::string text;
    std::size_t offset{0};
    std::size_t line{0};
    bool operator==(const Statement&) const = default;
};

std::vector<Statement> sStatements(std::string_view text) {
    Geom::TextScanner scanner(bytesOf(text));
    std::vector<Statement> statements;
    for (auto line = scanner.nextLine(); line; line = scanner.nextLine()) {
        CHECK(scanner.offset() == line->offset);
        CHECK(scanner.line() == line->line);
        statements.push_back({std::string(line->text), line->offset, line->line});
    }
    return statements;
}

std::vector<std::string> sLineWords(std::string_view text) {
    Geom::LineWords words(text);
    std::vector<std::string> result;
    for (auto word = words.next(); !word.empty(); word = words.next()) {
        result.emplace_back(word);
    }
    return result;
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

// --- line mode ---

TEST_CASE("TextScanner::nextLine returns statements without line breaks and skips blank lines") {
    CHECK(sStatements("v 1 2 3\nf 1 2 3") == std::vector<Statement>{{"v 1 2 3", 0, 1}, {"f 1 2 3", 8, 2}});
    CHECK(sStatements("a\r\n\r\n  \t\n\tb c \r\n") ==
          std::vector<Statement>{{"a\r", 0, 1}, {"\tb c \r", 9, 4}});
    CHECK(sStatements("").empty());
    CHECK(sStatements("\n \n\t").empty());
}

TEST_CASE("TextScanner::nextLine skips whole-line comments and keeps a later '#'") {
    CHECK(sStatements("# header\nv 1 2 3 # corner\n  # indented\nx#y\n\t# tab\r\n#") ==
          std::vector<Statement>{{"v 1 2 3 # corner", 9, 2}, {"x#y", 39, 4}});
    CHECK(sStatements("usemtl Material #1\nusemtl Material #2\n") ==
          std::vector<Statement>{{"usemtl Material #1", 0, 1}, {"usemtl Material #2", 19, 2}});
    CHECK(sStatements("#").empty());
    CHECK(sStatements("\xEF\xBB\xBF# a\n  #b\r\nv") == std::vector<Statement>{{"v", 13, 3}});
}

TEST_CASE("TextScanner::nextLine joins lines continued with a backslash") {
    CHECK(sStatements("f 1 2 \\\n 3 4\nv 0") ==
          std::vector<Statement>{{"f 1 2   3 4", 0, 1}, {"v 0", 13, 3}});
    // trailing spaces and CR after the backslash, several continued lines, a word split by it
    CHECK(sStatements("a\\  \r\nb\\\nc\\\r\nd\ne") ==
          std::vector<Statement>{{"a b c d", 0, 1}, {"e", 15, 5}});
    // a backslash after a later '#' continues; one before a '#' isn't last, so it stays
    CHECK(sStatements("a # \\\nb \\ # c\nd\n") ==
          std::vector<Statement>{{"a #  b \\ # c", 0, 1}, {"d", 14, 3}});
    // a whole-line comment never continues, also when indented
    CHECK(sStatements("# c \\\nv 1\n  # c\\\nw") == std::vector<Statement>{{"v 1", 6, 2}, {"w", 17, 4}});
    // a continued line is text even when it starts with '#'
    CHECK(sStatements("v 1 \\\n# note\nw") == std::vector<Statement>{{"v 1  # note", 0, 1}, {"w", 13, 3}});
    // a statement that starts with '#' only after blank continued lines is a comment too
    CHECK(sStatements("\\\n# x \\\nv 1\nw") == std::vector<Statement>{{"w", 12, 4}});
    // a backslash on the last line just ends the statement; a statement of only continuations is blank
    CHECK(sStatements("a \\") == std::vector<Statement>{{"a ", 0, 1}});
    CHECK(sStatements("\\\n\\\n\nb") == std::vector<Statement>{{"b", 5, 4}});
    // a backslash that isn't last stays
    CHECK(sStatements("a\\b \\ c\n") == std::vector<Statement>{{"a\\b \\ c", 0, 1}});
}

TEST_CASE("TextScanner::nextLine reports the end of the text through offset()") {
    Geom::TextScanner scanner(bytesOf("v 1\n\n"));
    REQUIRE(scanner.nextLine().has_value());
    CHECK_FALSE(scanner.nextLine().has_value());
    CHECK(scanner.offset() == 5);
    CHECK_FALSE(scanner.nextLine().has_value());
}

TEST_CASE("TextScanner::locate finds words of plain and joined statements") {
    constexpr std::string_view cText = "skip\nab cd\nef \\\r\n gh\\\n  ij # x\n";
    Geom::TextScanner scanner(bytesOf(cText));
    REQUIRE(scanner.nextLine().has_value());
    auto line = scanner.nextLine();
    REQUIRE(line.has_value());
    Geom::LineWords plain(line->text);
    CHECK(scanner.locate(plain.next()) == Geom::TextLocation{5, 2});
    CHECK(scanner.locate(plain.next()) == Geom::TextLocation{8, 2});
    CHECK(scanner.locate(plain.next()) == Geom::TextLocation{10, 2});

    line = scanner.nextLine();
    REQUIRE(line.has_value());
    CHECK(line->text == "ef   gh   ij # x");
    CHECK(line->offset == 11);
    CHECK(line->line == 3);
    Geom::LineWords joined(line->text);
    CHECK(scanner.locate(joined.next()) == Geom::TextLocation{11, 3});
    CHECK(scanner.locate(joined.next()) == Geom::TextLocation{cText.find("gh"), 4});
    CHECK(scanner.locate(joined.next()) == Geom::TextLocation{cText.find("ij"), 5});
    // the data ends at the trailing comment, which rest() still returns
    CHECK(scanner.locate(joined.next()) == Geom::TextLocation{cText.find('#'), 5});
    const std::string_view comment = joined.rest();
    CHECK(comment == "# x");
    CHECK(scanner.locate(comment) == Geom::TextLocation{cText.find('#'), 5});
    CHECK_FALSE(scanner.nextLine().has_value());
}

TEST_CASE("TextScanner::locate finds words on the first, middle and last of many joined lines") {
    constexpr std::size_t cLines = 300;
    std::string text = "x\n";
    std::vector<std::size_t> offsets;
    for (std::size_t i = 0; i < cLines; ++i) {
        offsets.push_back(text.size());
        text += "w" + std::to_string(i) + (i + 1 < cLines ? " \\\n" : "\n");
    }
    Geom::TextScanner scanner(bytesOf(text));
    REQUIRE(scanner.nextLine().has_value());
    const auto line = scanner.nextLine();
    REQUIRE(line.has_value());
    Geom::LineWords words(line->text);
    for (std::size_t i = 0; i < cLines; ++i) {
        CAPTURE(i);
        const std::string_view word = words.next();
        CHECK(word == "w" + std::to_string(i));
        CHECK(scanner.locate(word) == Geom::TextLocation{offsets[i], i + 2});
    }
    CHECK(scanner.locate(words.next()) == Geom::TextLocation{text.size() - 1, cLines + 1});
}

TEST_CASE("LineWords splits a statement at whitespace and gives the trimmed rest") {
    CHECK(sLineWords(" a\tbb  c\r") == std::vector<std::string>{"a", "bb", "c"});
    CHECK(sLineWords("").empty());
    CHECK(sLineWords(" \t ").empty());

    Geom::LineWords words("usemtl  My  Material \t\r");
    CHECK_FALSE(words.atEnd());
    CHECK(words.next() == "usemtl");
    CHECK(words.rest() == "My  Material");
    CHECK(words.atEnd());
    CHECK(words.next().empty());
    CHECK(words.rest().empty());

    constexpr std::string_view cText = "name   ";
    Geom::LineWords trailing(cText);
    CHECK(trailing.next() == "name");
    CHECK(trailing.atEnd());
    // at the end both point at the end of the text
    const std::string_view end = trailing.rest();
    CHECK(end.empty());
    CHECK(end.data() == cText.data() + cText.size());
    CHECK(trailing.next().data() == cText.data() + cText.size());
}

TEST_CASE("LineWords::next stops at a word starting with '#', rest() keeps it") {
    CHECK(sLineWords("v 1 2 3 # note") == std::vector<std::string>{"v", "1", "2", "3"});
    CHECK(sLineWords("f 1 2 3 #x y") == std::vector<std::string>{"f", "1", "2", "3"});
    CHECK(sLineWords("# all").empty());
    // a '#' inside a word belongs to it
    CHECK(sLineWords("a 3#x b#") == std::vector<std::string>{"a", "3#x", "b#"});

    constexpr std::string_view cText = "Kd 1 \t#c d ";
    Geom::LineWords words(cText);
    CHECK(words.next() == "Kd");
    CHECK(words.next() == "1");
    CHECK(words.atEnd());
    // the comment isn't consumed: next() keeps pointing at it
    const std::string_view end = words.next();
    CHECK(end.empty());
    CHECK(end.data() == cText.data() + cText.find('#'));
    CHECK(words.next().data() == end.data());
    CHECK(words.rest() == "#c d");
    CHECK(words.atEnd());

    Geom::LineWords name("usemtl  Material #1 ");
    CHECK(name.next() == "usemtl");
    CHECK_FALSE(name.atEnd());
    CHECK(name.rest() == "Material #1");
    Geom::LineWords hashName("usemtl #1");
    CHECK(hashName.next() == "usemtl");
    CHECK(hashName.atEnd());
    CHECK(hashName.rest() == "#1");
}

TEST_CASE("TextScanner::onlyControlLeft accepts whitespace and control bytes only") {
    for (const std::string_view text :
         {std::string_view(""), std::string_view(" \r\n\t"), std::string_view("\x1A"),
          std::string_view("\0\0\0", 3), std::string_view("\n\x1A\0 \x7F\x01\x1F", 7)}) {
        CAPTURE(text);
        const Geom::TextScanner scanner(bytesOf(text));
        CHECK(scanner.onlyControlLeft());
    }
    for (const std::string_view text : {"\x1A"
                                        "a",
                                        " !", "\x80", "\xFF"}) {
        CAPTURE(text);
        const Geom::TextScanner scanner(bytesOf(text));
        CHECK_FALSE(scanner.onlyControlLeft());
    }
    // it looks at what is left after the last word
    Geom::TextScanner scanner(bytesOf("endsolid x\n\x1A"));
    CHECK_FALSE(scanner.onlyControlLeft());
    CHECK(scanner.next() == "endsolid");
    scanner.skipLine();
    CHECK(scanner.onlyControlLeft());
}

// --- UTF-8 byte order mark ---

TEST_CASE("TextScanner skips a UTF-8 BOM at the start in word mode, and offsets still count it") {
    CHECK(sWords("\xEF\xBB\xBFsolid x\ny") == std::vector<Word>{{"solid", 3, 1}, {"x", 9, 1}, {"y", 11, 2}});
    Geom::TextScanner bomOnly(bytesOf("\xEF\xBB\xBF"));
    CHECK(bomOnly.next().empty());
    CHECK(bomOnly.offset() == 3);
    CHECK(bomOnly.line() == 1);
    // elsewhere, or only part of it, it is data
    CHECK(sWords("a \xEF\xBB\xBF"
                 "b") == std::vector<Word>{{"a", 0, 1},
                                           {"\xEF\xBB\xBF"
                                            "b",
                                            2, 1}});
    CHECK(sWords("\xEF\xBB"
                 "a") == std::vector<Word>{{"\xEF\xBB"
                                            "a",
                                            0, 1}});
    CHECK(sWords("\xBB\xBF"
                 "a") == std::vector<Word>{{"\xBB\xBF"
                                            "a",
                                            0, 1}});
}

TEST_CASE("TextScanner skips a UTF-8 BOM at the start in line mode, and offsets still count it") {
    CHECK(sStatements("\xEF\xBB\xBFv 1\nf") == std::vector<Statement>{{"v 1", 3, 1}, {"f", 7, 2}});
    CHECK(sStatements("\xEF\xBB\xBF").empty());
    CHECK(sStatements("\xEF\xBB\xBF\n\nx") == std::vector<Statement>{{"x", 5, 3}});
    CHECK(sStatements("a\n\xEF\xBB\xBF"
                      "b") == std::vector<Statement>{{"a", 0, 1},
                                                     {"\xEF\xBB\xBF"
                                                      "b",
                                                      2, 2}});
    CHECK(sStatements("\xEF\xBB"
                      "a") == std::vector<Statement>{{"\xEF\xBB"
                                                      "a",
                                                      0, 1}});

    Geom::TextScanner scanner(bytesOf("\xEF\xBB\xBFusemtl  x"));
    const auto line = scanner.nextLine();
    REQUIRE(line.has_value());
    Geom::LineWords words(line->text);
    CHECK(scanner.locate(words.next()) == Geom::TextLocation{3, 1});
    CHECK(scanner.locate(words.next()) == Geom::TextLocation{11, 1});
}
