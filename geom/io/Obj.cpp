#include "geom/io/Obj.h"
#include "geom/io/TextScanner.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace Geom {

namespace {

enum class Element { Position, TexCoord, Normal };

// one leading '+' is allowed as in parseScalar(); 0, a partly read word and more than 64 bits fail
std::optional<std::int64_t> sParseIndexNumber(std::string_view word) {
    if (word.starts_with('+')) {
        word.remove_prefix(1);
        if (word.starts_with('-')) {
            return std::nullopt;
        }
    }
    std::int64_t value{};
    const char* end = word.data() + word.size();
    const auto [last, error] = std::from_chars(word.data(), end, value);
    if (error != std::errc{} || last != end || value == 0) {
        return std::nullopt;
    }
    return value;
}

// a face corner split at '/': the position part, and the vt and vn parts (empty when absent)
struct CornerParts {
    std::string_view position;
    std::string_view texCoord;
    std::string_view normal;
};

// v, v/vt, v//vn or v/vt/vn; anything else (an empty part, a trailing '/', a fourth part) fails
std::optional<CornerParts> sSplitCorner(std::string_view word) {
    CornerParts parts;
    const std::size_t first = word.find('/');
    parts.position = word.substr(0, first);
    if (parts.position.empty()) {
        return std::nullopt;
    }
    if (first == std::string_view::npos) {
        return parts;
    }
    const std::string_view tail = word.substr(first + 1);
    const std::size_t second = tail.find('/');
    parts.texCoord = tail.substr(0, second);
    if (second == std::string_view::npos) {
        return parts.texCoord.empty() ? std::nullopt : std::optional(parts);
    }
    parts.normal = tail.substr(second + 1);
    if (parts.normal.empty() || parts.normal.find('/') != std::string_view::npos) {
        return std::nullopt;
    }
    return parts;
}

struct Corner {
    Index position{cInvalidIndex};
    Index texCoord{cInvalidIndex};
    Index normal{cInvalidIndex};
};

// a positive index beyond the entries read so far, checked once the whole file is read
struct ForwardReference {
    Element element{Element::Position};
    Index index{0};
    TextLocation location;
};

class ObjReader {
   public:
    explicit ObjReader(std::span<const std::byte> bytes) : scanner_(bytes) {}

    std::expected<ObjData, ReadError> read() {
        for (auto line = scanner_.nextLine(); line; line = scanner_.nextLine()) {
            if (const auto failure = readStatement_(line->text)) {
                return std::unexpected(*failure);
            }
        }
        for (const ForwardReference& reference : forwardReferences_) {
            if (reference.index >= count_(reference.element)) {
                return std::unexpected(error_(ReadErrorKind::IndexOutOfRange, reference.location));
            }
        }
        return std::move(data_);
    }

   private:
    ReadError error_(ReadErrorKind kind, TextLocation location) const {
        return {kind, location.offset, location.line};
    }
    ReadError error_(ReadErrorKind kind, std::string_view part) const {
        return error_(kind, scanner_.locate(part));
    }

    std::size_t count_(Element element) const {
        return element == Element::Position   ? data_.mesh.positions.size()
               : element == Element::TexCoord ? data_.texCoords.size()
                                              : data_.normals.size();
    }

    std::optional<ReadError> readStatement_(std::string_view text) {
        LineWords words(text);
        const std::string_view directive = words.next();
        if (equalsIgnoringCase(directive, "v")) {
            return readPosition_(words);
        }
        if (equalsIgnoringCase(directive, "vt")) {
            return readTexCoord_(words);
        }
        if (equalsIgnoringCase(directive, "vn")) {
            return readNormal_(words);
        }
        if (equalsIgnoringCase(directive, "f")) {
            return readFace_(words);
        }
        if (equalsIgnoringCase(directive, "usemtl")) {
            return readMaterial_(words);
        }
        if (equalsIgnoringCase(directive, "mtllib")) {
            const std::string_view name = words.rest();
            if (name.empty()) {
                return error_(ReadErrorKind::UnexpectedEnd, name);
            }
            data_.materialLibraries.emplace_back(name);
        }
        // o, g, s, l, p, curves and anything unknown: not part of a triangle mesh
        return std::nullopt;
    }

    // the next word as a number; an empty word fails with UnexpectedEnd
    std::expected<Scalar, ReadError> nextScalar_(LineWords& words) const {
        const std::string_view word = words.next();
        if (word.empty()) {
            return std::unexpected(error_(ReadErrorKind::UnexpectedEnd, word));
        }
        const auto value = parseScalar(word);
        if (!value) {
            return std::unexpected(error_(ReadErrorKind::InvalidNumber, word));
        }
        return *value;
    }

