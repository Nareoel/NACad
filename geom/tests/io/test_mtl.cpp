#include "geom/io/Mtl.h"
#include "geom/io/Obj.h"
#include "io/MtlSamples.h"

#include <doctest/doctest.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Geom::cInvalidIndex;
using Geom::Index;
using Geom::ObjMaterial;
using Geom::ReadError;
using Geom::ReadErrorKind;
using Geom::TextureMap;
using Geom::TextureMapOptions;
using Geom::Vec3;
using MtlSamples::bytesOf;

namespace {

std::vector<ObjMaterial> sRead(std::string_view text) {
    auto materials = Geom::readMtl(bytesOf(text));
    if (!materials) {
        FAIL("readMtl failed: " << Geom::describe(materials.error()));
    }
    return std::move(*materials);
}

// the only material of `text`
ObjMaterial sReadOne(std::string_view text) {
    const auto materials = sRead(text);
    REQUIRE(materials.size() == 1);
    return materials.front();
}

// the material of "newmtl m" followed by `body`
ObjMaterial sMaterial(std::string_view body) { return sReadOne("newmtl m\n" + std::string(body)); }

ReadError sError(std::string_view text) {
    const auto materials = Geom::readMtl(bytesOf(text));
    REQUIRE_FALSE(materials.has_value());
    return materials.error();
}

ReadError sErrorAtOffset(ReadErrorKind kind, std::string_view text, std::size_t offset) {
    REQUIRE(offset <= text.size());
    const auto line = static_cast<std::size_t>(std::ranges::count(text.substr(0, offset), '\n')) + 1;
    return {kind, offset, line};
}

// the expected error at the last occurrence of `word` in `text`
ReadError sErrorAt(ReadErrorKind kind, std::string_view text, std::string_view word) {
    const std::size_t offset = text.rfind(word);
    REQUIRE(offset != std::string_view::npos);
    return sErrorAtOffset(kind, text, offset);
}

// the expected error at the end of the data of the first statement after `from`: its line break or a '#'
// (in these tests only a trailing comment)
ReadError sErrorAtEnd(ReadErrorKind kind, std::string_view text, std::size_t from = 0) {
    const std::size_t end = std::min(text.find_first_of("#\n", from), text.size());
    return sErrorAtOffset(kind, text, end);
}

void sCheckOptions(const TextureMapOptions& actual, const TextureMapOptions& expected) {
    CHECK(actual.bumpMultiplier == expected.bumpMultiplier);
    CHECK(actual.offset == expected.offset);
    CHECK(actual.scale == expected.scale);
    CHECK(actual.clamp == expected.clamp);
}

void sCheckMap(const TextureMap& actual, const TextureMap& expected) {
    CHECK(actual.path == expected.path);
    sCheckOptions(actual.options, expected.options);
}

// every field, so a failure names the one that differs
void sCheckMaterial(const ObjMaterial& actual, const ObjMaterial& expected) {
    CAPTURE(expected.name);
    CHECK(actual.name == expected.name);
    CHECK(actual.ambient == expected.ambient);
    CHECK(actual.diffuse == expected.diffuse);
    CHECK(actual.specular == expected.specular);
    CHECK(actual.emission == expected.emission);
    CHECK(actual.shininess == expected.shininess);
    CHECK(actual.opacity == expected.opacity);
    CHECK(actual.illumination == expected.illumination);
    sCheckMap(actual.ambientMap, expected.ambientMap);
    sCheckMap(actual.diffuseMap, expected.diffuseMap);
    sCheckMap(actual.specularMap, expected.specularMap);
    sCheckMap(actual.emissionMap, expected.emissionMap);
    sCheckMap(actual.shininessMap, expected.shininessMap);
    sCheckMap(actual.opacityMap, expected.opacityMap);
    sCheckMap(actual.bumpMap, expected.bumpMap);
    CHECK(actual == expected);
}

TextureMap sMap(std::string path, TextureMapOptions options = {}) { return {std::move(path), options}; }

// what every successful readMtl() guarantees: non-empty, distinct names, each found at its own index
void sCheckValid(const std::vector<ObjMaterial>& materials) {
    std::vector<std::string> names;
    for (const ObjMaterial& material : materials) {
        CHECK_FALSE(material.name.empty());
        names.push_back(material.name);
    }
    std::vector<Index> expected(materials.size());
    std::iota(expected.begin(), expected.end(), Index{0});
    CHECK(Geom::matchMaterials(names, materials) == expected);
}

// a deterministic 64-bit LCG, the same natively and in wasm
std::uint64_t sNext(std::uint64_t& state) {
    state = state * 6364136223846793005ULL + 1442695040888963407ULL;
    return state >> 33;
}

}  // namespace

// --- reading: materials and keys ---

