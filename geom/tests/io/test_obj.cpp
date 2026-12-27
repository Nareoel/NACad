#include "geom/io/Obj.h"
#include "geom/io/TextScanner.h"
#include "geom/mesh/MeshBuild.h"
#include "geom/mesh/MeshTopology.h"
#include "geom/repair/Repair.h"
#include "io/ObjSamples.h"
#include "TestMeshes.h"

#include <doctest/doctest.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Geom::cInvalidIndex;
using Geom::Index;
using Geom::ObjData;
using Geom::ReadError;
using Geom::ReadErrorKind;
using Geom::Vec2;
using Geom::Vec3;
using ObjSamples::bytesOf;
using ObjSamples::textOf;

namespace {

using Corners = std::vector<std::array<Index, 3>>;
constexpr Index cNone = cInvalidIndex;

ObjData sRead(std::string_view text) {
    auto data = Geom::readObj(bytesOf(text));
    if (!data) {
        FAIL("readObj failed: " << Geom::describe(data.error()));
    }
    return std::move(*data);
}

ReadError sError(std::string_view text) {
    const auto data = Geom::readObj(bytesOf(text));
    REQUIRE_FALSE(data.has_value());
    return data.error();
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

template <class Vector>
bool sBitsEqual(const std::vector<Vector>& a, const std::vector<Vector>& b) {
    return std::ranges::equal(a, b, [](const Vector& x, const Vector& y) {
        for (Eigen::Index i = 0; i < x.size(); ++i) {
            if (std::bit_cast<std::uint64_t>(x[i]) != std::bit_cast<std::uint64_t>(y[i])) {
                return false;
            }
        }
        return true;
    });
}

// every field, the doubles bit for bit
void sCheckIdentical(const ObjData& actual, const ObjData& expected) {
    CHECK(sBitsEqual(actual.mesh.positions, expected.mesh.positions));
    CHECK(sBitsEqual(actual.texCoords, expected.texCoords));
    CHECK(sBitsEqual(actual.normals, expected.normals));
    CHECK(actual.mesh.triangles == expected.mesh.triangles);
    CHECK(actual.cornerTexCoords == expected.cornerTexCoords);
    CHECK(actual.cornerNormals == expected.cornerNormals);
    CHECK(actual.faceMaterials == expected.faceMaterials);
    CHECK(actual.materialNames == expected.materialNames);
    CHECK(actual.materialLibraries == expected.materialLibraries);
}

bool sCornersValid(const Corners& corners, std::size_t faceCount, std::size_t entryCount) {
    return corners.size() == faceCount && std::ranges::all_of(corners, [entryCount](const auto& face) {
               return std::ranges::all_of(face,
                                          [entryCount](Index i) { return i == cNone || i < entryCount; });
           });
}

// what every successful readObj() guarantees
void sCheckValid(const ObjData& data) {
    const std::size_t faceCount = data.mesh.triangles.size();
    CHECK(Geom::hasValidIndices(data.mesh));
    CHECK(sCornersValid(data.cornerTexCoords, faceCount, data.texCoords.size()));
    CHECK(sCornersValid(data.cornerNormals, faceCount, data.normals.size()));
    CHECK(data.faceMaterials.size() == faceCount);
    CHECK(std::ranges::all_of(data.faceMaterials,
                              [&](Index m) { return m == cNone || m < data.materialNames.size(); }));
}

// writeObj() must succeed and readObj() must give `data` back bit for bit; also the bytes round-trip
void sCheckRoundTrip(const ObjData& data) {
    const auto bytes = Geom::writeObj(data);
    REQUIRE(bytes.has_value());
    const auto back = Geom::readObj(*bytes);
    REQUIRE(back.has_value());
    sCheckIdentical(*back, data);
    CHECK(Geom::writeObj(*back) == bytes);
}

// an ObjData without attributes for `mesh`: what readObj() gives for writeObj(mesh)
ObjData sPlain(const Geom::IndexedMesh& mesh) {
    ObjData data;
    data.mesh = mesh;
    data.cornerTexCoords.assign(mesh.triangles.size(), {cNone, cNone, cNone});
    data.cornerNormals.assign(mesh.triangles.size(), {cNone, cNone, cNone});
    data.faceMaterials.assign(mesh.triangles.size(), cNone);
    return data;
}

// a small textured ObjData with awkward doubles, two materials and every corner form
ObjData sTexturedSample() {
    ObjData data;
    data.mesh.positions = {Vec3(0.1, 1.0 / 3.0, -0.0), Vec3(1e-310, 1e300, 2.5), Vec3(0, 0, 1)};
    data.mesh.triangles = {{0, 1, 2}, {2, 1, 0}, {0, 2, 1}};
    data.texCoords = {Vec2(0, 0), Vec2(0.5, -2.0 / 3.0)};
    data.normals = {Vec3(0, 0, 1.0000001)};
    data.cornerTexCoords = {{0, 1, 0}, {cNone, cNone, cNone}, {0, cNone, cNone}};
    data.cornerNormals = {{cNone, cNone, cNone}, {0, 0, 0}, {0, cNone, 0}};
    data.faceMaterials = {0, 1, 0};
    data.materialNames = {"Fur", "Two words"};
    data.materialLibraries = {"a.mtl"};
    return data;
}

// a deterministic 64-bit LCG, the same natively and in wasm
std::uint64_t sNext(std::uint64_t& state) {
    state = state * 6364136223846793005ULL + 1442695040888963407ULL;
    return state >> 33;
}

}  // namespace

// --- reading: directives ---

TEST_CASE("readObj gives an empty ObjData for empty input and for text without data") {
    for (const std::string_view text :
         {"", "\n\n", "  \r\n\t", "# only a comment\n# another", "o name\ns 1\n"}) {
        CAPTURE(text);
        const ObjData data = sRead(text);
        CHECK(data == ObjData{});
    }
}

TEST_CASE("readObj reads v with 3 numbers and checks and drops a weight or a colour") {
    const ObjData data =
        sRead("v 1 2 3\nv -1.5 +2e-3 .25 1.0\nv 4 5 6 0.5 0.25 0.125\nv 7 8 9 1 0.5 0.25 0.125\n");
    CHECK(data.mesh.positions ==
          std::vector<Vec3>{Vec3(1, 2, 3), Vec3(-1.5, 2e-3, 0.25), Vec3(4, 5, 6), Vec3(7, 8, 9)});
    CHECK(data.mesh.triangles.empty());
    CHECK(data.texCoords.empty());
    CHECK(data.normals.empty());
}

TEST_CASE("readObj reads vt with 1 to 3 numbers as (u, v), v = 0 when missing") {
    const ObjData data = sRead("vt 0.5\nvt 0.25 0.75\nvt 1 2 3\nvt -1.5 4\n");
    CHECK(data.texCoords == std::vector<Vec2>{Vec2(0.5, 0), Vec2(0.25, 0.75), Vec2(1, 2), Vec2(-1.5, 4)});
}

TEST_CASE("readObj reads vn as written, without normalizing") {
    const ObjData data = sRead("vn 0 0 2\nvn 0.6 0.8 0\nvn 0 0 0\n");
    CHECK(data.normals == std::vector<Vec3>{Vec3(0, 0, 2), Vec3(0.6, 0.8, 0), Vec3(0, 0, 0)});
}

TEST_CASE("readObj keeps NaN, infinite, unused and duplicate entries as they are") {
    const ObjData data = sRead("v nan inf -inf\nv 1 1 1\nv 1 1 1\nv 0 0 0\nvt 0 0\nvt 0 0\nf 2 3 4\n");
    REQUIRE(data.mesh.positions.size() == 4);
    CHECK(std::isnan(data.mesh.positions[0].x()));
    CHECK(data.mesh.positions[0].y() == std::numeric_limits<double>::infinity());
    CHECK(data.mesh.positions[0].z() == -std::numeric_limits<double>::infinity());
    CHECK(data.mesh.positions[1] == data.mesh.positions[2]);
    CHECK(data.texCoords.size() == 2);
    CHECK(data.mesh.triangles == std::vector<Geom::Triangle>{{1, 2, 3}});
}

TEST_CASE("readObj reads every corner form into the corner arrays") {
    const ObjData data = sRead(R"(v 0 0 0
v 1 0 0
v 0 1 0
vt 0 0
vt 1 0
vt 0 1
vn 0 0 1
vn 0 0 -1
f 1 2 3
f 1/1 2/2 3/3
f 1//2 2//1 3//2
f 1/3/1 2/2/2 3/1/1
)");
    CHECK(data.mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 2}, {0, 1, 2}, {0, 1, 2}, {0, 1, 2}});
    CHECK(data.cornerTexCoords ==
          Corners{{cNone, cNone, cNone}, {0, 1, 2}, {cNone, cNone, cNone}, {2, 1, 0}});
    CHECK(data.cornerNormals == Corners{{cNone, cNone, cNone}, {cNone, cNone, cNone}, {1, 0, 1}, {0, 1, 0}});
    CHECK(data.faceMaterials == std::vector<Index>(4, cNone));
}

