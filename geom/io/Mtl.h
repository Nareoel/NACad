#pragma once

#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "geom/core/Types.h"
#include "geom/io/ReadError.h"

namespace Geom {

/// The options of a texture map line that rendering may use.
///
/// readMtl() checks the other options of the spec and drops them.
struct TextureMapOptions {
    Scalar bumpMultiplier{1};  ///< `-bm`
    Vec3 offset{0, 0, 0};      ///< `-o u [v [w]]`
    Vec3 scale{1, 1, 1};       ///< `-s u [v [w]]`
    bool clamp{false};         ///< `-clamp on|off`
    bool operator==(const TextureMapOptions&) const = default;
};

/// A texture image and how to map it.
struct TextureMap {
    std::string path{};  ///< as written, relative to the `.mtl` file; empty = none
    TextureMapOptions options{};
    bool operator==(const TextureMap&) const = default;
};

/// One `newmtl` block of an MTL file.
///
/// Missing keys keep these defaults (the spec defines none; they are common practice). Values are kept as
/// written: colours and opacity aren't clamped.
struct ObjMaterial {
    std::string name{};
    Vec3 ambient{0, 0, 0};      ///< `Ka`
    Vec3 diffuse{1, 1, 1};      ///< `Kd`
    Vec3 specular{0, 0, 0};     ///< `Ks`
    Vec3 emission{0, 0, 0};     ///< `Ke`
    Scalar shininess{0};        ///< `Ns`
    Scalar opacity{1};          ///< `d`, or 1 - `Tr` when the block has no `d`
    int illumination{0};        ///< `illum`
    TextureMap ambientMap{};    ///< `map_Ka`
    TextureMap diffuseMap{};    ///< `map_Kd`
    TextureMap specularMap{};   ///< `map_Ks`
    TextureMap emissionMap{};   ///< `map_Ke`
    TextureMap shininessMap{};  ///< `map_Ns`
    TextureMap opacityMap{};    ///< `map_d`
    TextureMap bumpMap{};       ///< `map_Bump` or `bump`
    /// Compares values: NaN differs from itself, -0.0 equals +0.0.
    bool operator==(const ObjMaterial&) const = default;
};

/// Reads MTL text into its materials, in file order; an empty file, or one without data, gives none.
///
/// Keys (in any case; every other line, such as `Ni`, `disp`, `decal`, `refl`, PBR keys or unknown words, is
/// skipped, also before the first `newmtl`):
/// - `newmtl`: the trimmed rest of the line is the name, `#` included (`newmtl Material #1`). A repeated name
///   keeps the first material; the later block is still read and checked, then dropped.
/// - `Ka`, `Kd`, `Ks`, `Ke`: 1 number (grey) or 3. The `spectral` and `xyz` forms are skipped and don't
///   change the value.
/// - `Ns`, `d`, `Tr`: one number. `d` may have `-halo` before it, which is dropped. `Tr` sets opacity = 1 -
///   Tr only while the block has no `d` line, so `d` wins in either order.
/// - `illum`: one integer, with an optional leading `+`.
/// - `map_Ka`, `map_Kd`, `map_Ks`, `map_Ke`, `map_Ns`, `map_d`, `map_Bump`, `bump`: options, then the trimmed
///   rest of the line as the path, with inner spaces, backslashes, absolute paths and `#` kept
///   (`map_Kd tex#1.png`). A word starting with `-` is always taken as an option, so a path can't start with
///   one.
///
/// A later line of the same key replaces the earlier value.
///
/// Map options (names and words in any case):
/// - `-blendu`, `-blendv`, `-clamp`, `-cc`: `on` or `off`.
/// - `-boost`, `-texres`, `-bm`: one number.
/// - `-mm`: two numbers.
/// - `-o`, `-s`, `-t`: one to three numbers. Following words are taken while they are numbers; missing ones
///   keep their defaults.
/// - `-imfchan`: `r`, `g`, `b`, `m`, `l` or `z`.
/// - `-type`: `sphere`, or `cube_` followed by `top`, `bottom`, `front`, `back`, `left` or `right`.
///
/// Whole-line comments, backslash continuations and a leading UTF-8 BOM follow TextScanner. In colours, `Ns`,
/// `d`, `Tr`, `illum` and option values a word starting with `#` ends the data (`Kd 1 1 1 # red`).
///
/// Errors, each at its exact offset and line:
/// - UnexpectedToken: one of the keys above before the first `newmtl`, an extra word after a value, an
///   unknown option, or a bad on/off, channel or type word.
/// - UnexpectedEnd: a missing name, value or path.
/// - InvalidNumber: a word that isn't a number (for `illum`: an `int`).
std::expected<std::vector<ObjMaterial>, ReadError> readMtl(std::span<const std::byte> bytes);

/// Finds the material for every name, e.g. for ObjData::materialNames.
///
/// A triangle t then has the material `materials[match[faceMaterials[t]]]` when both indices are valid.
///
/// \return Per name the index of the first material with exactly that name (case-sensitive), or cInvalidIndex
///     when there is none. Materials from index cInvalidIndex on can't be named by an Index and are never
///     matched.
std::vector<Index> matchMaterials(std::span<const std::string> names, std::span<const ObjMaterial> materials);

}  // namespace Geom