    // `Count` required numbers
    template <int Count>
    std::expected<Eigen::Matrix<Scalar, Count, 1>, ReadError> readScalars_(LineWords& words) const {
        Eigen::Matrix<Scalar, Count, 1> values;
        for (int i = 0; i < Count; ++i) {
            const auto value = nextScalar_(words);
            if (!value) {
                return std::unexpected(value.error());
            }
            values[i] = *value;
        }
        return values;
    }

    std::optional<ReadError> readPosition_(LineWords& words) {
        const auto position = readScalars_<3>(words);
        if (!position) {
            return position.error();
        }
        // w, or the r g b of a vertex colour: checked and dropped
        for (auto word = words.next(); !word.empty(); word = words.next()) {
            if (!parseScalar(word)) {
                return error_(ReadErrorKind::InvalidNumber, word);
            }
        }
        if (!fitsMeshIds(data_.mesh.positions.size() + 1, data_.mesh.triangles.size())) {
            return error_(ReadErrorKind::TooManyElements, scanner_.locate(words.next()));
        }
        data_.mesh.positions.push_back(*position);
        return std::nullopt;
    }

    std::optional<ReadError> readTexCoord_(LineWords& words) {
        const auto u = nextScalar_(words);
        if (!u) {
            return u.error();
        }
        Vec2 texCoord(*u, 0.0);
        // v, then w (checked and dropped)
        for (int i = 0; i < 2 && !words.atEnd(); ++i) {
            const auto value = nextScalar_(words);
            if (!value) {
                return value.error();
            }
            if (i == 0) {
                texCoord.y() = *value;
            }
        }
        if (const auto extra = words.next(); !extra.empty()) {
            return error_(ReadErrorKind::UnexpectedToken, extra);
        }
        data_.texCoords.push_back(texCoord);
        return std::nullopt;
    }

    std::optional<ReadError> readNormal_(LineWords& words) {
        const auto normal = readScalars_<3>(words);
        if (!normal) {
            return normal.error();
        }
        if (const auto extra = words.next(); !extra.empty()) {
            return error_(ReadErrorKind::UnexpectedToken, extra);
        }
        data_.normals.push_back(*normal);
        return std::nullopt;
    }

    std::optional<ReadError> readMaterial_(LineWords& words) {
        const std::string_view name = words.rest();
        if (name.empty()) {
            return error_(ReadErrorKind::UnexpectedEnd, name);
        }
        if (const auto found = materialIds_.find(name); found != materialIds_.end()) {
            currentMaterial_ = found->second;
            return std::nullopt;
        }
        // more names than lines a 32-bit Index can count
        if (data_.materialNames.size() >= cInvalidIndex) {
            return error_(ReadErrorKind::TooManyElements, name);
        }
        currentMaterial_ = static_cast<Index>(data_.materialNames.size());
        data_.materialNames.emplace_back(name);
        materialIds_.emplace(name, currentMaterial_);
        return std::nullopt;
    }

    // a 1-based or negative index into the `element` entries; a positive one beyond the entries so far is
    // stored as it is and remembered for the check at the end
    std::expected<Index, ReadError> resolve_(std::string_view part, Element element) {
        const auto number = sParseIndexNumber(part);
        if (!number) {
            return std::unexpected(error_(ReadErrorKind::InvalidIndex, part));
        }
        const auto count = static_cast<std::int64_t>(count_(element));
        // number - 1 >= 0 can't overflow, and with 0 <= count < 2^63 neither can count + number for any
        // negative number, INT64_MIN included
        const std::int64_t index = *number > 0 ? *number - 1 : count + *number;
        if (index < 0 || index >= std::int64_t{cInvalidIndex}) {
            return std::unexpected(error_(ReadErrorKind::IndexOutOfRange, part));
        }
        if (index >= count) {
            forwardReferences_.push_back({element, static_cast<Index>(index), scanner_.locate(part)});
        }
        return static_cast<Index>(index);
    }