TEST_CASE("readObj fills the corner arrays with cInvalidIndex when the file has no vt or vn") {
    const ObjData data = sRead("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    CHECK(data.cornerTexCoords == Corners{{cNone, cNone, cNone}});
    CHECK(data.cornerNormals == Corners{{cNone, cNone, cNone}});
    CHECK(data.faceMaterials == std::vector<Index>{cNone});
}

TEST_CASE("readObj reads mixed forms, upper case, CRLF, tabs and a continued face line") {
    const ObjData data = sRead(ObjSamples::cMixedForms);
    CHECK(data.mesh.positions ==
          std::vector<Vec3>{Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(1, 1, 0), Vec3(0, 1, 0)});
    CHECK(data.texCoords == std::vector<Vec2>{Vec2(0.5, 0), Vec2(0.25, 0.75)});
    CHECK(data.normals == std::vector<Vec3>{Vec3(0, 0, 1)});
    // the quad 1 2/1 3//1 4/2/1 and the triangle
    CHECK(data.mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 2}, {0, 2, 3}, {0, 1, 2}});
    CHECK(data.cornerTexCoords == Corners{{cNone, 0, cNone}, {cNone, cNone, 1}, {1, 0, 0}});
    CHECK(data.cornerNormals == Corners{{cNone, cNone, 0}, {cNone, 0, 0}, {0, 0, 0}});
    CHECK(data.faceMaterials == std::vector<Index>{cNone, cNone, 0});
    CHECK(data.materialNames == std::vector<std::string>{"plain"});
}

TEST_CASE("readObj resolves negative indices against the entries read so far") {
    const ObjData quad = sRead(ObjSamples::cRelativeQuad);
    CHECK(quad.mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 2}, {0, 2, 3}});

    const ObjData data = sRead(R"(v 0 0 0
v 1 0 0
vt 0 0
vn 0 0 1
v 0 1 0
vt 1 1
f -3/-2/-1 -2/-1/-1 -1/-2/-1
vn 1 0 0
v 5 5 5
f -1//-1 -4//-2 1//2
)");
    CHECK(data.mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 2}, {3, 0, 0}});
    CHECK(data.cornerTexCoords == Corners{{0, 1, 0}, {cNone, cNone, cNone}});
    CHECK(data.cornerNormals == Corners{{0, 0, 0}, {1, 0, 1}});
}