TEST_CASE("readMtl gives no materials for empty input and for text without data") {
    for (const std::string_view text :
         {"", "\n\n", "# only a comment\n", "  \t\r\n# a\n   # b", "\xEF\xBB\xBF"}) {
        CAPTURE(text);
        CHECK(sRead(text).empty());
    }
}

TEST_CASE("readMtl gives a material without keys the defaults") {
    const ObjMaterial material = sReadOne("newmtl plain\n");
    CHECK(material.name == "plain");
    CHECK(material.ambient == Vec3(0, 0, 0));
    CHECK(material.diffuse == Vec3(1, 1, 1));
    CHECK(material.specular == Vec3(0, 0, 0));
    CHECK(material.emission == Vec3(0, 0, 0));
    CHECK(material.shininess == 0);
    CHECK(material.opacity == 1);
    CHECK(material.illumination == 0);
    for (const TextureMap* map :
         {&material.ambientMap, &material.diffuseMap, &material.specularMap, &material.emissionMap,
          &material.shininessMap, &material.opacityMap, &material.bumpMap}) {
        CHECK(map->path.empty());
        CHECK(map->options.bumpMultiplier == 1);
        CHECK(map->options.offset == Vec3(0, 0, 0));
        CHECK(map->options.scale == Vec3(1, 1, 1));
        CHECK_FALSE(map->options.clamp);
    }
    sCheckMaterial(material, ObjMaterial{.name = "plain"});
}

TEST_CASE("readMtl reads the exporter sample to exact materials") {
    const auto materials = sRead(MtlSamples::cExporterMtl);
    REQUIRE(materials.size() == 4);

    ObjMaterial body{.name = "Body"};
    body.shininess = 225;
    body.ambient = Vec3(1, 1, 1);
    body.diffuse = Vec3(0.8, 0.8, 0.8);
    body.specular = Vec3(0.5, 0.5, 0.5);
    body.emission = Vec3(0, 0, 0);
    body.opacity = 1;
    body.illumination = 2;
    body.diffuseMap = sMap("body_diffuse.jpg");
    body.specularMap = sMap("body_specular.jpg");
    body.bumpMap = sMap("detail_normal.jpg", {.bumpMultiplier = 0.5});
    sCheckMaterial(materials[0], body);

    ObjMaterial eye{.name = "Eye"};
    eye.shininess = 849.285036;
    eye.ambient = Vec3(1, 1, 1);
    eye.diffuse = Vec3(0, 0, 0);
    eye.specular = Vec3(1, 1, 1);
    eye.emission = Vec3(0.1, 0.2, 0.3);
    eye.illumination = 3;
    eye.emissionMap = sMap("eye_glow.png");
    sCheckMaterial(materials[1], eye);

    ObjMaterial fur{.name = "Fur"};
    fur.shininess = 37.254902;
    fur.diffuse = Vec3(0.64, 0.64, 0.64);
    fur.specular = Vec3(0, 0, 0);
    fur.opacity = 0;
    fur.illumination = 1;
    fur.diffuseMap = sMap("fur_colour.png");
    fur.opacityMap = sMap("fur_alpha.png");
    sCheckMaterial(materials[2], fur);

    ObjMaterial glass{.name = "Glass Pane"};
    glass.diffuse = Vec3(0.2, 0.2, 0.2);
    glass.opacity = 1 - 0.75;
    glass.illumination = 4;
    glass.ambientMap = sMap("glass ambient.png", {.offset = Vec3(0.5, 0, 0), .scale = Vec3(2, 2, 1)});
    sCheckMaterial(materials[3], glass);
}

TEST_CASE("readMtl reads the options sample: CRLF, upper case, comments, a continued map line") {
    const auto materials = sRead(MtlSamples::cOptionsMtl);
    REQUIRE(materials.size() == 2);
    ObjMaterial tiles{.name = "Tiles"};
    tiles.diffuse = Vec3(0.5, 0.25, 0.125);
    tiles.diffuseMap = sMap("textures\\tiles.png", {.clamp = true});
    tiles.bumpMap = sMap("tiles_bump.png", {.bumpMultiplier = 2});
    sCheckMaterial(materials[0], tiles);
    sCheckMaterial(materials[1], ObjMaterial{.name = "Plain"});
}

TEST_CASE("readMtl keeps materials in file order with names as written") {
    const auto materials = sRead(
        "newmtl b\nnewmtl  Two  words \t\nnewmtl a\nnewmtl A\nnewmtl x#y\nnewmtl Material #1\n"
        "newmtl Material #2\n  # comment\nnewmtl #3\n");
    std::vector<std::string> names;
    for (const ObjMaterial& material : materials) {
        names.push_back(material.name);
    }
    // names are case-sensitive and keep '#'
    CHECK(names ==
          std::vector<std::string>{"b", "Two  words", "a", "A", "x#y", "Material #1", "Material #2", "#3"});
}

