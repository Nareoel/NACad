#include "geom/io/Mtl.h"
#include "geom/io/TextScanner.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>

namespace Geom {

namespace {

enum class KeyKind { Colour, Shininess, Opacity, Transparency, Illumination, Map };

struct Key {
    std::string_view name;
    KeyKind kind{KeyKind::Colour};
    Vec3 ObjMaterial::* colour{nullptr};
    TextureMap ObjMaterial::* map{nullptr};
};

constexpr std::array cKeys{
    Key{"Ka", KeyKind::Colour, &ObjMaterial::ambient},
    Key{"Kd", KeyKind::Colour, &ObjMaterial::diffuse},
    Key{"Ks", KeyKind::Colour, &ObjMaterial::specular},
    Key{"Ke", KeyKind::Colour, &ObjMaterial::emission},
    Key{"Ns", KeyKind::Shininess},
    Key{"d", KeyKind::Opacity},
    Key{"Tr", KeyKind::Transparency},
    Key{"illum", KeyKind::Illumination},
    Key{"map_Ka", KeyKind::Map, nullptr, &ObjMaterial::ambientMap},
    Key{"map_Kd", KeyKind::Map, nullptr, &ObjMaterial::diffuseMap},
    Key{"map_Ks", KeyKind::Map, nullptr, &ObjMaterial::specularMap},
    Key{"map_Ke", KeyKind::Map, nullptr, &ObjMaterial::emissionMap},
    Key{"map_Ns", KeyKind::Map, nullptr, &ObjMaterial::shininessMap},
    Key{"map_d", KeyKind::Map, nullptr, &ObjMaterial::opacityMap},
    Key{"map_Bump", KeyKind::Map, nullptr, &ObjMaterial::bumpMap},
    Key{"bump", KeyKind::Map, nullptr, &ObjMaterial::bumpMap},
};

enum class OptionValue { OnOff, Number, TwoNumbers, OneToThreeNumbers, Channel, Projection };

// the TextureMapOptions field an option sets, if any
enum class OptionTarget { None, BumpMultiplier, Offset, Scale, Clamp };

struct Option {
    std::string_view name;
    OptionValue value{OptionValue::Number};
    OptionTarget target{OptionTarget::None};
};

constexpr std::array cOptions{
    Option{"-blendu", OptionValue::OnOff},
    Option{"-blendv", OptionValue::OnOff},
    Option{"-boost", OptionValue::Number},
    Option{"-mm", OptionValue::TwoNumbers},
    Option{"-o", OptionValue::OneToThreeNumbers, OptionTarget::Offset},
    Option{"-s", OptionValue::OneToThreeNumbers, OptionTarget::Scale},
    Option{"-t", OptionValue::OneToThreeNumbers},
    Option{"-texres", OptionValue::Number},
    Option{"-clamp", OptionValue::OnOff, OptionTarget::Clamp},
    Option{"-bm", OptionValue::Number, OptionTarget::BumpMultiplier},
    Option{"-imfchan", OptionValue::Channel},
    Option{"-type", OptionValue::Projection},
    Option{"-cc", OptionValue::OnOff},
};

constexpr std::array<std::string_view, 6> cChannels{"r", "g", "b", "m", "l", "z"};
constexpr std::array<std::string_view, 7> cProjections{"sphere",    "cube_top",  "cube_bottom", "cube_front",
                                                       "cube_back", "cube_left", "cube_right"};

bool sIsOneOf(std::string_view word, std::span<const std::string_view> words) {
    return std::ranges::any_of(words, [word](std::string_view w) { return equalsIgnoringCase(word, w); });
}

// a whole int word with one optional leading '+', as parseScalar() allows
std::optional<int> sParseInt(std::string_view word) {
    if (word.starts_with('+')) {
        word.remove_prefix(1);
        if (word.starts_with('-')) {
            return std::nullopt;
        }
    }
    int value{};
    const char* end = word.data() + word.size();
    const auto [last, error] = std::from_chars(word.data(), end, value);
    if (error != std::errc{} || last != end) {
        return std::nullopt;
    }
    return value;
}

class MtlReader {
   public:
    explicit MtlReader(std::span<const std::byte> bytes) : scanner_(bytes) {}

    std::expected<std::vector<ObjMaterial>, ReadError> read() {
        for (auto line = scanner_.nextLine(); line; line = scanner_.nextLine()) {
            if (const auto failure = readStatement_(line->text)) {
                return std::unexpected(*failure);
            }
        }
        return std::move(materials_);
    }