TEST_CASE("readObj accepts positive indices that refer to entries defined later") {
    const ObjData data = sRead(ObjSamples::cForwardReferences);
    CHECK(data.mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 2}});
    CHECK(data.cornerTexCoords == Corners{{0, 1, 2}});
    CHECK(data.cornerNormals == Corners{{0, 0, 0}});
    CHECK(data.mesh.positions.size() == 3);
}

TEST_CASE("readObj accepts one leading plus on an index") {
    const ObjData data = sRead("v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nf +1/+1 +2/1 3/+1\n");
    CHECK(data.mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 2}});
    CHECK(data.cornerTexCoords == Corners{{0, 0, 0}});
}

TEST_CASE("readObj splits polygons into a fan from the first corner, carrying every corner's data") {
    const ObjData data = sRead(R"(v 0 0 0
v 1 0 0
v 2 1 0
v 1 2 0
v 0 1 0
vt 0 0
vt 1 0
vt 1 1
vt 0 1
vt 0.5 0.5
vn 0 0 1
vn 0 0 2
usemtl m
f 1/1/1 2/2/2 3/3/1 4/4/2
f 1/5 2/4 3/3 4/2 5/1
)");
    CHECK(data.mesh.triangles ==
          std::vector<Geom::Triangle>{{0, 1, 2}, {0, 2, 3}, {0, 1, 2}, {0, 2, 3}, {0, 3, 4}});
    CHECK(data.cornerTexCoords == Corners{{0, 1, 2}, {0, 2, 3}, {4, 3, 2}, {4, 2, 1}, {4, 1, 0}});
    CHECK(data.cornerNormals ==
          Corners{{0, 1, 0}, {0, 0, 1}, {cNone, cNone, cNone}, {cNone, cNone, cNone}, {cNone, cNone, cNone}});
    CHECK(data.faceMaterials == std::vector<Index>(5, 0));
}

TEST_CASE("readObj splits a large polygon into n - 2 triangles") {
    constexpr Index cCorners = 1000;
    std::string text;
    for (Index i = 0; i < cCorners; ++i) {
        text += "v " + std::to_string(i) + " 0 0\n";
    }
    text += "f";
    for (Index i = 1; i <= cCorners; ++i) {
        text += " " + std::to_string(i);
    }
    text += "\n";
    const ObjData data = sRead(text);
    REQUIRE(data.mesh.triangles.size() == cCorners - 2);
    for (Index k = 0; k < cCorners - 2; ++k) {
        CHECK(data.mesh.triangles[k] == Geom::Triangle{0, k + 1, k + 2});
    }
}

TEST_CASE("readObj keeps repeated corners in the fan") {
    const ObjData data = sRead("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 2 3\nf 1 1 1\n");
    CHECK(data.mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 1}, {0, 1, 2}, {0, 0, 0}});
}

TEST_CASE("readObj numbers materials by their first usemtl and keeps names with inner spaces") {
    const ObjData data = sRead(R"(v 0 0 0
v 1 0 0
v 0 1 0
f 1 2 3
usemtl red
f 1 2 3
usemtl   Blue  Steel
f 1 2 3
usemtl red
f 1 2 3 # comment
usemtl Blue  Steel
usemtl unused
usemtl red
f 1 2 3
)");
    CHECK(data.materialNames == std::vector<std::string>{"red", "Blue  Steel", "unused"});
    CHECK(data.faceMaterials == std::vector<Index>{cNone, 0, 1, 0, 0});
    // trailing spaces and tabs aren't part of the name
    CHECK(sRead("usemtl  a  b \t\r\n").materialNames == std::vector<std::string>{"a  b"});
}

TEST_CASE("readObj stores each mtllib line as one name, as written") {
    const ObjData data =
        sRead("mtllib first.mtl\nMTLLIB  my materials.mtl  \nmtllib first.mtl\nmtllib a#b.mtl\n");
    CHECK(data.materialLibraries ==
          std::vector<std::string>{"first.mtl", "my materials.mtl", "first.mtl", "a#b.mtl"});
}

TEST_CASE("readObj keeps '#' in names and ends number data at a word starting with '#'") {
    const ObjData data = sRead(R"(# header \
v 0 0 0 # first
v 1 0 0 #second
v 0 1 0
vt 0.5 1 # uv
vn 0 0 1 #up
mtllib a#b.mtl # not a comment
usemtl Material #1
f 1/1/1 2/1/1 3/1/1 #x
usemtl Material #2
f 1 2 3 # c
  # indented comment
usemtl #3
f 1 \
  2 3 # joined
usemtl Material #1
f 1 2 3
)");
    CHECK(data.mesh.positions == std::vector<Vec3>{Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(0, 1, 0)});
    CHECK(data.texCoords == std::vector<Vec2>{Vec2(0.5, 1)});
    CHECK(data.normals == std::vector<Vec3>{Vec3(0, 0, 1)});
    CHECK(data.mesh.triangles.size() == 4);
    CHECK(data.materialNames == std::vector<std::string>{"Material #1", "Material #2", "#3"});
    CHECK(data.faceMaterials == std::vector<Index>{0, 1, 2, 0});
    CHECK(data.materialLibraries == std::vector<std::string>{"a#b.mtl # not a comment"});
}

TEST_CASE("readObj skips every directive it doesn't read, whatever follows") {
    const ObjData data = sRead(R"(o object one
g group a b
s 1
s off
l 1 2 3
p 1
vp 0.5 0.5
cstype bezier
curv 0 1 1 2
surf 0 1 0 1 1 2 3 4
vv 1 2
unknown_directive x y z
#v 9 9 9
v 0 0 0
v 1 0 0
v 0 1 0
f 1 2 3
)");
    CHECK(data.mesh.positions.size() == 3);
    CHECK(data.mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 2}});
}

