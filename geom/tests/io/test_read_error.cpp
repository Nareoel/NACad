#include "geom/io/ReadError.h"

#include <doctest/doctest.h>

using Geom::ReadError;
using Geom::ReadErrorKind;

TEST_CASE("describe names the kind and the line for text or the byte offset for binary data") {
    CHECK(Geom::describe(ReadError{ReadErrorKind::Empty}) == "empty input");
    CHECK(Geom::describe(ReadError{ReadErrorKind::Truncated, 650}) == "truncated at byte 650");
    CHECK(Geom::describe(ReadError{ReadErrorKind::TrailingData, 134}) == "trailing data at byte 134");
    CHECK(Geom::describe(ReadError{ReadErrorKind::UnexpectedToken, 40, 3}) == "unexpected token at line 3");
    CHECK(Geom::describe(ReadError{ReadErrorKind::InvalidNumber, 90, 7}) == "invalid number at line 7");
    CHECK(Geom::describe(ReadError{ReadErrorKind::UnexpectedEnd, 120, 9}) == "unexpected end at line 9");
    CHECK(Geom::describe(ReadError{ReadErrorKind::TooManyElements, 80}) == "too many elements at byte 80");
    CHECK(Geom::describe(ReadError{ReadErrorKind::TooManyElements, 80, 2}) == "too many elements at line 2");
    CHECK(Geom::describe(ReadError{ReadErrorKind::InvalidIndex, 30, 4}) == "invalid index at line 4");
    CHECK(Geom::describe(ReadError{ReadErrorKind::IndexOutOfRange, 44, 12}) ==
          "index out of range at line 12");
    CHECK(Geom::describe(ReadError{static_cast<ReadErrorKind>(99), 5}) == "unknown read error at byte 5");
}

TEST_CASE("ReadError compares all its fields") {
    const ReadError error{ReadErrorKind::InvalidNumber, 12, 2};
    CHECK(error == ReadError{ReadErrorKind::InvalidNumber, 12, 2});
    CHECK(error != ReadError{ReadErrorKind::InvalidNumber, 12, 3});
    CHECK(error != ReadError{ReadErrorKind::InvalidNumber, 13, 2});
    CHECK(error != ReadError{ReadErrorKind::UnexpectedToken, 12, 2});
    CHECK(ReadError{} == ReadError{ReadErrorKind::Empty, 0, 0});
}
