#include "geom/io/Stl.h"
#include "geom/indexed/Normals.h"
#include "geom/io/TextScanner.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>

namespace Geom {

namespace {

// under IEEE 754 a double beyond the float range converts to +-inf
static_assert(std::numeric_limits<float>::is_iec559, "binary STL stores IEEE 754 float32");

constexpr std::size_t cHeaderSize = 80;
constexpr std::size_t cPrefixSize = cHeaderSize + 4;          // header + face count
constexpr std::size_t cFaceSize = 50;                         // 12 float32 + a 16-bit attribute
constexpr std::string_view cHeaderText = "NACad binary STL";  // must never start with "solid"
constexpr std::string_view cSolidName = "NACad";

template <class T>
T sReadLe(std::span<const std::byte> bytes, std::size_t offset) {
    T value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(T));
    if constexpr (std::endian::native == std::endian::big) {
        value = std::byteswap(value);
    }
    return value;
}

template <class T>
void sAppendLe(std::vector<std::byte>& out, T value) {
    if constexpr (std::endian::native == std::endian::big) {
        value = std::byteswap(value);
    }
    const auto bytes = std::bit_cast<std::array<std::byte, sizeof(T)>>(value);
    out.insert(out.end(), bytes.begin(), bytes.end());
}

Scalar sReadFloat(std::span<const std::byte> bytes, std::size_t offset) {
    return std::bit_cast<float>(sReadLe<std::uint32_t>(bytes, offset));
}

// the soup of `faceCount` faces gets ids in the half-edge Mesh; 3 n is computed without overflowing a
// 32-bit size_t
bool sFitsSoup(std::uint64_t faceCount) {
    return faceCount <= std::numeric_limits<std::size_t>::max() / 3 &&
           fitsMeshIds(static_cast<std::size_t>(3 * faceCount), static_cast<std::size_t>(faceCount));
}

bool sStartsWithSolid(std::span<const std::byte> bytes) {
    // char may alias any object, so the bytes are read as text without a copy
    std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    if (text.starts_with(cUtf8Bom)) {
        text.remove_prefix(cUtf8Bom.size());
    }
    const auto first = std::ranges::find_if_not(text, isAsciiSpace);
    text.remove_prefix(static_cast<std::size_t>(first - text.begin()));
    return text.size() >= 5 && equalsIgnoringCase(text.substr(0, 5), "solid");
}

std::expected<IndexedMesh, ReadError> sReadBinary(std::span<const std::byte> bytes) {
    if (bytes.size() < cPrefixSize) {
        return std::unexpected(ReadError{ReadErrorKind::Truncated, bytes.size()});
    }
    const std::uint32_t faceCount = sReadLe<std::uint32_t>(bytes, cHeaderSize);
    // in std::uint64_t: size_t is 32-bit in wasm32
    const std::uint64_t expectedSize = cPrefixSize + cFaceSize * std::uint64_t{faceCount};
    if (bytes.size() < expectedSize) {
        return std::unexpected(ReadError{ReadErrorKind::Truncated, bytes.size()});
    }
    if (bytes.size() > expectedSize) {
        return std::unexpected(
            ReadError{ReadErrorKind::TrailingData, static_cast<std::size_t>(expectedSize)});
    }
    if (!sFitsSoup(faceCount)) {
        return std::unexpected(ReadError{ReadErrorKind::TooManyElements, cHeaderSize});
    }
    IndexedMesh mesh;
    // the bytes for every face exist, so this is bounded by the buffer size
    mesh.positions.reserve(3 * std::size_t{faceCount});
    mesh.triangles.reserve(faceCount);
    for (std::uint32_t face = 0; face < faceCount; ++face) {
        // skips the stored normal (12 bytes); the attribute after the corners is ignored
        const std::size_t corners = cPrefixSize + cFaceSize * std::size_t{face} + 12;
        for (std::size_t corner = 0; corner < 3; ++corner) {
            const std::size_t at = corners + 12 * corner;
            mesh.positions.emplace_back(sReadFloat(bytes, at), sReadFloat(bytes, at + 4),
                                        sReadFloat(bytes, at + 8));
        }
        const Index first = 3 * face;
        mesh.triangles.push_back({first, first + 1, first + 2});
    }
    return mesh;
}

class AsciiReader {
   public:
    explicit AsciiReader(std::span<const std::byte> bytes) : scanner_(bytes) {
        // the smallest facet text is about 150 bytes
        const std::size_t faceGuess = bytes.size() / 250;
        mesh_.positions.reserve(3 * faceGuess);
        mesh_.triangles.reserve(faceGuess);
    }