TEST_CASE("readObj reads the textured box sample to exact arrays") {
    const ObjData data = sRead(ObjSamples::cTexturedBox);
    CHECK(data.mesh.positions.size() == 8);
    CHECK(data.mesh.positions[6] == Vec3(1, 1, 1));
    CHECK(data.texCoords == std::vector<Vec2>{Vec2(0, 0), Vec2(1, 0), Vec2(1, 1), Vec2(0, 1)});
    CHECK(data.normals.size() == 6);
    CHECK(data.normals[5] == Vec3(-1, 0, 0));
    CHECK(data.mesh.triangles == std::vector<Geom::Triangle>{{0, 3, 2},
                                                             {0, 2, 1},
                                                             {4, 5, 6},
                                                             {4, 6, 7},
                                                             {0, 1, 5},
                                                             {0, 5, 4},
                                                             {3, 7, 6},
                                                             {3, 6, 2},
                                                             {1, 2, 6},
                                                             {1, 6, 5},
                                                             {0, 4, 7},
                                                             {0, 7, 3}});
    Corners texCoords;
    Corners normals;
    for (Index side = 0; side < 6; ++side) {
        texCoords.push_back({0, 1, 2});
        texCoords.push_back({0, 2, 3});
        normals.push_back({side, side, side});
        normals.push_back({side, side, side});
    }
    CHECK(data.cornerTexCoords == texCoords);
    CHECK(data.cornerNormals == normals);
    CHECK(data.faceMaterials == std::vector<Index>{0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1});
    CHECK(data.materialNames == std::vector<std::string>{"Side A", "Side B"});
    CHECK(data.materialLibraries == std::vector<std::string>{"box materials.mtl"});
}

// --- reading: errors ---

TEST_CASE("readObj reports a missing number at the end of the statement") {
    for (const std::string_view text : {"v 1 2\n", "v\n", "vn 1 2 # no z\n", "vt\r\n", "v 1 2"}) {
        CAPTURE(text);
        // the end of the statement: its line break or comment
        const std::size_t end = std::min(text.find_first_of("#\n"), text.size());
        CHECK(sError(text) == sErrorAtOffset(ReadErrorKind::UnexpectedEnd, text, end));
    }
}

TEST_CASE("readObj reports words that aren't numbers") {
    constexpr std::string_view cText = "v 0 0 0\nv 1 x 0\n";
    CHECK(sError(cText) == sErrorAt(ReadErrorKind::InvalidNumber, cText, "x"));
    constexpr std::string_view cWeight = "v 0 0 0 1,0\n";
    CHECK(sError(cWeight) == sErrorAt(ReadErrorKind::InvalidNumber, cWeight, "1,0"));
    constexpr std::string_view cColour = "v 0 0 0 1 0.5 red\n";
    CHECK(sError(cColour) == sErrorAt(ReadErrorKind::InvalidNumber, cColour, "red"));
    constexpr std::string_view cTexCoord = "\n\nvt 0.5 1e400\n";
    CHECK(sError(cTexCoord) == sErrorAt(ReadErrorKind::InvalidNumber, cTexCoord, "1e400"));
    constexpr std::string_view cTexCoordW = "vt 0.5 1 w\n";
    CHECK(sError(cTexCoordW) == sErrorAt(ReadErrorKind::InvalidNumber, cTexCoordW, "w"));
    constexpr std::string_view cNormal = "vn 0 1,5 0\n";
    CHECK(sError(cNormal) == sErrorAt(ReadErrorKind::InvalidNumber, cNormal, "1,5"));
    // a '#' inside a word is part of it
    constexpr std::string_view cHash = "vn 0 1.#QNAN 0\n";
    CHECK(sError(cHash) == sErrorAt(ReadErrorKind::InvalidNumber, cHash, "1.#QNAN"));
    constexpr std::string_view cGlued = "v 1 2 3#note\n";
    CHECK(sError(cGlued) == sErrorAt(ReadErrorKind::InvalidNumber, cGlued, "3#note"));
    constexpr std::string_view cGluedIndex = "v 0 0 0\nf 1 1 1#x\n";
    CHECK(sError(cGluedIndex) == sErrorAt(ReadErrorKind::InvalidIndex, cGluedIndex, "1#x"));
}

TEST_CASE("readObj reports data cut short by a trailing comment at its '#'") {
    for (const std::string_view text :
         {"v 1 2 #3\n", "v 0 0 0\nf 1 1 # 1\n", "vt # 1\n", "v 0 0 0\nf 1 \\\n 1 # c\n",
          "\xEF\xBB\xBFv 1 2 # c", "# a\n  # b\nvn 0 \\\n# 1 2\n"}) {
        CAPTURE(text);
        CHECK(sError(text) == sErrorAt(ReadErrorKind::UnexpectedEnd, text, "#"));
    }
}

TEST_CASE("readObj reports extra words after vt and vn") {
    constexpr std::string_view cTexCoord = "vt 0 1 0 1\n";
    CHECK(sError(cTexCoord) == sErrorAtOffset(ReadErrorKind::UnexpectedToken, cTexCoord, 9));
    constexpr std::string_view cNormal = "vt 0 0\nvn 0 0 1 extra\n";
    CHECK(sError(cNormal) == sErrorAt(ReadErrorKind::UnexpectedToken, cNormal, "extra"));
    constexpr std::string_view cNormalNumber = "vn 0 0 1 0\n";
    CHECK(sError(cNormalNumber) == sErrorAtOffset(ReadErrorKind::UnexpectedToken, cNormalNumber, 9));
}

TEST_CASE("readObj still checks the content of the directives it reads") {
    // a misspelt directive is skipped, a short known one fails
    CHECK(sRead("vv 1 2\n").mesh.positions.empty());
    CHECK(sError("v 1 2\n").kind == ReadErrorKind::UnexpectedEnd);
    CHECK(sError("F 1 2\n").kind == ReadErrorKind::UnexpectedEnd);
    CHECK(sError("VN 1\n").kind == ReadErrorKind::UnexpectedEnd);
}

