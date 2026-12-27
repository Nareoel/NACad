#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// STL test data built without Geom::writeStl, so a writer bug can't hide a reader bug
namespace StlSamples {

inline std::span<const std::byte> bytesOf(std::string_view text) { return std::as_bytes(std::span(text)); }

inline std::string textOf(std::span<const std::byte> bytes) {
    std::string text;
    for (const std::byte byte : bytes) {
        text.push_back(static_cast<char>(byte));
    }
    return text;
}

using Float3 = std::array<float, 3>;

struct Face {
    Float3 normal{};
    std::array<Float3, 3> corners{};
    std::uint16_t attribute{0};
};

// little-endian by shifts, independent of the machine's byte order
inline void appendLe(std::vector<std::byte>& out, std::uint32_t value, int byteCount) {
    for (int i = 0; i < byteCount; ++i) {
        out.push_back(static_cast<std::byte>((value >> (8 * i)) & 0xFFU));
    }
}

inline void appendFloat(std::vector<std::byte>& out, float value) {
    appendLe(out, std::bit_cast<std::uint32_t>(value), 4);
}

// a binary STL: `header` cut or zero-padded to 80 bytes, `declaredCount` at byte 80 (it may differ from the
// number of faces given), the faces, then `extraBytes` zero bytes
inline std::vector<std::byte> binaryStl(std::string_view header, const std::vector<Face>& faces,
                                        std::uint32_t declaredCount, std::size_t extraBytes = 0) {
    std::vector<std::byte> out;
    for (std::size_t i = 0; i < 80; ++i) {
        out.push_back(i < header.size() ? static_cast<std::byte>(header[i]) : std::byte{0});
    }
    appendLe(out, declaredCount, 4);
    for (const Face& face : faces) {
        for (const float value : face.normal) {
            appendFloat(out, value);
        }
        for (const Float3& corner : face.corners) {
            for (const float value : corner) {
                appendFloat(out, value);
            }
        }
        appendLe(out, face.attribute, 2);
    }
    out.resize(out.size() + extraBytes, std::byte{0});
    return out;
}

inline std::vector<std::byte> binaryStl(std::string_view header, const std::vector<Face>& faces) {
    return binaryStl(header, faces, static_cast<std::uint32_t>(faces.size()));
}

// (0, 0, 0), (1, 0, 0), (0, 1, 0) with normal +z
inline Face unitTriangle() { return {{0, 0, 1}, {{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}}}; }

// written byte by byte: what writeStl() makes of the unit triangle
// clang-format off
constexpr std::array<std::uint8_t, 134> cOneTriangle{
    // header "NACad binary STL", zero-padded to 80 bytes
    'N', 'A', 'C', 'a', 'd', ' ', 'b', 'i', 'n', 'a', 'r', 'y', ' ', 'S', 'T', 'L',
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0x01, 0x00, 0x00, 0x00,                                                  // one face
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3F,  // normal 0 0 1
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // 0 0 0
    0x00, 0x00, 0x80, 0x3F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // 1 0 0
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3F, 0x00, 0x00, 0x00, 0x00,  // 0 1 0
    0x00, 0x00};                                                             // attribute
// clang-format on

inline std::vector<std::byte> oneTriangle() {
    const auto bytes = std::as_bytes(std::span(cOneTriangle));
    return {bytes.begin(), bytes.end()};
}

// the same file with a header that starts with "solid", as some exporters write
inline std::vector<std::byte> oneTriangleSolidHeader() {
    auto bytes = oneTriangle();
    constexpr std::string_view cHeader = "solid but binary";
    for (std::size_t i = 0; i < cHeader.size(); ++i) {
        bytes[i] = static_cast<std::byte>(cHeader[i]);
    }
    return bytes;
}

constexpr std::string_view cAsciiTriangle = R"(solid triangle
  facet normal 0 0 1
    outer loop
      vertex 0 0 0
      vertex 1 0 0
      vertex 0 1 0
    endloop
  endfacet
endsolid triangle
)";

}  // namespace StlSamples