TEST_CASE("readMtl reads each colour key from one number as grey or from three numbers") {
    CHECK(sMaterial("Ka 0.1 0.2 0.3\n").ambient == Vec3(0.1, 0.2, 0.3));
    CHECK(sMaterial("Kd 0.1 0.2 0.3\n").diffuse == Vec3(0.1, 0.2, 0.3));
    CHECK(sMaterial("Ks 0.1 0.2 0.3\n").specular == Vec3(0.1, 0.2, 0.3));
    CHECK(sMaterial("Ke 0.1 0.2 0.3\n").emission == Vec3(0.1, 0.2, 0.3));
    CHECK(sMaterial("Kd 0.5\n").diffuse == Vec3(0.5, 0.5, 0.5));
    CHECK(sMaterial("ka 0.25\n").ambient == Vec3(0.25, 0.25, 0.25));
    CHECK(sMaterial("KS\t+1 2e-1 .5\r\n").specular == Vec3(1, 0.2, 0.5));
    // values are kept as written, not clamped
    CHECK(sMaterial("kE -1 2 300\n").emission == Vec3(-1, 2, 300));
    // a later line replaces the earlier one
    CHECK(sMaterial("Kd 0.1\nKd 0.2 0.3 0.4\n").diffuse == Vec3(0.2, 0.3, 0.4));
}

TEST_CASE("readMtl skips spectral and xyz colours and keeps the default") {
    const ObjMaterial material =
        sMaterial("Ka spectral ambient.rfl 2\nKd XYZ 0.1 0.2 0.3\nKs Spectral\nKe xyz\n");
    CHECK(material.ambient == Vec3(0, 0, 0));
    CHECK(material.diffuse == Vec3(1, 1, 1));
    CHECK(material.specular == Vec3(0, 0, 0));
    CHECK(material.emission == Vec3(0, 0, 0));
    // an earlier value stays
    CHECK(sMaterial("Kd 0.5\nKd spectral a.rfl\n").diffuse == Vec3(0.5, 0.5, 0.5));
}

TEST_CASE("readMtl reads Ns, d, Tr and illum") {
    CHECK(sMaterial("Ns 96.078431\n").shininess == 96.078431);
    CHECK(sMaterial("d 0.25\n").opacity == 0.25);
    CHECK(sMaterial("Tr 0.25\n").opacity == 0.75);
    CHECK(sMaterial("illum 7\n").illumination == 7);
    CHECK(sMaterial("ILLUM +2\n").illumination == 2);
    CHECK(sMaterial("illum -1\n").illumination == -1);
    const ObjMaterial upper = sMaterial("NS 1\nTR 0\n");
    CHECK(upper.shininess == 1);
    CHECK(upper.opacity == 1);
    CHECK(sMaterial("D 0.5\n").opacity == 0.5);
    // "-halo" before the factor of d is dropped
    CHECK(sMaterial("d -halo 0.5\n").opacity == 0.5);
    CHECK(sMaterial("d -HALO 0\n").opacity == 0);
    // values are kept as written, not clamped
    CHECK(sMaterial("d 2\n").opacity == 2);
    CHECK(sMaterial("Tr 1.5\n").opacity == -0.5);
}

TEST_CASE("readMtl lets d win over Tr in either order") {
    CHECK(sMaterial("d 0.2\nTr 0.6\n").opacity == 0.2);
    CHECK(sMaterial("Tr 0.6\nd 0.2\n").opacity == 0.2);
    CHECK(sMaterial("d 0.2\nTr 0.6\nd 0.3\nTr 0\n").opacity == 0.3);
    // without d the later Tr wins
    CHECK(sMaterial("Tr 0.2\nTr 0.6\n").opacity == doctest::Approx(0.4).epsilon(1e-15));
    // a d in an earlier block, also a dropped one of a repeated name, doesn't count
    const auto materials = sRead("newmtl a\nd 0.5\nnewmtl b\nTr 0.25\nnewmtl a\nd 0.1\nnewmtl c\nTr 0.5\n");
    REQUIRE(materials.size() == 3);
    CHECK(materials[0].opacity == 0.5);
    CHECK(materials[1].opacity == 0.75);
    CHECK(materials[2].opacity == 0.5);
    // the Tr after d is still checked
    constexpr std::string_view cBad = "newmtl m\nd 0.5\nTr x\n";
    CHECK(sError(cBad) == sErrorAt(ReadErrorKind::InvalidNumber, cBad, "x"));
}

TEST_CASE("readMtl reads each map key into its map") {
    const ObjMaterial material = sMaterial(
        "map_Ka a.png\nmap_Kd d.png\nmap_Ks s.png\nmap_Ke e.png\nmap_Ns ns.png\nmap_d alpha.png\n"
        "map_Bump bump.png\n");
    CHECK(material.ambientMap.path == "a.png");
    CHECK(material.diffuseMap.path == "d.png");
    CHECK(material.specularMap.path == "s.png");
    CHECK(material.emissionMap.path == "e.png");
    CHECK(material.shininessMap.path == "ns.png");
    CHECK(material.opacityMap.path == "alpha.png");
    CHECK(material.bumpMap.path == "bump.png");
    for (const std::string_view key : {"map_Bump", "map_bump", "bump", "BUMP", "MAP_BUMP"}) {
        CAPTURE(key);
        CHECK(sMaterial(std::string(key) + " n.png\n").bumpMap.path == "n.png");
    }
}