TEST_CASE("readObj reports a face with fewer than three corners at its end") {
    constexpr std::string_view cTwo = "v 0 0 0\nv 1 0 0\nf 1 2  \n";
    CHECK(sError(cTwo) == sErrorAtOffset(ReadErrorKind::UnexpectedEnd, cTwo, cTwo.size() - 1));
    constexpr std::string_view cNoCorner = "v 0 0 0\nf\n";
    CHECK(sError(cNoCorner) == sErrorAtOffset(ReadErrorKind::UnexpectedEnd, cNoCorner, cNoCorner.size() - 1));
}

TEST_CASE("readObj reports malformed corners at the corner") {
    for (const std::string_view corner :
         {"1/", "1/1/", "/1", "1//", "1/1/1/1", "//1", "1///1", "/", "1/ 2"}) {
        CAPTURE(corner);
        const std::string text = "v 0 0 0\nvt 0 0\nvn 0 0 1\nf " + std::string(corner) + " 1 1\n";
        CHECK(sError(text) == sErrorAtOffset(ReadErrorKind::InvalidIndex, text, text.find("f ") + 2));
    }
}

TEST_CASE("readObj reports an index that isn't a non-zero 64-bit integer at the number") {
    for (const std::string_view number :
         {"0", "-0", "+0", "1.5", "x", "1e2", "+-1", "-+1", "++1", "0x1", "9223372036854775808",
          "-9223372036854775809", "99999999999999999999"}) {
        for (const std::string_view form : {"{}", "1/{}", "1//{}", "1/{}/1", "1/1/{}"}) {
            std::string corner(form);
            corner.replace(corner.find("{}"), 2, number);
            CAPTURE(corner);
            const std::string text = "v 0 0 0\nvt 0 0\nvn 0 0 1\nf 1 1 " + corner + "\n";
            const std::size_t at = text.rfind(number);
            CHECK(sError(text) == sErrorAtOffset(ReadErrorKind::InvalidIndex, text, at));
        }
    }
}

TEST_CASE("readObj reports a negative index before the first entry on its line") {
    for (const std::string_view corner :
         {"-3", "1/-2", "1//-2", "1/1/-2", "-9223372036854775807", "-9223372036854775808"}) {
        CAPTURE(corner);
        const std::string text = "v 0 0 0\nv 1 0 0\nvt 0 0\nvn 0 0 1\nf 1 2 " + std::string(corner) + "\n";
        const std::size_t at = text.rfind('-');
        CHECK(sError(text) == sErrorAtOffset(ReadErrorKind::IndexOutOfRange, text, at));
    }
    // counted at the line: the entries after it don't help
    constexpr std::string_view cBefore = "v 0 0 0\nf -1 -1 -2\nv 1 0 0\n";
    CHECK(sError(cBefore) == sErrorAt(ReadErrorKind::IndexOutOfRange, cBefore, "-2"));
}

TEST_CASE("readObj reports a positive index beyond the last entry after reading the whole file") {
    constexpr std::string_view cPosition = "f 1 2 4\nf 1 2 5\nv 0 0 0\nv 1 0 0\nv 0 1 0\n";
    CHECK(sError(cPosition) == sErrorAtOffset(ReadErrorKind::IndexOutOfRange, cPosition, 6));
    constexpr std::string_view cTexCoord = "v 0 0 0\nf 1/1 1/2 1/1\nvt 0 0\n";
    CHECK(sError(cTexCoord) == sErrorAt(ReadErrorKind::IndexOutOfRange, cTexCoord, "2"));
    constexpr std::string_view cNormal = "v 0 0 0\nvn 0 0 1\nf 1//1 1//1 1//2\n";
    CHECK(sError(cNormal) == sErrorAt(ReadErrorKind::IndexOutOfRange, cNormal, "2"));
    // an error found while reading comes first, even when it is later in the file
    constexpr std::string_view cLater = "v 0 0 0\nf 1 1 9\nv 1 x 0\n";
    CHECK(sError(cLater) == sErrorAt(ReadErrorKind::InvalidNumber, cLater, "x"));
}

TEST_CASE("readObj reports an index beyond the 32-bit Index range at once") {
    // 4294967296 - 1 = cInvalidIndex: never a valid index, whatever the count
    for (const std::string_view number : {"4294967296", "4294967297", "9223372036854775807"}) {
        CAPTURE(number);
        const std::string text = "v 0 0 0\nf 1 1 " + std::string(number) + "\nv x\n";
        CHECK(sError(text) == sErrorAt(ReadErrorKind::IndexOutOfRange, text, number));
    }
    // the largest index that fits is only checked at the end
    constexpr std::string_view cLargest = "v 0 0 0\nf 1 1 4294967295\n";
    CHECK(sError(cLargest) == sErrorAt(ReadErrorKind::IndexOutOfRange, cLargest, "4294967295"));
}

TEST_CASE("readObj reports usemtl and mtllib without a name") {
    for (const std::string_view text :
         {"usemtl\n", "usemtl   \n", "usemtl \t\r\n", "mtllib\n", "mtllib \t"}) {
        CAPTURE(text);
        const std::size_t end = std::min(text.find('\n'), text.size());
        CHECK(sError(text) == sErrorAtOffset(ReadErrorKind::UnexpectedEnd, text, end));
    }
}