    std::expected<IndexedMesh, ReadError> read() {
        std::string_view word = scanner_.next();
        while (true) {
            if (!equalsIgnoringCase(word, "solid")) {
                return std::unexpected(error_(ReadErrorKind::UnexpectedToken));
            }
            scanner_.skipLine();
            if (const auto failure = readFacets_()) {
                return std::unexpected(*failure);
            }
            scanner_.skipLine();
            // some writers pad the file with Ctrl-Z (0x1A) or NUL bytes
            if (scanner_.onlyControlLeft()) {
                return std::move(mesh_);
            }
            word = scanner_.next();
        }
    }

   private:
    ReadError error_(ReadErrorKind kind) const { return {kind, scanner_.offset(), scanner_.line()}; }

    // the next word, which must be `keyword`
    std::optional<ReadError> expect_(std::string_view keyword) {
        const std::string_view word = scanner_.next();
        if (word.empty()) {
            return error_(ReadErrorKind::UnexpectedEnd);
        }
        if (!equalsIgnoringCase(word, keyword)) {
            return error_(ReadErrorKind::UnexpectedToken);
        }
        return std::nullopt;
    }

    // facets up to and including endsolid
    std::optional<ReadError> readFacets_() {
        while (true) {
            const std::string_view word = scanner_.next();
            if (word.empty()) {
                return error_(ReadErrorKind::UnexpectedEnd);
            }
            if (equalsIgnoringCase(word, "endsolid")) {
                return std::nullopt;
            }
            if (!equalsIgnoringCase(word, "facet")) {
                return error_(ReadErrorKind::UnexpectedToken);
            }
            if (const auto failure = readFacet_()) {
                return failure;
            }
        }
    }

    // the rest of a facet after its "facet" keyword
    std::optional<ReadError> readFacet_() {
        if (const auto failure = expect_("normal")) {
            return failure;
        }
        // the stored normal isn't used, so its words aren't parsed: old exporters wrote "1.#QNAN" there
        for (int i = 0; i < 3; ++i) {
            if (scanner_.next().empty()) {
                return error_(ReadErrorKind::UnexpectedEnd);
            }
        }
        if (const auto failure = expect_("outer")) {
            return failure;
        }
        if (const auto failure = expect_("loop")) {
            return failure;
        }
        std::array<Vec3, 3> corners;
        for (Vec3& corner : corners) {
            if (const auto failure = expect_("vertex")) {
                return failure;
            }
            for (int axis = 0; axis < 3; ++axis) {
                const std::string_view word = scanner_.next();
                if (word.empty()) {
                    return error_(ReadErrorKind::UnexpectedEnd);
                }
                const auto value = parseFloat32(word);
                if (!value) {
                    return error_(ReadErrorKind::InvalidNumber);
                }
                // STL stores float32, so ASCII gives the same mesh as binary
                corner[axis] = *value;
            }
        }
        if (const auto failure = expect_("endloop")) {
            return failure;
        }
        if (const auto failure = expect_("endfacet")) {
            return failure;
        }
        if (!sFitsSoup(mesh_.triangles.size() + 1)) {
            return error_(ReadErrorKind::TooManyElements);
        }
        const auto first = static_cast<Index>(mesh_.positions.size());
        mesh_.positions.insert(mesh_.positions.end(), corners.begin(), corners.end());
        mesh_.triangles.push_back({first, first + 1, first + 2});
        return std::nullopt;
    }