TEST_CASE("readMtl replaces a map with a later line of the same key, options included") {
    const ObjMaterial material =
        sMaterial("map_Kd -clamp on -bm 3 a.png\nmap_Kd b.png\nbump x.png\nmap_bump y.png\n");
    sCheckMap(material.diffuseMap, sMap("b.png"));
    sCheckMap(material.bumpMap, sMap("y.png"));
}

TEST_CASE("readMtl keeps the path as written: spaces, backslashes and absolute paths") {
    for (const auto& [line, path] : std::vector<std::pair<std::string_view, std::string_view>>{
             {"map_Kd my wood.png", "my wood.png"},
             {"map_Kd   two  spaces\tand tab.png  \t", "two  spaces\tand tab.png"},
             {"map_Kd textures\\wood.jpg", "textures\\wood.jpg"},
             {"map_Kd C:\\Users\\Someone\\My Textures\\wood.jpg",
              "C:\\Users\\Someone\\My Textures\\wood.jpg"},
             {"map_Kd /home/someone/wood.png", "/home/someone/wood.png"},
             {"map_Kd ../shared/wood.PNG\r", "../shared/wood.PNG"},
             {"map_Kd -bm 1 x-y.png", "x-y.png"},
             {"map_Kd tex#1.png", "tex#1.png"},
             {"map_Kd my tex #2.png # not a comment", "my tex #2.png # not a comment"},
             {"map_Kd -clamp on #d.png", "#d.png"},
             {"map_Kd -o 1 # d.png", "# d.png"},
         }) {
        CAPTURE(line);
        CHECK(sMaterial(std::string(line) + "\n").diffuseMap.path == path);
    }
}

TEST_CASE("readMtl keeps -bm, -o, -s and -clamp") {
    CHECK(sMaterial("bump -bm 0.25 n.png\n").bumpMap.options.bumpMultiplier == 0.25);
    // -bm is kept on any map
    CHECK(sMaterial("map_Kd -bm 2 d.png\n").diffuseMap.options.bumpMultiplier == 2);
    CHECK(sMaterial("map_Kd -clamp on d.png\n").diffuseMap.options.clamp);
    CHECK_FALSE(sMaterial("map_Kd -clamp on -clamp off d.png\n").diffuseMap.options.clamp);
    CHECK(sMaterial("map_Kd -CLAMP ON d.png\n").diffuseMap.options.clamp);
    sCheckOptions(sMaterial("map_Kd -BM 3 -O 1 2 3 -S 4 5 6 d.png\n").diffuseMap.options,
                  {.bumpMultiplier = 3, .offset = Vec3(1, 2, 3), .scale = Vec3(4, 5, 6)});
}

TEST_CASE("readMtl takes one to three numbers after -o, -s and -t, the missing ones at their defaults") {
    const auto options = [](std::string_view line) {
        return sMaterial("map_Kd " + std::string(line) + "\n").diffuseMap;
    };
    sCheckMap(options("-o 0.5 d.png"), sMap("d.png", {.offset = Vec3(0.5, 0, 0)}));
    sCheckMap(options("-o 0.5 0.25 d.png"), sMap("d.png", {.offset = Vec3(0.5, 0.25, 0)}));
    sCheckMap(options("-o 0.5 0.25 0.125 d.png"), sMap("d.png", {.offset = Vec3(0.5, 0.25, 0.125)}));
    sCheckMap(options("-s 2 d.png"), sMap("d.png", {.scale = Vec3(2, 1, 1)}));
    sCheckMap(options("-s 2 3 d.png"), sMap("d.png", {.scale = Vec3(2, 3, 1)}));
    sCheckMap(options("-s 2 3 4 d.png"), sMap("d.png", {.scale = Vec3(2, 3, 4)}));
    // a fourth number is the start of the path
    sCheckMap(options("-s 2 3 4 5 d.png"), sMap("5 d.png", {.scale = Vec3(2, 3, 4)}));
    // an option ends the numbers
    sCheckMap(options("-o 1 -s 2 -bm 3 d.png"),
              sMap("d.png", {.bumpMultiplier = 3, .offset = Vec3(1, 0, 0), .scale = Vec3(2, 1, 1)}));
    // a later -s starts again from the defaults
    sCheckMap(options("-s 2 3 4 -s 5 d.png"), sMap("d.png", {.scale = Vec3(5, 1, 1)}));
    for (const std::string_view line : {"-t 1 d.png", "-t 1 2 d.png", "-t 1 2 3 d.png"}) {
        CAPTURE(line);
        sCheckMap(options(line), sMap("d.png"));
    }
    sCheckMap(options("-t 1 2 3 4.png"), sMap("4.png"));
    // negative numbers are values, not options
    sCheckMap(options("-o 1 -2 d.png"), sMap("d.png", {.offset = Vec3(1, -2, 0)}));
    sCheckMap(options("-o 1 -2 -3 d.png"), sMap("d.png", {.offset = Vec3(1, -2, -3)}));
    sCheckMap(options("-s -1 d.png"), sMap("d.png", {.scale = Vec3(-1, 1, 1)}));
    sCheckMap(sMaterial("map_Bump -bm -1 n.png\n").bumpMap, sMap("n.png", {.bumpMultiplier = -1}));
}

