#include "geom/io/TextScanner.h"

#include <algorithm>
#include <charconv>
#include <iterator>
#include <system_error>

namespace Geom {

namespace {

char sToLowerAscii(char character) {
    return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a') : character;
}

bool sIsBlank(std::string_view text) { return std::ranges::all_of(text, isAsciiSpace); }

// whether the first non-whitespace character is '#'
bool sIsComment(std::string_view text) {
    const auto first = std::ranges::find_if_not(text, isAsciiSpace);
    return first != text.end() && *first == '#';
}

// whether the line ends with a backslash before trailing whitespace; if so, `line` loses it and what follows
bool sCutContinuation(std::string_view& line) {
    const auto last = std::ranges::find_if_not(line.rbegin(), line.rend(), isAsciiSpace);
    if (last == line.rend() || *last != '\\') {
        return false;
    }
    line = line.substr(0, static_cast<std::size_t>(line.rend() - last) - 1);
    return true;
}

}  // namespace

TextScanner::TextScanner(std::span<const std::byte> bytes)
    // char may alias any object, so the bytes are read as text without a copy
    : text_(reinterpret_cast<const char*>(bytes.data()), bytes.size()),
      position_(text_.starts_with(cUtf8Bom) ? cUtf8Bom.size() : 0) {}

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

bool TextScanner::onlyControlLeft() const {
    return std::ranges::all_of(text_.substr(position_), [](char character) {
        const auto byte = static_cast<unsigned char>(character);
        return byte <= 0x20 || byte == 0x7F;
    });
}

std::string_view TextScanner::takePhysicalLine_() {
    const std::size_t start = position_;
    const std::size_t end = std::min(text_.find('\n', start), text_.size());
    position_ = end < text_.size() ? end + 1 : end;
    if (end < text_.size()) {
        ++positionLine_;
    }
    return text_.substr(start, end - start);
}

std::optional<TextLine> TextScanner::nextLine() {
    while (position_ < text_.size()) {
        const std::size_t start = position_;
        const std::size_t startLine = positionLine_;
        std::string_view line = takePhysicalLine_();
        pieces_.clear();
        // a whole-line comment ends at its line break, even after a backslash
        if (sIsComment(line)) {
            continue;
        }
        if (sCutContinuation(line)) {
            joined_.assign(line);
            pieces_.push_back({0, start, startLine});
            bool continued = true;
            while (continued && position_ < text_.size()) {
                joined_.push_back(' ');
                const Piece piece{joined_.size(), position_, positionLine_};
                std::string_view next = takePhysicalLine_();
                continued = sCutContinuation(next);
                joined_.append(next);
                pieces_.push_back(piece);
            }
            line = joined_;
        }
        // a joined statement can only start with '#' after blank continued lines
        if (!sIsBlank(line) && !sIsComment(line)) {
            offset_ = start;
            line_ = startLine;
            return TextLine{line, start, startLine};
        }
    }
    offset_ = text_.size();
    return std::nullopt;
}

TextLocation TextScanner::locate(std::string_view part) const {
    if (pieces_.empty()) {
        // a view into text_, all on the statement's line
        return {static_cast<std::size_t>(part.data() - text_.data()), line_};
    }
    const auto joinedOffset = static_cast<std::size_t>(part.data() - joined_.data());
    // pieces_ is sorted by joinedOffset and its first piece starts at 0, so the piece holding `part` is the
    // one before the first that starts after it
    const auto after = std::ranges::upper_bound(pieces_, joinedOffset, {}, &Piece::joinedOffset);
    const Piece& piece = *std::prev(after);
    return {piece.offset + (joinedOffset - piece.joinedOffset), piece.line};
}

std::string_view LineWords::next() {
    while (position_ < text_.size() && isAsciiSpace(text_[position_])) {
        ++position_;
    }
    const std::size_t start = position_;
    // a trailing comment: position_ stays on the '#', so rest() still returns it
    if (start < text_.size() && text_[start] == '#') {
        return text_.substr(start, 0);
    }
    while (position_ < text_.size() && !isAsciiSpace(text_[position_])) {
        ++position_;
    }
    return text_.substr(start, position_ - start);
}

std::string_view LineWords::rest() {
    while (position_ < text_.size() && isAsciiSpace(text_[position_])) {
        ++position_;
    }
    std::string_view rest = text_.substr(position_);
    while (!rest.empty() && isAsciiSpace(rest.back())) {
        rest.remove_suffix(1);
    }
    position_ = text_.size();
    return rest.empty() ? text_.substr(text_.size()) : rest;
}

bool LineWords::atEnd() const {
    const std::string_view left = text_.substr(position_);
    return sIsBlank(left) || sIsComment(left);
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