TEST_CASE("readObj keeps a backslash before the one that continues a usemtl or mtllib line") {
    // the last backslash still continues the line, the one before it stays in the name
    const ObjData atEnd = sRead("usemtl a\\\\\n\nmtllib b\\\\");
    CHECK(atEnd.materialNames == std::vector<std::string>{"a\\"});
    CHECK(atEnd.materialLibraries == std::vector<std::string>{"b\\"});
    // before data the continuation joins that data into the name
    const ObjData joined = sRead("usemtl a\\\\\nv 0 0 0\nmtllib b\\\\\nv 1 1 1\n");
    CHECK(joined.materialNames == std::vector<std::string>{"a\\ v 0 0 0"});
    CHECK(joined.materialLibraries == std::vector<std::string>{"b\\ v 1 1 1"});
    CHECK(joined.mesh.positions.empty());
    // such names can't be written back
    CHECK_FALSE(Geom::writeObj(atEnd).has_value());
}

TEST_CASE("readObj locates forward references in a long continued face line") {
    constexpr std::size_t cCorners = 5000;
    for (const std::size_t bad : {std::size_t{0}, cCorners / 2, cCorners - 1}) {
        CAPTURE(bad);
        std::string text = "f";
        std::size_t badOffset = 0;
        for (std::size_t corner = 0; corner < cCorners; ++corner) {
            text += " \\\n";
            if (corner == bad) {
                badOffset = text.size();
            }
            text += corner == bad ? "2" : "1";
        }
        text += "\nv 0 0 0\n";
        // line 1 holds only "f", corner k is on line k + 2
        CHECK(sError(text) == ReadError{ReadErrorKind::IndexOutOfRange, badOffset, bad + 2});
        text.replace(badOffset, 1, "1");
        CHECK(sRead(text).mesh.triangles.size() == cCorners - 2);
    }
}

TEST_CASE("readObj reports errors on continued lines at the exact line and offset") {
    constexpr std::string_view cText = "v 0 0 0\nv 1 \\\n  0 \\\n\t x\nv 0 1 0\n";
    CHECK(sError(cText) == ReadError{ReadErrorKind::InvalidNumber, cText.rfind('x'), 4});
    constexpr std::string_view cShort = "v 0 0 0\nf 1 \\\n 1\n";
    CHECK(sError(cShort) == ReadError{ReadErrorKind::UnexpectedEnd, cShort.size() - 1, 3});
}

TEST_CASE("readObj skips a UTF-8 BOM at the start of the text") {
    const ObjData library = sRead("\xEF\xBB\xBFmtllib lib.mtl\nv 0 0 0\n");
    CHECK(library.materialLibraries == std::vector<std::string>{"lib.mtl"});
    CHECK(library.mesh.positions.size() == 1);

    const ObjData triangle = sRead("\xEF\xBB\xBFv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\nf -3 -2 -1\n");
    CHECK(triangle.mesh.positions == std::vector<Vec3>{Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(0, 1, 0)});
    CHECK(triangle.mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 2}, {0, 1, 2}});

    CHECK(sRead("\xEF\xBB\xBF") == ObjData{});
    // the error offset counts the BOM's three bytes
    constexpr std::string_view cError = "\xEF\xBB\xBFv 1 x 3\n";
    CHECK(sError(cError) == ReadError{ReadErrorKind::InvalidNumber, 7, 1});
}

TEST_CASE("readObj treats a BOM after the start, or part of one, as data") {
    // the directive becomes an unknown word, so the line is skipped
    CHECK(sRead("v 0 0 0\n\xEF\xBB\xBFv 1 1 1\n").mesh.positions.size() == 1);
    CHECK(sRead("\xEF\xBBv 0 0 0\n").mesh.positions.empty());
    CHECK(sRead("\xEF\xBB\xBF\xEF\xBB\xBFv 0 0 0\n").mesh.positions.empty());
}

// --- writing ---

TEST_CASE("writeObj writes the exact text: header, mtllib, entries, usemtl runs and short corner forms") {
    const auto bytes = Geom::writeObj(sTexturedSample());
    REQUIRE(bytes.has_value());
    CHECK(textOf(*bytes) ==
          "# NACad\n"
          "mtllib a.mtl\n"
          "v 0.1 0.3333333333333333 -0\n"
          "v 1e-310 1e+300 2.5\n"
          "v 0 0 1\n"
          "vt 0 0\n"
          "vt 0.5 -0.6666666666666666\n"
          "vn 0 0 1.0000001\n"
          "usemtl Fur\n"
          "f 1/1 2/2 3/1\n"
          "usemtl Two words\n"
          "f 3//1 2//1 1//1\n"
          "usemtl Fur\n"
          "f 1/1/1 3 2//1\n");
}

TEST_CASE("writeObj of an IndexedMesh writes only v and f lines") {
    const Geom::IndexedMesh mesh{{Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(0, 1, 0), Vec3(-0.5, 2, 1e21)},
                                 {{0, 1, 2}, {2, 1, 3}}};
    const auto bytes = Geom::writeObj(mesh);
    REQUIRE(bytes.has_value());
    CHECK(textOf(*bytes) == "# NACad\nv 0 0 0\nv 1 0 0\nv 0 1 0\nv -0.5 2 1e+21\nf 1 2 3\nf 3 2 4\n");
    CHECK(textOf(*Geom::writeObj(Geom::IndexedMesh{})) == "# NACad\n");
    CHECK(textOf(*Geom::writeObj(ObjData{})) == "# NACad\n");
}

TEST_CASE("readObj gives back what writeObj wrote, bit for bit") {
    sCheckRoundTrip(sTexturedSample());
    sCheckRoundTrip(ObjData{});
    sCheckRoundTrip(sRead(ObjSamples::cTexturedBox));
    sCheckRoundTrip(sRead(ObjSamples::cMixedForms));
    for (const auto& mesh : {TestMeshes::unitTetrahedron(), TestMeshes::regularTetrahedron(),
                             TestMeshes::unitCubeFan(), TestMeshes::flatSheet()}) {
        sCheckRoundTrip(sPlain(mesh));
        const auto bytes = Geom::writeObj(mesh);
        REQUIRE(bytes.has_value());
        CHECK(*bytes == *Geom::writeObj(sPlain(mesh)));
        const ObjData back = sRead(textOf(*bytes));
        CHECK(sBitsEqual(back.mesh.positions, mesh.positions));
        CHECK(back.mesh.triangles == mesh.triangles);
    }
}