TEST_CASE("readMtl checks and drops the other options") {
    for (const std::string_view line :
         {"-blendu on",
          "-blendv off",
          "-boost 2.5",
          "-mm 0.1 0.9",
          "-texres 1024",
          "-cc on",
          "-imfchan r",
          "-imfchan g",
          "-imfchan b",
          "-imfchan m",
          "-imfchan l",
          "-imfchan Z",
          "-type sphere",
          "-type cube_top",
          "-type cube_bottom",
          "-type cube_front",
          "-type cube_back",
          "-type cube_left",
          "-type CUBE_RIGHT",
          "-BlendU OFF -BOOST 1 -MM 0 1 -T 1 2 3 -TEXRES 8 -IMFCHAN M -TYPE Sphere -CC Off"}) {
        CAPTURE(line);
        sCheckMap(sMaterial("map_Kd " + std::string(line) + " d.png\n").diffuseMap, sMap("d.png"));
    }
}

TEST_CASE("readMtl skips keys it doesn't read, also before the first newmtl") {
    const auto materials = sRead(
        "Ni 1.5\nPr 0.5\nwhatever 1 2 3\n"
        "newmtl a\nNi x\ndisp -bm 1 h.png\ndecal d.png\nrefl -type sphere r.png\nPr 0.5\nPm 1\nPs 1\nPc 1\n"
        "Pcr 1\naniso 1\nanisor 0\nmap_Pr r.png\nmap_Pm m.png\nmap_Ps s.png\nnorm -bad n.png\nmap_RMA x\n"
        "Kdx 1\nmap_Kdx -unknown\nnewmtlx b\nTf 1 1 1\nsharpness 60\n");
    REQUIRE(materials.size() == 1);
    sCheckMaterial(materials[0], ObjMaterial{.name = "a"});
}

TEST_CASE("readMtl keeps the first material of a repeated name and still checks the later block") {
    const auto materials =
        sRead("newmtl a\nKd 0.5\nnewmtl a\nKd 0.1\nmap_Kd x.png\nnewmtl b\nKs 1\nnewmtl a\n");
    REQUIRE(materials.size() == 2);
    ObjMaterial a{.name = "a"};
    a.diffuse = Vec3(0.5, 0.5, 0.5);
    sCheckMaterial(materials[0], a);
    ObjMaterial b{.name = "b"};
    b.specular = Vec3(1, 1, 1);
    sCheckMaterial(materials[1], b);
    // keys after the repeated name don't reach the next material
    const auto next = sRead("newmtl a\nnewmtl a\nKd 0\nnewmtl b\n");
    REQUIRE(next.size() == 2);
    CHECK(next[1].diffuse == Vec3(1, 1, 1));

    constexpr std::string_view cBadRepeat = "newmtl a\nnewmtl b\nnewmtl a\nKd 1 x 1\n";
    CHECK(sError(cBadRepeat) == sErrorAt(ReadErrorKind::InvalidNumber, cBadRepeat, "x"));
}

TEST_CASE("readMtl reads continued lines and comments") {
    ObjMaterial expected{.name = "joined name"};
    expected.diffuse = Vec3(0.1, 0.2, 0.3);
    expected.bumpMap = sMap("n.png", {.bumpMultiplier = 0.5});
    sCheckMaterial(sReadOne("# start \\\nnewmtl joined\\\nname\nKd 0.1 \\\n\t0.2 \\\n 0.3 # c\n"
                            "  # indented\nbump -bm \\\n 0.5 \\\n n.png\n"),
                   expected);
}

