#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

// shared by the reader and writer tests
namespace IoTestUtil {

inline std::span<const std::byte> bytesOf(std::string_view text) { return std::as_bytes(std::span(text)); }

inline std::string textOf(std::span<const std::byte> bytes) {
    std::string text;
    for (const std::byte byte : bytes) {
        text.push_back(static_cast<char>(byte));
    }
    return text;
}

}  // namespace IoTestUtil
