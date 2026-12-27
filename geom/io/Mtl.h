#pragma once

#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "geom/core/Types.h"
#include "geom/io/ReadError.h"

namespace Geom {

// the options of a texture map line that rendering may use; the other spec options are checked and dropped
struct TextureMapOptions {
    Scalar bumpMultiplier{1};  // -bm
    Vec3 offset{0, 0, 0};      // -o u [v [w]]
    Vec3 scale{1, 1, 1};       // -s u [v [w]]
    bool clamp{false};         // -clamp on|off
    bool operator==(const TextureMapOptions&) const = default;
};

struct TextureMap {
    std::string path{};  // as written, relative to the .mtl file; empty = none
    TextureMapOptions options{};
    bool operator==(const TextureMap&) const = default;
};

// one newmtl block. Missing keys keep these defaults (the spec defines none; common practice); values are
// kept as written, colours and opacity aren't clamped
struct ObjMaterial {
    std::string name{};
    Vec3 ambient{0, 0, 0};      // Ka
    Vec3 diffuse{1, 1, 1};      // Kd
    Vec3 specular{0, 0, 0};     // Ks
    Vec3 emission{0, 0, 0};     // Ke
    Scalar shininess{0};        // Ns
    Scalar opacity{1};          // d, or 1 - Tr when the block has no d
    int illumination{0};        // illum
    TextureMap ambientMap{};    // map_Ka
    TextureMap diffuseMap{};    // map_Kd
    TextureMap specularMap{};   // map_Ks
    TextureMap emissionMap{};   // map_Ke
    TextureMap shininessMap{};  // map_Ns
    TextureMap opacityMap{};    // map_d
    TextureMap bumpMap{};       // map_Bump, bump
    // compares values: NaN differs from itself, -0.0 equals +0.0
    bool operator==(const ObjMaterial&) const = default;
};

// reads MTL text into its materials in file order. Keys in any case: newmtl, Ka, Kd, Ks, Ke, Ns, d, Tr,
// illum, map_Ka, map_Kd, map_Ks, map_Ke, map_Ns, map_d, map_Bump and bump; every other line (Ni, disp, decal,
// refl, PBR keys such as Pr, Pm or norm, unknown words) is skipped, also before the first newmtl. newmtl
// takes the rest of the line as the name, '#' included ("newmtl Material #1"); a repeated name keeps the
// first material (the later block is still read and checked, then dropped). Colours take 1 number (grey) or
// 3; the "spectral" and "xyz" forms are skipped (the value doesn't change). Ns, d and Tr take one number (d
// may have "-halo" before it, which is dropped; Tr sets opacity = 1 - Tr only while the block has no d line,
// so d wins in either order), illum one integer. A map line takes options, then the rest of the line as the
// path (inner spaces, backslashes, absolute paths and '#' kept, "map_Kd tex#1.png"). Its options (names and
// on/off, channel and type values in any case) with their value counts: -blendu, -blendv, -clamp and -cc
// on|off, -boost, -texres and -bm one number, -mm two numbers, -o, -s and -t one to three numbers (following
// words are taken while they are numbers), -imfchan r|g|b|m|l|z, -type sphere or
// cube_top|bottom|front|back|left|right. A later line of the same key replaces the earlier value. Whole-line
// comments, backslash continuations and a leading UTF-8 BOM follow TextScanner; in colours, Ns, d, Tr, illum
// and option values a word starting with '#' ends the data ("Kd 1 1 1 # red"). An empty file, or one without
// data, gives no materials. Errors, each at its exact offset and line: a known key before the first newmtl,
// extra words after a value, an unknown option, a bad on/off, channel or type word -> UnexpectedToken; a
// missing name, value or path -> UnexpectedEnd; a word that isn't a number (for illum: an int) ->
// InvalidNumber.
std::expected<std::vector<ObjMaterial>, ReadError> readMtl(std::span<const std::byte> bytes);

// per name, the index of the first material with exactly that name (case-sensitive), or cInvalidIndex when
// there is none; materials from index cInvalidIndex on can't be named by an Index and are never matched
std::vector<Index> matchMaterials(std::span<const std::string> names, std::span<const ObjMaterial> materials);

}  // namespace Geom