TEST_CASE("readMtl ends number data at a word starting with '#'") {
    const ObjMaterial material = sMaterial(
        "Kd 1 1 1 # red\nKa 0.5 #grey\nKs 0.25 \\\n# joined comment\nNs 10 # c\nd 0.5 # c\nTr 0 # c\n"
        "illum 2 #c\nmap_Kd -bm 2 # a.png\nmap_Ks -o 1 2 # s.png\n");
    CHECK(material.diffuse == Vec3(1, 1, 1));
    CHECK(material.ambient == Vec3(0.5, 0.5, 0.5));
    CHECK(material.specular == Vec3(0.25, 0.25, 0.25));
    CHECK(material.shininess == 10);
    CHECK(material.opacity == 0.5);
    CHECK(material.illumination == 2);
    sCheckMap(material.diffuseMap, sMap("# a.png", {.bumpMultiplier = 2}));
    sCheckMap(material.specularMap, sMap("# s.png", {.offset = Vec3(1, 2, 0)}));
    // a value cut short by the comment fails at its '#', also on a continued line
    for (const std::string_view body : {"Kd 1 1 # 1", "Ns # 1", "illum \\\n # 2", "map_Kd -bm # 2 a.png",
                                        "map_Kd -mm 1 #2 a.png", "d -halo # 0.5"}) {
        CAPTURE(body);
        const std::string text = "newmtl m\n" + std::string(body) + "\n";
        CHECK(sError(text) == sErrorAt(ReadErrorKind::UnexpectedEnd, text, "#"));
    }
    // a '#' inside a word is part of it
    constexpr std::string_view cGlued = "newmtl m\nKd 1 1 1#red\n";
    CHECK(sError(cGlued) == sErrorAt(ReadErrorKind::InvalidNumber, cGlued, "1#red"));
}

TEST_CASE("readMtl skips a UTF-8 BOM at the start of the text") {
    CHECK(sReadOne("\xEF\xBB\xBFnewmtl a\nKd 0.5\n").diffuse == Vec3(0.5, 0.5, 0.5));
    // the error offset counts the BOM's three bytes
    CHECK(sError("\xEF\xBB\xBFKd 1\n") == ReadError{ReadErrorKind::UnexpectedToken, 3, 1});
    // a BOM later is data: the key becomes an unknown word
    CHECK(sReadOne("newmtl a\n\xEF\xBB\xBFKd 0\n").diffuse == Vec3(1, 1, 1));
}

// --- reading: errors ---

TEST_CASE("readMtl reports a known key before the first newmtl at the key") {
    for (const std::string_view key : {"Kd 1", "ns 1", "d 1", "Tr 0", "illum 2", "map_Kd a.png", "bump b.png",
                                       "Ka spectral a.rfl", "Ke"}) {
        CAPTURE(key);
        const std::string text = "# header\n\nNi 1\n  " + std::string(key) + "\nnewmtl a\n";
        CHECK(sError(text) == sErrorAt(ReadErrorKind::UnexpectedToken, text, key));
    }
}

TEST_CASE("readMtl reports newmtl without a name at the end of the statement") {
    for (const std::string_view text : {"newmtl\n", "newmtl   \r\n", "NEWMTL", "newmtl a\nnewmtl\t\n"}) {
        CAPTURE(text);
        const std::size_t from = text.rfind("ewmtl");
        CHECK(sError(text) == sErrorAtEnd(ReadErrorKind::UnexpectedEnd, text, from));
    }
}

TEST_CASE("readMtl reports words that aren't numbers") {
    for (const auto& [body, word] : std::vector<std::pair<std::string_view, std::string_view>>{
             {"Kd 1 abc 1", "abc"},
             {"Kd abc", "abc"},
             {"Ka 1 1 1,0", "1,0"},
             {"Ks 1e400", "1e400"},
             {"Ns x", "x"},
             {"d 1,5", "1,5"},
             {"d -halo -halo", "-halo"},
             {"Tr none", "none"},
             {"map_Kd -bm x.png", "x.png"},
             {"map_Kd -boost high d.png", "high"},
             {"map_Kd -texres big d.png", "big"},
             {"map_Kd -mm 0 gain d.png", "gain"},
             {"map_Kd -o x d.png", "x"},
             {"map_Kd -s -t 1 d.png", "-t"},
         }) {
        CAPTURE(body);
        const std::string text = "newmtl m\n" + std::string(body) + "\n";
        CHECK(sError(text) == sErrorAt(ReadErrorKind::InvalidNumber, text, word));
    }
    // a '#' inside a word is part of it
    constexpr std::string_view cHash = "newmtl m\nKd 0 1.#QNAN 0\n";
    CHECK(sError(cHash) == sErrorAt(ReadErrorKind::InvalidNumber, cHash, "1.#QNAN"));
}

TEST_CASE("readMtl reports illum values that aren't an int") {
    for (const std::string_view value :
         {"2.5", "x", "1e2", "0x2", "+-1", "2147483648", "-2147483649", "2,"}) {
        CAPTURE(value);
        const std::string text = "newmtl m\nillum " + std::string(value) + "\n";
        CHECK(sError(text) == sErrorAt(ReadErrorKind::InvalidNumber, text, value));
    }
    CHECK(sMaterial("illum 2147483647\n").illumination == 2147483647);
    CHECK(sMaterial("illum -2147483648\n").illumination == -2147483647 - 1);
}