    std::optional<ReadError> readFace_(LineWords& words) {
        corners_.clear();
        std::string_view word = words.next();
        for (; !word.empty(); word = words.next()) {
            const auto parts = sSplitCorner(word);
            if (!parts) {
                return error_(ReadErrorKind::InvalidIndex, word);
            }
            Corner corner;
            const auto position = resolve_(parts->position, Element::Position);
            if (!position) {
                return position.error();
            }
            corner.position = *position;
            if (!parts->texCoord.empty()) {
                const auto texCoord = resolve_(parts->texCoord, Element::TexCoord);
                if (!texCoord) {
                    return texCoord.error();
                }
                corner.texCoord = *texCoord;
            }
            if (!parts->normal.empty()) {
                const auto normal = resolve_(parts->normal, Element::Normal);
                if (!normal) {
                    return normal.error();
                }
                corner.normal = *normal;
            }
            corners_.push_back(corner);
        }
        if (corners_.size() < 3) {
            return error_(ReadErrorKind::UnexpectedEnd, word);
        }
        const std::size_t triangleCount = corners_.size() - 2;
        if (triangleCount > std::numeric_limits<std::size_t>::max() - data_.mesh.triangles.size() ||
            !fitsMeshIds(data_.mesh.positions.size(), data_.mesh.triangles.size() + triangleCount)) {
            return error_(ReadErrorKind::TooManyElements, scanner_.locate(word));
        }
        const Corner& first = corners_.front();
        for (std::size_t k = 1; k + 1 < corners_.size(); ++k) {
            const Corner& b = corners_[k];
            const Corner& c = corners_[k + 1];
            data_.mesh.triangles.push_back({first.position, b.position, c.position});
            data_.cornerTexCoords.push_back({first.texCoord, b.texCoord, c.texCoord});
            data_.cornerNormals.push_back({first.normal, b.normal, c.normal});
            data_.faceMaterials.push_back(currentMaterial_);
        }
        return std::nullopt;
    }

    TextScanner scanner_;
    ObjData data_;
    Index currentMaterial_{cInvalidIndex};
    std::map<std::string, Index, std::less<>> materialIds_;  // std::less<> finds a string_view
    std::vector<ForwardReference> forwardReferences_;
    std::vector<Corner> corners_;  // of the current face, kept to reuse its memory
};

// --- writer ---

void sAppendText(std::vector<std::byte>& out, std::string_view text) {
    const auto bytes = std::as_bytes(std::span(text));
    out.insert(out.end(), bytes.begin(), bytes.end());
}

// the shortest text that reads back to the same double, the same in every standard library
void sAppendScalar(std::vector<std::byte>& out, Scalar value) {
    std::array<char, 32> buffer{};
    buffer[0] = ' ';
    const auto [end, error] = std::to_chars(buffer.data() + 1, buffer.data() + buffer.size(), value);
    sAppendText(out, std::string_view(buffer.data(), end));
}

void sAppendIndex(std::vector<std::byte>& out, Index index) {
    std::array<char, 16> buffer{};
    // 1-based, in 64 bits so cInvalidIndex - 1 + 1 can't wrap
    const auto [end, error] =
        std::to_chars(buffer.data(), buffer.data() + buffer.size(), std::uint64_t{index} + 1);
    sAppendText(out, std::string_view(buffer.data(), end));
}

template <int Count>
void sAppendLine(std::vector<std::byte>& out, std::string_view directive,
                 const Eigen::Matrix<Scalar, Count, 1>& values) {
    sAppendText(out, directive);
    for (int i = 0; i < Count; ++i) {
        sAppendScalar(out, values[i]);
    }
    sAppendText(out, "\n");
}

// a name readObj() reads back as it is: the rest of a usemtl or mtllib line, trimmed ('#' included, as the
// line starts with the directive)
bool sIsWritableName(std::string_view name) {
    return !name.empty() && !isAsciiSpace(name.front()) && !isAsciiSpace(name.back()) &&
           name.back() != '\\' && name.find('\n') == std::string_view::npos;
}

bool sValidCorners(const std::vector<std::array<Index, 3>>& corners, std::size_t faceCount,
                   std::size_t entryCount) {
    return corners.size() == faceCount && std::ranges::all_of(corners, [entryCount](const auto& face) {
               return std::ranges::all_of(
                   face, [entryCount](Index index) { return index == cInvalidIndex || index < entryCount; });
           });
}

bool sIsWritable(const ObjData& data) {
    const std::size_t faceCount = data.mesh.triangles.size();
    if (!hasValidIndices(data.mesh) ||
        !sValidCorners(data.cornerTexCoords, faceCount, data.texCoords.size()) ||
        !sValidCorners(data.cornerNormals, faceCount, data.normals.size()) ||
        data.faceMaterials.size() != faceCount) {
        return false;
    }
    // faces without a material can only come first: OBJ can't go back to none after a usemtl
    const auto firstWithMaterial =
        std::ranges::find_if(data.faceMaterials, [](Index material) { return material != cInvalidIndex; });
    const std::size_t materialCount = data.materialNames.size();
    if (!std::all_of(firstWithMaterial, data.faceMaterials.end(),
                     [materialCount](Index material) { return material < materialCount; })) {
        return false;
    }
    std::unordered_set<std::string_view> names;
    return std::ranges::all_of(
               data.materialNames,
               [&](const std::string& name) { return sIsWritableName(name) && names.insert(name).second; }) &&
           std::ranges::all_of(data.materialLibraries, sIsWritableName);
}

void sAppendFace(std::vector<std::byte>& out, const Triangle& triangle, const std::array<Index, 3>* texCoords,
                 const std::array<Index, 3>* normals) {
    sAppendText(out, "f");
    for (std::size_t k = 0; k < 3; ++k) {
        sAppendText(out, " ");
        sAppendIndex(out, triangle[k]);
        const Index texCoord = texCoords != nullptr ? (*texCoords)[k] : cInvalidIndex;
        const Index normal = normals != nullptr ? (*normals)[k] : cInvalidIndex;
        if (texCoord != cInvalidIndex) {
            sAppendText(out, "/");
            sAppendIndex(out, texCoord);
        } else if (normal != cInvalidIndex) {
            sAppendText(out, "/");
        }
        if (normal != cInvalidIndex) {
            sAppendText(out, "/");
            sAppendIndex(out, normal);
        }
    }
    sAppendText(out, "\n");
}

constexpr std::string_view cHeader = "# NACad\n";

void sAppendPositions(std::vector<std::byte>& out, const IndexedMesh& mesh) {
    for (const Vec3& position : mesh.positions) {
        sAppendLine<3>(out, "v", position);
    }
}

// readObj() registers material names in the order of their first usemtl, so every name before `material`
// that no face used yet gets its usemtl line first
void sAppendMaterialsUpTo(std::vector<std::byte>& out, const ObjData& data, std::size_t material,
                          std::size_t& written) {
    for (; written < material; ++written) {
        sAppendText(out, "usemtl ");
        sAppendText(out, data.materialNames[written]);
        sAppendText(out, "\n");
    }
}

}  // namespace