   private:
    ReadError error_(ReadErrorKind kind, std::string_view part) const {
        const TextLocation location = scanner_.locate(part);
        return {kind, location.offset, location.line};
    }

    std::optional<ReadError> readStatement_(std::string_view text) {
        LineWords words(text);
        const std::string_view name = words.next();
        if (equalsIgnoringCase(name, "newmtl")) {
            return readNewMaterial_(words);
        }
        const auto key =
            std::ranges::find_if(cKeys, [name](const Key& k) { return equalsIgnoringCase(name, k.name); });
        // Ni, disp, decal, refl, PBR keys and anything unknown: not used by the renderer
        if (key == cKeys.end()) {
            return std::nullopt;
        }
        if (current_ == nullptr) {
            return error_(ReadErrorKind::UnexpectedToken, name);
        }
        ObjMaterial& material = *current_;
        switch (key->kind) {
            case KeyKind::Colour:
                return readColour_(words, material.*(key->colour));
            case KeyKind::Shininess:
                return readSingleScalar_(words, material.shininess);
            case KeyKind::Opacity: {
                const auto failure = readOpacity_(words, material.opacity);
                hasOpacity_ = hasOpacity_ || !failure;
                return failure;
            }
            case KeyKind::Transparency: {
                Scalar transparency{0};
                const auto failure = readSingleScalar_(words, transparency);
                // d wins over Tr in either order
                if (!failure && !hasOpacity_) {
                    material.opacity = 1 - transparency;
                }
                return failure;
            }
            case KeyKind::Illumination:
                return readIllumination_(words, material.illumination);
            case KeyKind::Map:
                return readMap_(words, material.*(key->map));
        }
        std::unreachable();
    }