TEST_CASE("readMtl reports a missing value at the end of the statement") {
    for (const std::string_view body : {"Kd",
                                        "Kd 1 2",
                                        "Ka 1 2 # b",
                                        "Ns",
                                        "d",
                                        "d -halo",
                                        "Tr  \t",
                                        "illum",
                                        "map_Kd",
                                        "map_Kd   ",
                                        "map_Kd -bm",
                                        "map_Kd -bm 1",
                                        "map_Kd -clamp",
                                        "map_Kd -mm 1",
                                        "map_Kd -o",
                                        "map_Kd -o 1 2",
                                        "map_Kd -s 1 2 3",
                                        "map_Kd -t 1",
                                        "map_Kd -imfchan",
                                        "map_Kd -type",
                                        "map_Kd -boost",
                                        "map_Kd -texres",
                                        "map_Kd -blendu",
                                        "map_Kd -clamp # on d.png"}) {
        CAPTURE(body);
        const std::string text = "newmtl m\n" + std::string(body) + "\nKd 1\n";
        CHECK(sError(text) == sErrorAtEnd(ReadErrorKind::UnexpectedEnd, text, 9));
    }
    // also at the end of the text
    constexpr std::string_view cLast = "newmtl m\nKd 1 2";
    CHECK(sError(cLast) == sErrorAtOffset(ReadErrorKind::UnexpectedEnd, cLast, cLast.size()));
}

TEST_CASE("readMtl reports extra words after a value") {
    for (const auto& [body, word] : std::vector<std::pair<std::string_view, std::string_view>>{
             {"Kd 1 2 3 4", "4"},
             {"Kd 1 2 3 x", "x"},
             {"Ns 1 2", "2"},
             {"d 1 x", "x"},
             {"d -halo 1 2", "2"},
             {"Tr 0 0", "0"},
             {"illum 2 3", "3"},
         }) {
        CAPTURE(body);
        const std::string text = "newmtl m\n" + std::string(body) + "\n";
        CHECK(sError(text) == sErrorAt(ReadErrorKind::UnexpectedToken, text, word));
    }
}

TEST_CASE("readMtl reports an unknown option, and a path that starts with '-', at the word") {
    for (const auto& [body, word] : std::vector<std::pair<std::string_view, std::string_view>>{
             {"map_Kd -foo d.png", "-foo"},
             {"map_Kd -halo 1 d.png", "-halo"},
             {"map_Kd -bm 1 -x d.png", "-x"},
             {"map_Kd -file.png", "-file.png"},
             {"bump -", "-"},
         }) {
        CAPTURE(body);
        const std::string text = "newmtl m\n" + std::string(body) + "\n";
        CHECK(sError(text) == sErrorAt(ReadErrorKind::UnexpectedToken, text, word));
    }
}

TEST_CASE("readMtl reports a bad on/off, channel or projection word") {
    for (const auto& [body, word] : std::vector<std::pair<std::string_view, std::string_view>>{
             {"map_Kd -clamp yes d.png", "yes"},
             {"map_Kd -blendu 1 d.png", "1"},
             {"map_Kd -cc onn d.png", "onn"},
             {"map_Kd -imfchan q d.png", "q"},
             {"map_Kd -imfchan rg d.png", "rg"},
             {"map_Kd -type cylinder d.png", "cylinder"},
             {"map_Kd -type cube d.png", "cube"},
         }) {
        CAPTURE(body);
        const std::string text = "newmtl m\n" + std::string(body) + "\n";
        CHECK(sError(text) == sErrorAt(ReadErrorKind::UnexpectedToken, text, word));
    }
}

TEST_CASE("readMtl reports errors on continued lines at the exact line and offset") {
    constexpr std::string_view cText = "newmtl m\nKd 0.1 \\\n  0.2 \\\n\t x\n";
    CHECK(sError(cText) == ReadError{ReadErrorKind::InvalidNumber, cText.rfind('x'), 4});
    constexpr std::string_view cOption = "newmtl m\nmap_Kd -bm 1 \\\n -clamp maybe \\\n d.png\n";
    CHECK(sError(cOption) == ReadError{ReadErrorKind::UnexpectedToken, cOption.find("maybe"), 3});
    constexpr std::string_view cShort = "newmtl m\nmap_Kd -o 1 \\\n 2\n";
    CHECK(sError(cShort) == ReadError{ReadErrorKind::UnexpectedEnd, cShort.size() - 1, 3});
}

// --- robustness ---

TEST_CASE("readMtl gives an error or valid materials for every prefix of the samples") {
    for (const std::string_view sample : MtlSamples::cAll) {
        for (std::size_t size = 0; size <= sample.size(); ++size) {
            CAPTURE(size);
            const auto materials = Geom::readMtl(bytesOf(sample.substr(0, size)));
            if (materials) {
                sCheckValid(*materials);
            }
        }
    }
}

