#include "geom/io/TextScanner.h"

#include <algorithm>
#include <charconv>
#include <system_error>

namespace Geom {

namespace {

char sToLowerAscii(char character) {
    return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a') : character;
}

}  // namespace

TextScanner::TextScanner(std::span<const std::byte> bytes)
    // char may alias any object, so the bytes are read as text without a copy
    : text_(reinterpret_cast<const char*>(bytes.data()), bytes.size()) {}

std::string_view TextScanner::next() {
    while (position_ < text_.size() && isAsciiSpace(text_[position_])) {
        if (text_[position_] == '\n') {
            ++positionLine_;
        }
        ++position_;
    }
    if (position_ == text_.size()) {
        offset_ = position_;
        return {};
    }
    const std::size_t start = position_;
    while (position_ < text_.size() && !isAsciiSpace(text_[position_])) {
        ++position_;
    }
    offset_ = start;
    line_ = positionLine_;
    return text_.substr(start, position_ - start);
}

void TextScanner::skipLine() {
    while (position_ < text_.size() && text_[position_] != '\n') {
        if (!isAsciiSpace(text_[position_])) {
            line_ = positionLine_;
        }
        ++position_;
    }
    if (position_ < text_.size()) {
        ++position_;
        ++positionLine_;
    }
}

bool isAsciiSpace(char character) {
    return character == ' ' || character == '\t' || character == '\r' || character == '\n' ||
           character == '\v' || character == '\f';
}

bool equalsIgnoringCase(std::string_view word, std::string_view keyword) {
    return std::ranges::equal(word, keyword,
                              [](char a, char b) { return sToLowerAscii(a) == sToLowerAscii(b); });
}

std::optional<Scalar> parseScalar(std::string_view word) {
    // std::from_chars rejects a leading '+', which files do contain; "+-1" must stay invalid
    if (word.starts_with('+')) {
        word.remove_prefix(1);
        if (word.starts_with('-')) {
            return std::nullopt;
        }
    }
    Scalar value{};
    const char* end = word.data() + word.size();
    const auto [last, error] = std::from_chars(word.data(), end, value);
    // result_out_of_range included: libstdc++ leaves the value untouched, libc++ writes inf or 0
    if (error != std::errc{} || last != end) {
        return std::nullopt;
    }
    return value;
}

std::optional<float> parseFloat32(std::string_view word) {
    const auto value = parseScalar(word);
    if (!value) {
        return std::nullopt;
    }
    if (word.starts_with('+')) {
        word.remove_prefix(1);
    }
    float result{};
    const char* end = word.data() + word.size();
    const auto [last, error] = std::from_chars(word.data(), end, result);
    if (error == std::errc{} && last == end) {
        return result;
    }
    // out of the float range: libstdc++ writes 0, libc++ +-inf, so the double decides (+-inf or +-0)
    return static_cast<float>(*value);
}

}  // namespace Geom