    TextScanner scanner_;
    IndexedMesh mesh_;
};

void sAppendText(std::vector<std::byte>& out, std::string_view text) {
    const auto bytes = std::as_bytes(std::span(text));
    out.insert(out.end(), bytes.begin(), bytes.end());
}

// " x y z" with the shortest text of each float32 value, the same in every standard library
void sAppendFloats(std::vector<std::byte>& out, const Vec3& vector) {
    for (int axis = 0; axis < 3; ++axis) {
        std::array<char, 32> buffer{};
        buffer[0] = ' ';
        const auto [end, error] =
            std::to_chars(buffer.data() + 1, buffer.data() + buffer.size(), static_cast<float>(vector[axis]));
        sAppendText(out, std::string_view(buffer.data(), end));
    }
}

// a face as it is stored: its corners rounded to float32, and the normal of that float32 triangle, so writing
// what was read gives the same bytes
struct StoredFace {
    std::array<Vec3, 3> corners;
    Vec3 normal;
};

StoredFace sStoredFace(const IndexedMesh& mesh, const Triangle& triangle) {
    StoredFace face;
    for (std::size_t k = 0; k < 3; ++k) {
        face.corners[k] = mesh.positions[triangle[k]].cast<float>().cast<Scalar>();
    }
    face.normal = triangleNormal(face.corners[0], face.corners[1], face.corners[2]);
    return face;
}

void sAppendFloatsLe(std::vector<std::byte>& out, const Vec3& vector) {
    for (int axis = 0; axis < 3; ++axis) {
        sAppendLe(out, std::bit_cast<std::uint32_t>(static_cast<float>(vector[axis])));
    }
}

std::vector<std::byte> sWriteBinary(const IndexedMesh& mesh) {
    std::vector<std::byte> out;
    // in std::uint64_t: size_t is 32-bit in wasm32
    if (const std::uint64_t size = cPrefixSize + cFaceSize * std::uint64_t{mesh.triangles.size()};
        size <= std::numeric_limits<std::size_t>::max()) {
        out.reserve(static_cast<std::size_t>(size));
    }
    sAppendText(out, cHeaderText);
    out.resize(cHeaderSize, std::byte{0});
    sAppendLe(out, static_cast<std::uint32_t>(mesh.triangles.size()));
    for (const Triangle& triangle : mesh.triangles) {
        const StoredFace face = sStoredFace(mesh, triangle);
        sAppendFloatsLe(out, face.normal);
        for (const Vec3& corner : face.corners) {
            sAppendFloatsLe(out, corner);
        }
        sAppendLe(out, std::uint16_t{0});
    }
    return out;
}

std::vector<std::byte> sWriteAscii(const IndexedMesh& mesh) {
    std::vector<std::byte> out;
    sAppendText(out, "solid ");
    sAppendText(out, cSolidName);
    sAppendText(out, "\n");
    for (const Triangle& triangle : mesh.triangles) {
        const StoredFace face = sStoredFace(mesh, triangle);
        sAppendText(out, "  facet normal");
        sAppendFloats(out, face.normal);
        sAppendText(out, "\n    outer loop\n");
        for (const Vec3& corner : face.corners) {
            sAppendText(out, "      vertex");
            sAppendFloats(out, corner);
            sAppendText(out, "\n");
        }
        sAppendText(out, "    endloop\n  endfacet\n");
    }
    sAppendText(out, "endsolid ");
    sAppendText(out, cSolidName);
    sAppendText(out, "\n");
    return out;
}

}  // namespace

StlFormat detectStlFormat(std::span<const std::byte> bytes) {
    if (bytes.size() >= cPrefixSize) {
        const std::uint64_t faceCount = sReadLe<std::uint32_t>(bytes, cHeaderSize);
        if (bytes.size() == cPrefixSize + cFaceSize * faceCount) {
            return StlFormat::Binary;
        }
    }
    return sStartsWithSolid(bytes) ? StlFormat::Ascii : StlFormat::Binary;
}

std::expected<IndexedMesh, ReadError> readStl(std::span<const std::byte> bytes) {
    if (bytes.empty()) {
        return std::unexpected(ReadError{ReadErrorKind::Empty});
    }
    if (detectStlFormat(bytes) == StlFormat::Binary) {
        return sReadBinary(bytes);
    }
    return AsciiReader(bytes).read();
}

std::optional<std::vector<std::byte>> writeStl(const IndexedMesh& mesh, StlFormat format) {
    if (std::uint64_t{mesh.triangles.size()} > std::numeric_limits<std::uint32_t>::max()) {
        return std::nullopt;
    }
    if (!hasValidIndices(mesh)) {
        return std::nullopt;
    }
    return format == StlFormat::Binary ? sWriteBinary(mesh) : sWriteAscii(mesh);
}

}  // namespace Geom