TEST_CASE("readObj gives back awkward doubles bit for bit") {
    std::uint64_t state = 2024;
    ObjData data;
    const double cMin = std::numeric_limits<double>::min();
    const double cMax = std::numeric_limits<double>::max();
    const double cDenormMin = std::numeric_limits<double>::denorm_min();
    data.mesh.positions = {
        Vec3(-0.0, 1e-310, cDenormMin),
        Vec3(cMin, cMax, -cMax),
        Vec3(0.1, 0.2, 0.3),
        Vec3(1.0 / 3.0, 2.0 / 3.0, 1e21),
        Vec3(1e300, -1e-300, 123456789.123456789),
        Vec3(std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), 5)};
    for (int i = 0; i < 200; ++i) {
        // random bit patterns, NaNs left out
        Vec3 position;
        for (int axis = 0; axis < 3; ++axis) {
            const std::uint64_t high = sNext(state) << 33;
            const std::uint64_t low = sNext(state) << 2;
            const double value = std::bit_cast<double>(high ^ low ^ (sNext(state) & 3));
            position[axis] = std::isnan(value) ? 0.5 : value;
        }
        data.mesh.positions.push_back(position);
    }
    data.texCoords = {Vec2(-0.0, 0.1), Vec2(cDenormMin, 1.0 / 7.0)};
    data.normals = {Vec3(0.1, -0.0, 1e-310)};
    data.mesh.triangles = {{0, 1, 2}};
    data.cornerTexCoords = {{0, 1, cNone}};
    data.cornerNormals = {{cNone, 0, 0}};
    data.faceMaterials = {cNone};
    sCheckRoundTrip(data);
}

TEST_CASE("writeObj writes NaN as nan, which reads back as a NaN") {
    ObjData data = sPlain(Geom::IndexedMesh{{Vec3(std::nan(""), 0, -std::nan(""))}, {}});
    data.texCoords = {Vec2(std::nan(""), 1)};
    const auto bytes = Geom::writeObj(data);
    REQUIRE(bytes.has_value());
    const std::string text = textOf(*bytes);
    CHECK(text.find("v nan 0 ") != std::string::npos);
    CHECK(text.find("vt nan 1\n") != std::string::npos);
    const ObjData back = sRead(text);
    REQUIRE(back.mesh.positions.size() == 1);
    CHECK(std::isnan(back.mesh.positions[0].x()));
    CHECK(back.mesh.positions[0].y() == 0.0);
    // the sign of a NaN isn't checked: to_chars may write -nan, which parseScalar reads as a NaN too
    CHECK(std::isnan(back.mesh.positions[0].z()));
    CHECK(std::isnan(back.texCoords[0].x()));
}

TEST_CASE("writeObj writes names with '#', which read back the same") {
    ObjData data = sPlain(TestMeshes::unitTetrahedron());
    data.materialNames = {"Material #1", "#2", "a # b"};
    data.faceMaterials = {0, 1, 0, 2};
    data.materialLibraries = {"a#b.mtl", "#lib.mtl"};
    const auto bytes = Geom::writeObj(data);
    REQUIRE(bytes.has_value());
    const std::string text = textOf(*bytes);
    CHECK(text.find("\nusemtl Material #1\n") != std::string::npos);
    CHECK(text.find("\nmtllib #lib.mtl\n") != std::string::npos);
    sCheckRoundTrip(data);
}

TEST_CASE("writeObj keeps the order of material names no face uses, or uses later") {
    ObjData data = sPlain(TestMeshes::unitTetrahedron());
    data.materialNames = {"zero", "one", "two", "three", "four"};
    data.faceMaterials = {cNone, 3, 1, 3};
    const auto bytes = Geom::writeObj(data);
    REQUIRE(bytes.has_value());
    const std::string text = textOf(*bytes);
    const std::size_t faces = text.find("\nf ");
    REQUIRE(faces != std::string::npos);
    CHECK(text.substr(faces + 1) ==
          "f 1 3 2\n"
          "usemtl zero\nusemtl one\nusemtl two\nusemtl three\n"
          "f 1 2 4\n"
          "usemtl one\n"
          "f 1 4 3\n"
          "usemtl three\n"
          "f 2 3 4\n"
          "usemtl four\n");
    sCheckRoundTrip(data);
}

TEST_CASE("writeObj refuses data it couldn't read back the same") {
    const ObjData good = sTexturedSample();
    REQUIRE(Geom::writeObj(good).has_value());
    auto refused = [&](auto change) {
        ObjData data = good;
        change(data);
        return !Geom::writeObj(data).has_value();
    };
    CHECK(refused([](ObjData& d) { d.mesh.triangles[0][1] = 3; }));
    CHECK(refused([](ObjData& d) { d.cornerTexCoords[1][2] = 2; }));
    CHECK(refused([](ObjData& d) { d.cornerNormals[0][0] = 1; }));
    CHECK(refused([](ObjData& d) { d.cornerTexCoords.pop_back(); }));
    CHECK(refused([](ObjData& d) { d.cornerNormals.emplace_back(); }));
    CHECK(refused([](ObjData& d) { d.faceMaterials.pop_back(); }));
    CHECK(refused([](ObjData& d) { d.faceMaterials[2] = 2; }));
    // a face without a material after one with a material
    CHECK(refused([](ObjData& d) { d.faceMaterials[1] = cNone; }));
    CHECK(refused([](ObjData& d) { d.materialNames[1] = "Fur"; }));
    for (const std::string_view name : {"", " lead", "trail ", "trail\t", "two\nlines", "end\\"}) {
        CAPTURE(name);
        CHECK(refused([&](ObjData& d) { d.materialNames[1] = std::string(name); }));
        CHECK(refused([&](ObjData& d) { d.materialLibraries.emplace_back(name); }));
    }
    // inner spaces, tabs, backslashes and '#' are fine
    CHECK_FALSE(refused([](ObjData& d) { d.materialNames[1] = "a \t b\\c"; }));
    CHECK_FALSE(refused([](ObjData& d) { d.materialNames[1] = "#1"; }));
    // faces without a material at the start are fine
    CHECK_FALSE(refused([](ObjData& d) { d.faceMaterials[0] = cNone; }));
    CHECK_FALSE(refused([](ObjData& d) { d.faceMaterials = {cNone, cNone, cNone}; }));

    CHECK_FALSE(Geom::writeObj(Geom::IndexedMesh{{Vec3(0, 0, 0)}, {{0, 0, 1}}}).has_value());
}