    std::optional<ReadError> readNewMaterial_(LineWords& words) {
        const std::string_view name = words.rest();
        if (name.empty()) {
            return error_(ReadErrorKind::UnexpectedEnd, name);
        }
        hasOpacity_ = false;
        if (names_.contains(name)) {
            discarded_ = ObjMaterial{};
            current_ = &discarded_;
            return std::nullopt;
        }
        names_.emplace(name);
        current_ = &materials_.emplace_back(ObjMaterial{.name = std::string(name)});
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

    std::optional<ReadError> expectEnd_(LineWords& words) const {
        if (const auto extra = words.next(); !extra.empty()) {
            return error_(ReadErrorKind::UnexpectedToken, extra);
        }
        return std::nullopt;
    }

    // r, or r g b
    std::optional<ReadError> readColour_(LineWords& words, Vec3& colour) const {
        const LineWords start = words;
        const std::string_view form = words.next();
        // a spectral curve file or CIE XYZ values: skipped, the value doesn't change
        if (equalsIgnoringCase(form, "spectral") || equalsIgnoringCase(form, "xyz")) {
            return std::nullopt;
        }
        words = start;
        const auto r = nextScalar_(words);
        if (!r) {
            return r.error();
        }
        if (words.atEnd()) {
            colour = Vec3(*r, *r, *r);
            return std::nullopt;
        }
        Vec3 value(*r, 0, 0);
        for (int i = 1; i < 3; ++i) {
            const auto component = nextScalar_(words);
            if (!component) {
                return component.error();
            }
            value[i] = *component;
        }
        if (const auto failure = expectEnd_(words)) {
            return failure;
        }
        colour = value;
        return std::nullopt;
    }

    std::optional<ReadError> readSingleScalar_(LineWords& words, Scalar& target) const {
        const auto value = nextScalar_(words);
        if (!value) {
            return value.error();
        }
        if (const auto failure = expectEnd_(words)) {
            return failure;
        }
        target = *value;
        return std::nullopt;
    }

    // "d factor" or "d -halo factor"
    std::optional<ReadError> readOpacity_(LineWords& words, Scalar& opacity) const {
        const LineWords start = words;
        if (!equalsIgnoringCase(words.next(), "-halo")) {
            words = start;
        }
        return readSingleScalar_(words, opacity);
    }

    std::optional<ReadError> readIllumination_(LineWords& words, int& illumination) const {
        const std::string_view word = words.next();
        if (word.empty()) {
            return error_(ReadErrorKind::UnexpectedEnd, word);
        }
        const auto value = sParseInt(word);
        if (!value) {
            return error_(ReadErrorKind::InvalidNumber, word);
        }
        if (const auto failure = expectEnd_(words)) {
            return failure;
        }
        illumination = *value;
        return std::nullopt;
    }

    // the next word, which must be one of `allowed` (any case)
    std::optional<ReadError> readWordOf_(LineWords& words, std::span<const std::string_view> allowed,
                                         std::string_view& word) const {
        word = words.next();
        if (word.empty()) {
            return error_(ReadErrorKind::UnexpectedEnd, word);
        }
        if (!sIsOneOf(word, allowed)) {
            return error_(ReadErrorKind::UnexpectedToken, word);
        }
        return std::nullopt;
    }

    std::optional<ReadError> readOption_(LineWords& words, const Option& option,
                                         TextureMapOptions& options) const {
        std::string_view word;
        switch (option.value) {
            case OptionValue::OnOff: {
                constexpr std::array<std::string_view, 2> cOnOff{"on", "off"};
                if (const auto failure = readWordOf_(words, cOnOff, word)) {
                    return failure;
                }
                if (option.target == OptionTarget::Clamp) {
                    options.clamp = equalsIgnoringCase(word, "on");
                }
                return std::nullopt;
            }
            case OptionValue::Number: {
                const auto value = nextScalar_(words);
                if (!value) {
                    return value.error();
                }
                if (option.target == OptionTarget::BumpMultiplier) {
                    options.bumpMultiplier = *value;
                }
                return std::nullopt;
            }
            case OptionValue::TwoNumbers:
                for (int i = 0; i < 2; ++i) {
                    if (const auto value = nextScalar_(words); !value) {
                        return value.error();
                    }
                }
                return std::nullopt;
            case OptionValue::OneToThreeNumbers:
                return readOneToThree_(words, option.target, options);
            case OptionValue::Channel:
                return readWordOf_(words, cChannels, word);
            case OptionValue::Projection:
                return readWordOf_(words, cProjections, word);
        }
        std::unreachable();
    }

    // u [v [w]]: v and w are taken while the following words are numbers; the missing ones keep the default
    std::optional<ReadError> readOneToThree_(LineWords& words, OptionTarget target,
                                             TextureMapOptions& options) const {
        const auto u = nextScalar_(words);
        if (!u) {
            return u.error();
        }
        Vec3 value = target == OptionTarget::Scale ? Vec3(1, 1, 1) : Vec3(0, 0, 0);
        value[0] = *u;
        for (int i = 1; i < 3; ++i) {
            const LineWords before = words;
            const auto component = parseScalar(words.next());
            if (!component) {
                words = before;
                break;
            }
            value[i] = *component;
        }
        if (target == OptionTarget::Offset) {
            options.offset = value;
        } else if (target == OptionTarget::Scale) {
            options.scale = value;
        }
        return std::nullopt;
    }

    std::optional<ReadError> readMap_(LineWords& words, TextureMap& map) const {
        TextureMap result;
        while (true) {
            const LineWords before = words;
            const std::string_view word = words.next();
            if (!word.starts_with('-')) {
                words = before;
                break;
            }
            const auto option = std::ranges::find_if(
                cOptions, [word](const Option& o) { return equalsIgnoringCase(word, o.name); });
            if (option == cOptions.end()) {
                return error_(ReadErrorKind::UnexpectedToken, word);
            }
            if (const auto failure = readOption_(words, *option, result.options)) {
                return failure;
            }
        }
        const std::string_view path = words.rest();
        if (path.empty()) {
            return error_(ReadErrorKind::UnexpectedEnd, path);
        }
        result.path = path;
        map = std::move(result);
        return std::nullopt;
    }

    TextScanner scanner_;
    std::vector<ObjMaterial> materials_;
    std::set<std::string, std::less<>> names_;  // std::less<> finds a string_view
    ObjMaterial* current_{nullptr};             // null before the first newmtl
    ObjMaterial discarded_;                     // the block of a repeated name
    bool hasOpacity_{false};                    // whether the current block has a d line so far
};

}  // namespace

std::expected<std::vector<ObjMaterial>, ReadError> readMtl(std::span<const std::byte> bytes) {
    return MtlReader(bytes).read();
}

std::vector<Index> matchMaterials(std::span<const std::string> names,
                                  std::span<const ObjMaterial> materials) {
    std::map<std::string_view, Index, std::less<>> firstOfName;
    const auto count = static_cast<Index>(std::min<std::size_t>(materials.size(), cInvalidIndex));
    for (Index i = 0; i < count; ++i) {
        firstOfName.emplace(materials[i].name, i);
    }
    std::vector<Index> result;
    result.reserve(names.size());
    for (const std::string& name : names) {
        const auto found = firstOfName.find(name);
        result.push_back(found != firstOfName.end() ? found->second : cInvalidIndex);
    }
    return result;
}

}  // namespace Geom