TEST_CASE("readMtl never crashes on mutated samples and gives an error or valid materials") {
    constexpr std::string_view cAlphabet = "0123456789.-+ \t\r\n#\\KadsNmpbonfwlx_";
    std::uint64_t state = 11;
    std::size_t succeeded = 0;
    for (std::size_t round = 0; round < 3000; ++round) {
        std::string text(MtlSamples::cAll[round % MtlSamples::cAll.size()]);
        const auto changes = 1 + sNext(state) % 4;
        for (std::uint64_t change = 0; change < changes; ++change) {
            const auto at = static_cast<std::size_t>(sNext(state) % text.size());
            const auto pick = sNext(state);
            const char character = pick % 4 == 0
                                       ? static_cast<char>(pick >> 8)
                                       : cAlphabet[static_cast<std::size_t>(pick >> 8) % cAlphabet.size()];
            // replace, insert or delete a byte
            switch ((pick >> 2) % 3) {
                case 0:
                    text[at] = character;
                    break;
                case 1:
                    text.insert(text.begin() + static_cast<std::ptrdiff_t>(at), character);
                    break;
                default:
                    if (text.size() > 1) {
                        text.erase(at, 1);
                    }
                    break;
            }
        }
        const auto materials = Geom::readMtl(bytesOf(text));
        if (materials) {
            ++succeeded;
            sCheckValid(*materials);
        }
    }
    // both outcomes happen
    CHECK(succeeded > 0);
    CHECK(succeeded < 3000);
}

// --- matching ---

TEST_CASE("matchMaterials gives the index of each name, cInvalidIndex when missing") {
    std::vector<ObjMaterial> materials{ObjMaterial{.name = "Body"}, ObjMaterial{.name = "Eye"},
                                       ObjMaterial{.name = "Fur"}};
    const std::vector<std::string> names{"Fur", "Missing", "Body", "body", "Eye", "", "Fur "};
    CHECK(Geom::matchMaterials(names, materials) ==
          std::vector<Index>{2, cInvalidIndex, 0, cInvalidIndex, 1, cInvalidIndex, cInvalidIndex});
}

TEST_CASE("matchMaterials picks the first of several materials with one name") {
    std::vector<ObjMaterial> materials{ObjMaterial{.name = "a"}, ObjMaterial{.name = "b"},
                                       ObjMaterial{.name = "a"}, ObjMaterial{.name = "b"}};
    const std::vector<std::string> names{"b", "a", "b"};
    CHECK(Geom::matchMaterials(names, materials) == std::vector<Index>{1, 0, 1});
}

TEST_CASE("matchMaterials handles empty inputs") {
    const std::vector<ObjMaterial> materials{ObjMaterial{.name = "a"}};
    const std::vector<std::string> names{"a", "b"};
    CHECK(Geom::matchMaterials({}, materials).empty());
    CHECK(Geom::matchMaterials(names, {}) == std::vector<Index>{cInvalidIndex, cInvalidIndex});
    CHECK(Geom::matchMaterials({}, {}).empty());
}

// --- OBJ and MTL together ---

TEST_CASE("readObj, readMtl and matchMaterials give each triangle its material") {
    constexpr std::string_view cObj = R"(mtllib model.mtl
o model
v 0 0 0
v 1 0 0
v 1 1 0
v 0 1 0
vt 0 0
vt 1 0
vt 1 1
vt 0 1
vn 0 0 1
f 1/1/1 2/2/1 3/3/1
usemtl Fur
s 1
f 1/1/1 2/2/1 3/3/1 4/4/1
usemtl Missing
f 1/1/1 3/3/1 4/4/1
usemtl Body
f 4/4/1 3/3/1 2/2/1
usemtl Fur
f 2/2/1 3/3/1 4/4/1
)";
    const auto obj = Geom::readObj(bytesOf(cObj));
    REQUIRE(obj.has_value());
    CHECK(obj->materialLibraries == std::vector<std::string>{"model.mtl"});
    const auto materials = sRead(MtlSamples::cExporterMtl);
    const std::vector<Index> materialOfName = Geom::matchMaterials(obj->materialNames, materials);
    CHECK(obj->materialNames == std::vector<std::string>{"Fur", "Missing", "Body"});
    CHECK(materialOfName == std::vector<Index>{2, cInvalidIndex, 0});

    // per triangle: the material index, or cInvalidIndex before any usemtl and for an unknown name
    std::vector<Index> triangleMaterials;
    for (const Index name : obj->faceMaterials) {
        triangleMaterials.push_back(name == cInvalidIndex ? cInvalidIndex : materialOfName[name]);
    }
    CHECK(triangleMaterials == std::vector<Index>{cInvalidIndex, 2, 2, cInvalidIndex, 0, 2});
    CHECK(materials[triangleMaterials[1]].diffuseMap.path == "fur_colour.png");
    CHECK(materials[triangleMaterials[4]].bumpMap.options.bumpMultiplier == 0.5);
}
