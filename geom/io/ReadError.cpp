#include "geom/io/ReadError.h"

#include <string_view>

namespace Geom {

namespace {

std::string_view sKindText(ReadErrorKind kind) {
    switch (kind) {
        case ReadErrorKind::Empty:
            return "empty input";
        case ReadErrorKind::Truncated:
            return "truncated";
        case ReadErrorKind::TrailingData:
            return "trailing data";
        case ReadErrorKind::UnexpectedToken:
            return "unexpected token";
        case ReadErrorKind::InvalidNumber:
            return "invalid number";
        case ReadErrorKind::UnexpectedEnd:
            return "unexpected end";
        case ReadErrorKind::TooManyElements:
            return "too many elements";
        case ReadErrorKind::InvalidIndex:
            return "invalid index";
        case ReadErrorKind::IndexOutOfRange:
            return "index out of range";
    }
    return "unknown read error";
}

}  // namespace

std::string describe(const ReadError& error) {
    std::string text(sKindText(error.kind));
    if (error.kind == ReadErrorKind::Empty) {
        return text;
    }
    if (error.line != 0) {
        return text + " at line " + std::to_string(error.line);
    }
    return text + " at byte " + std::to_string(error.offset);
}

}  // namespace Geom