// --- robustness ---

TEST_CASE("readObj gives an error or valid indices for every prefix of the samples") {
    for (const std::string_view sample : ObjSamples::cAll) {
        for (std::size_t size = 0; size <= sample.size(); ++size) {
            CAPTURE(size);
            const auto data = Geom::readObj(bytesOf(sample.substr(0, size)));
            if (data) {
                sCheckValid(*data);
            }
        }
    }
}

TEST_CASE("readObj never crashes on mutated samples and gives an error or valid indices") {
    constexpr std::string_view cAlphabet = "0123456789/-+. \t\r\n#\\vtnfeusmlx";
    std::uint64_t state = 9;
    std::size_t succeeded = 0;
    for (std::size_t round = 0; round < 3000; ++round) {
        std::string text(ObjSamples::cAll[round % ObjSamples::cAll.size()]);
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
        const auto data = Geom::readObj(bytesOf(text));
        if (data) {
            ++succeeded;
            sCheckValid(*data);
        }
    }
    // both outcomes happen
    CHECK(succeeded > 0);
    CHECK(succeeded < 3000);
}

// --- pipeline ---

namespace {

// repairs and builds the box in `text`, checks that faceMap and faceFlipped carry each corner's (position,
// UV) pair, and returns how many faces repair() flipped
std::size_t sCheckBoxPipeline(std::string_view text) {
    const ObjData data = sRead(text);
    auto repaired = Geom::Repair::repair(data.mesh);
    REQUIRE(repaired.has_value());
    const Geom::IndexedMesh& output = repaired->mesh;
    REQUIRE(output.triangles.size() == 12);
    std::size_t flipped = 0;
    // output corner k comes from input corner k, with corners 1 and 2 swapped in a flipped face
    for (std::size_t face = 0; face < output.triangles.size(); ++face) {
        const Index input = repaired->faceMap[face];
        auto triangle = data.mesh.triangles[input];
        auto texCoords = data.cornerTexCoords[input];
        if (repaired->faceFlipped[face] != 0) {
            ++flipped;
            std::swap(triangle[1], triangle[2]);
            std::swap(texCoords[1], texCoords[2]);
        }
        for (std::size_t k = 0; k < 3; ++k) {
            CHECK(output.triangles[face][k] == repaired->vertexMap[triangle[k]]);
            const Vec3& position = output.positions[output.triangles[face][k]];
            // the carried pair is one of the input face's (position, UV) pairs
            const auto& inputTriangle = data.mesh.triangles[input];
            const auto& inputTexCoords = data.cornerTexCoords[input];
            bool found = false;
            for (std::size_t j = 0; j < 3; ++j) {
                found = found || (data.mesh.positions[inputTriangle[j]] == position &&
                                  data.texCoords[inputTexCoords[j]] == data.texCoords[texCoords[k]]);
            }
            CHECK(found);
            CHECK(position == data.mesh.positions[triangle[k]]);
        }
    }
    const auto built = Geom::buildMesh(std::move(repaired->mesh));
    REQUIRE(built.has_value());
    CHECK(built->mesh.vertexCount() == 8);
    CHECK(built->mesh.faceCount() == 12);
    CHECK(Geom::boundaryLoopCount(built->mesh) == 0);
    CHECK(Geom::eulerCharacteristic(built->mesh) == 2);
    CHECK(Geom::componentCount(built->mesh) == 1);
    return flipped;
}

// the box with the corners of every face line, or only of the line `only`, in reverse order
std::string sReversedFaces(std::string_view text, std::string_view only = {}) {
    std::string result;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t end = text.find('\n', start);
        std::string_view line = text.substr(start, end - start);
        start = end + 1;
        if (line.starts_with("f ") && (only.empty() || line == only)) {
            std::vector<std::string_view> corners;
            Geom::LineWords words(line.substr(2));
            for (auto word = words.next(); !word.empty(); word = words.next()) {
                corners.push_back(word);
            }
            result += "f";
            for (auto corner = corners.rbegin(); corner != corners.rend(); ++corner) {
                result += " " + std::string(*corner);
            }
        } else {
            result += line;
        }
        result += "\n";
    }
    return result;
}

}  // namespace

TEST_CASE("the textured box goes through repair and buildMesh into a closed box, with its UVs carried") {
    CHECK(sCheckBoxPipeline(ObjSamples::cTexturedBox) == 0);
}

TEST_CASE("repair's faceFlipped carries the UVs of a box with one inward quad") {
    const std::string text = sReversedFaces(ObjSamples::cTexturedBox, "f 4/1/4 8/2/4 7/3/4 3/4/4");
    REQUIRE(text != ObjSamples::cTexturedBox);
    CHECK(sCheckBoxPipeline(text) == 2);
}

TEST_CASE("repair's faceFlipped carries the UVs of an inside-out box") {
    CHECK(sCheckBoxPipeline(sReversedFaces(ObjSamples::cTexturedBox)) == 12);
}