std::expected<ObjData, ReadError> readObj(std::span<const std::byte> bytes) {
    return ObjReader(bytes).read();
}

std::optional<std::vector<std::byte>> writeObj(const ObjData& data) {
    if (!sIsWritable(data)) {
        return std::nullopt;
    }
    std::vector<std::byte> out;
    sAppendText(out, cHeader);
    for (const std::string& library : data.materialLibraries) {
        sAppendText(out, "mtllib ");
        sAppendText(out, library);
        sAppendText(out, "\n");
    }
    sAppendPositions(out, data.mesh);
    for (const Vec2& texCoord : data.texCoords) {
        sAppendLine<2>(out, "vt", texCoord);
    }
    for (const Vec3& normal : data.normals) {
        sAppendLine<3>(out, "vn", normal);
    }
    Index current = cInvalidIndex;
    std::size_t registered = 0;  // names with a usemtl line so far: always a prefix of materialNames
    for (std::size_t face = 0; face < data.mesh.triangles.size(); ++face) {
        if (const Index material = data.faceMaterials[face]; material != current) {
            sAppendMaterialsUpTo(out, data, material, registered);
            sAppendText(out, "usemtl ");
            sAppendText(out, data.materialNames[material]);
            sAppendText(out, "\n");
            registered = std::max<std::size_t>(registered, std::size_t{material} + 1);
            current = material;
        }
        sAppendFace(out, data.mesh.triangles[face], &data.cornerTexCoords[face], &data.cornerNormals[face]);
    }
    sAppendMaterialsUpTo(out, data, data.materialNames.size(), registered);
    return out;
}

std::optional<std::vector<std::byte>> writeObj(const IndexedMesh& mesh) {
    if (!hasValidIndices(mesh)) {
        return std::nullopt;
    }
    std::vector<std::byte> out;
    sAppendText(out, cHeader);
    sAppendPositions(out, mesh);
    for (const Triangle& triangle : mesh.triangles) {
        sAppendFace(out, triangle, nullptr, nullptr);
    }
    return out;
}

}  // namespace Geom
