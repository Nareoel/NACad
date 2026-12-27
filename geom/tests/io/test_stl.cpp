#include "geom/io/Stl.h"
#include "geom/mesh/MeshBuild.h"
#include "geom/mesh/MeshTopology.h"
#include "geom/repair/FaceCleanup.h"
#include "geom/repair/Repair.h"
#include "geom/repair/Weld.h"
#include "io/StlSamples.h"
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

using Geom::ReadErrorKind;
using Geom::StlFormat;
using Geom::Vec3;
using StlSamples::bytesOf;

namespace {

using Bytes = std::vector<std::byte>;

Geom::IndexedMesh sRead(std::span<const std::byte> bytes) {
    auto mesh = Geom::readStl(bytes);
    if (!mesh) {
        FAIL("readStl failed: " << Geom::describe(mesh.error()));
    }
    return std::move(*mesh);
}

Geom::IndexedMesh sRead(std::string_view text) { return sRead(bytesOf(text)); }

Geom::ReadError sError(std::span<const std::byte> bytes) {
    const auto mesh = Geom::readStl(bytes);
    REQUIRE_FALSE(mesh.has_value());
    return mesh.error();
}

Geom::ReadError sError(std::string_view text) { return sError(bytesOf(text)); }

// the expected error at the last occurrence of `word` in `text`
Geom::ReadError sErrorAt(ReadErrorKind kind, std::string_view text, std::string_view word) {
    const std::size_t offset = text.rfind(word);
    REQUIRE(offset != std::string_view::npos);
    const auto line = static_cast<std::size_t>(std::ranges::count(text.substr(0, offset), '\n')) + 1;
    return {kind, offset, line};
}

Geom::IndexedMesh sUnitTriangleMesh() { return {{Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(0, 1, 0)}, {{0, 1, 2}}}; }

// face f's corners as positions 3 f, 3 f + 1, 3 f + 2: what readStl() gives back for a written mesh
Geom::IndexedMesh sSoupOf(const Geom::IndexedMesh& mesh) {
    Geom::IndexedMesh soup;
    for (const auto& triangle : mesh.triangles) {
        const auto first = static_cast<Geom::Index>(soup.positions.size());
        for (const Geom::Index vertex : triangle) {
            soup.positions.push_back(mesh.positions[vertex]);
        }
        soup.triangles.push_back({first, first + 1, first + 2});
    }
    return soup;
}

void sCheckSame(const Geom::IndexedMesh& actual, const Geom::IndexedMesh& expected) {
    CHECK(actual.positions == expected.positions);
    CHECK(actual.triangles == expected.triangles);
}

Geom::IndexedMesh sScaled(Geom::IndexedMesh mesh, double scale, const Vec3& offset) {
    for (auto& position : mesh.positions) {
        position = position * scale + offset;
    }
    return mesh;
}

// meshes whose coordinates are exact in float32
std::vector<Geom::IndexedMesh> sFloatExactMeshes() {
    return {TestMeshes::unitTetrahedron(),
            TestMeshes::regularTetrahedron(),
            TestMeshes::unitCubeFan(),
            TestMeshes::flatSheet(),
            sScaled(TestMeshes::unitCubeSymmetric(), -1.25, Vec3(0.5, -3, 1024)),
            Geom::IndexedMesh{}};
}

// a deterministic double in [-10, 10) from a 64-bit LCG (the same natively and in wasm), rarely float-exact
double sPseudoRandom(std::uint64_t& state) {
    state = state * 6364136223846793005ULL + 1442695040888963407ULL;
    return static_cast<double>(state >> 11) * 0x1.0p-53 * 20.0 - 10.0;
}

// `faceCount` faces over 2 faceCount random positions; a corner index repeats now and then, giving a
// degenerate face with a zero normal
Geom::IndexedMesh sPseudoRandomMesh(std::uint64_t& state, Geom::Index faceCount) {
    Geom::IndexedMesh mesh;
    for (Geom::Index vertex = 0; vertex < 2 * faceCount; ++vertex) {
        const double x = sPseudoRandom(state);
        const double y = sPseudoRandom(state);
        const double z = sPseudoRandom(state);
        mesh.positions.emplace_back(x, y, z);
    }
    for (Geom::Index face = 0; face < faceCount; ++face) {
        Geom::Triangle triangle{};
        for (auto& corner : triangle) {
            corner = static_cast<Geom::Index>((state >> 33) % (2 * faceCount));
            sPseudoRandom(state);
        }
        mesh.triangles.push_back(triangle);
    }
    return mesh;
}

std::vector<StlSamples::Face> sCubeFaces() {
    std::vector<StlSamples::Face> faces;
    const auto cube = TestMeshes::unitCubeFan();
    for (const auto& triangle : cube.triangles) {
        StlSamples::Face face;
        for (int k = 0; k < 3; ++k) {
            const Vec3& p = cube.positions[triangle[k]];
            face.corners[k] = {static_cast<float>(p.x()), static_cast<float>(p.y()),
                               static_cast<float>(p.z())};
        }
        faces.push_back(face);
    }
    return faces;
}

}  // namespace

// --- detection ---

TEST_CASE("detectStlFormat: an exact binary size wins over a solid header") {
    CHECK(Geom::detectStlFormat(StlSamples::oneTriangle()) == StlFormat::Binary);
    CHECK(Geom::detectStlFormat(StlSamples::oneTriangleSolidHeader()) == StlFormat::Binary);
    CHECK(Geom::detectStlFormat(StlSamples::binaryStl("solid", {})) == StlFormat::Binary);
    // a wrong size with a solid header is taken for text
    CHECK(Geom::detectStlFormat(StlSamples::binaryStl("solid x", {StlSamples::unitTriangle()}, 2)) ==
          StlFormat::Ascii);
}

TEST_CASE("detectStlFormat: text starting with solid in any case after whitespace is ASCII") {
    CHECK(Geom::detectStlFormat(bytesOf(StlSamples::cAsciiTriangle)) == StlFormat::Ascii);
    CHECK(Geom::detectStlFormat(bytesOf("solid")) == StlFormat::Ascii);
    CHECK(Geom::detectStlFormat(bytesOf(" \r\n\tSOLID x")) == StlFormat::Ascii);
    CHECK(Geom::detectStlFormat(bytesOf("SoLiD")) == StlFormat::Ascii);
    // the prefix decides, the reader then rejects the word
    CHECK(Geom::detectStlFormat(bytesOf("solidify")) == StlFormat::Ascii);
}

TEST_CASE("detectStlFormat: anything else is binary") {
    CHECK(Geom::detectStlFormat({}) == StlFormat::Binary);
    CHECK(Geom::detectStlFormat(bytesOf("soli")) == StlFormat::Binary);
    CHECK(Geom::detectStlFormat(bytesOf("   ")) == StlFormat::Binary);
    CHECK(Geom::detectStlFormat(bytesOf("x solid")) == StlFormat::Binary);
    CHECK(Geom::detectStlFormat(StlSamples::binaryStl("header", {StlSamples::unitTriangle()}, 3)) ==
          StlFormat::Binary);
    CHECK(Geom::detectStlFormat(Bytes(100)) == StlFormat::Binary);
}

TEST_CASE("detectStlFormat computes 84 + 50 n without overflow for the largest count") {
    auto bytes = StlSamples::binaryStl("solid", {}, 0xFFFFFFFFU);
    CHECK(Geom::detectStlFormat(bytes) == StlFormat::Ascii);
    bytes[0] = std::byte{'x'};
    CHECK(Geom::detectStlFormat(bytes) == StlFormat::Binary);
    CHECK(sError(bytes) == Geom::ReadError{ReadErrorKind::Truncated, 84});
}

// --- binary reading ---

TEST_CASE("readStl reads the hand-written one-triangle binary file") {
    sCheckSame(sRead(StlSamples::oneTriangle()), sUnitTriangleMesh());
    sCheckSame(sRead(StlSamples::oneTriangleSolidHeader()), sUnitTriangleMesh());
}

TEST_CASE("readStl returns a binary file as a soup in file order, skipping normals and attributes") {
    StlSamples::Face first{{9, 9, 9}, {{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}}}, 0x8001};
    StlSamples::Face second{{0, 0, 0}, {{{-1.5F, 0.25F, 1e-3F}, {1, 2, 3}, {4, 5, 6}}}, 0xFFFF};
    const auto mesh = sRead(StlSamples::binaryStl("two faces", {first, second}));
    const std::vector<Vec3> positions{Vec3(1, 2, 3), Vec3(4, 5, 6),
                                      Vec3(7, 8, 9), Vec3(-1.5, 0.25, static_cast<double>(1e-3F)),
                                      Vec3(1, 2, 3), Vec3(4, 5, 6)};
    const std::vector<Geom::Triangle> triangles{{0, 1, 2}, {3, 4, 5}};
    sCheckSame(mesh, {positions, triangles});
}

TEST_CASE("readStl keeps NaN and infinite binary coordinates") {
    constexpr float cNan = std::numeric_limits<float>::quiet_NaN();
    constexpr float cInf = std::numeric_limits<float>::infinity();
    const StlSamples::Face face{{cNan, cNan, cNan}, {{{cNan, 0, 0}, {cInf, -cInf, 0}, {0, 1, 0}}}};
    const auto mesh = sRead(StlSamples::binaryStl("nan", {face}));
    REQUIRE(mesh.positions.size() == 3);
    CHECK(std::isnan(mesh.positions[0].x()));
    CHECK(mesh.positions[1].x() == std::numeric_limits<double>::infinity());
    CHECK(mesh.positions[1].y() == -std::numeric_limits<double>::infinity());
    CHECK(mesh.positions[2] == Vec3(0, 1, 0));
}

TEST_CASE("readStl reads a binary file without faces as an empty mesh") {
    for (const auto header : {"empty", "solid empty"}) {
        CAPTURE(header);
        const auto mesh = sRead(StlSamples::binaryStl(header, {}));
        CHECK(mesh.positions.empty());
        CHECK(mesh.triangles.empty());
    }
}

TEST_CASE("readStl rejects empty input") { CHECK(sError(Bytes{}) == Geom::ReadError{ReadErrorKind::Empty}); }

TEST_CASE("readStl reports binary data shorter than its header as truncated at its size") {
    CHECK(sError(Bytes(10)) == Geom::ReadError{ReadErrorKind::Truncated, 10});
    CHECK(sError(Bytes(83)) == Geom::ReadError{ReadErrorKind::Truncated, 83});
    const auto face = StlSamples::unitTriangle();
    // three faces declared, two given
    CHECK(sError(StlSamples::binaryStl("short", {face, face}, 3)) ==
          Geom::ReadError{ReadErrorKind::Truncated, 184});
    CHECK(sError(StlSamples::binaryStl("short", {}, 1)) == Geom::ReadError{ReadErrorKind::Truncated, 84});
}

TEST_CASE("readStl reports binary data longer than its header at the expected end") {
    const auto face = StlSamples::unitTriangle();
    CHECK(sError(StlSamples::binaryStl("long", {face, face}, 1)) ==
          Geom::ReadError{ReadErrorKind::TrailingData, 134});
    CHECK(sError(StlSamples::binaryStl("long", {face}, 1, 1)) ==
          Geom::ReadError{ReadErrorKind::TrailingData, 134});
    // some buggy exporters write a zero count followed by faces
    CHECK(sError(StlSamples::binaryStl("zero", {face}, 0)) ==
          Geom::ReadError{ReadErrorKind::TrailingData, 84});
}

TEST_CASE("readStl never crashes on a prefix of a binary file") {
    const auto bytes =
        StlSamples::binaryStl("prefix", {StlSamples::unitTriangle(), StlSamples::unitTriangle()});
    for (std::size_t size = 0; size < bytes.size(); ++size) {
        CAPTURE(size);
        const auto result = Geom::readStl(std::span(bytes).first(size));
        REQUIRE_FALSE(result.has_value());
        CHECK(result.error().kind == (size == 0 ? ReadErrorKind::Empty : ReadErrorKind::Truncated));
        CHECK(result.error().offset == size);
    }
    CHECK(Geom::readStl(bytes).has_value());
}

// --- ASCII reading ---

TEST_CASE("readStl reads an ASCII triangle") {
    sCheckSame(sRead(StlSamples::cAsciiTriangle), sUnitTriangleMesh());
}

TEST_CASE("readStl reads ASCII keywords in any case") {
    constexpr std::string_view cText = R"(SOLID Part
FACET NORMAL 0 0 1
OUTER LOOP
VERTEX 0 0 0
Vertex 1 0 0
vErTeX 0 1 0
ENDLOOP
EndFacet
ENDSOLID Part
)";
    sCheckSame(sRead(cText), sUnitTriangleMesh());
}

TEST_CASE("readStl reads ASCII with CRLF, tabs and odd spacing") {
    sCheckSame(sRead("solid crlf\r\nfacet normal 0 0 1\r\nouter loop\r\nvertex 0 0 0\r\nvertex 1 0 0\r\n"
                     "vertex 0 1 0\r\nendloop\r\nendfacet\r\nendsolid crlf\r\n"),
               sUnitTriangleMesh());
    sCheckSame(sRead("\n\n  solid\ttabs\n\tfacet\tnormal\t0\t0\t1\n\t\touter    loop\n\t\t\tvertex\t0 0\t0\n"
                     "vertex 1\v0\f0 vertex 0 1 0 endloop endfacet\nendsolid"),
               sUnitTriangleMesh());
}

TEST_CASE("readStl appends several ASCII solid blocks into one mesh") {
    constexpr std::string_view cText = R"(solid first body
facet normal 0 0 1 outer loop vertex 0 0 0 vertex 1 0 0 vertex 0 1 0 endloop endfacet
endsolid first body
solid
endsolid
solid third
facet normal 0 0 1 outer loop vertex 2 0 0 vertex 3 0 0 vertex 2 1 0 endloop endfacet
facet normal 0 0 1 outer loop vertex 4 0 0 vertex 5 0 0 vertex 4 1 0 endloop endfacet
endsolid wrong name is not compared
)";
    const auto mesh = sRead(cText);
    REQUIRE(mesh.positions.size() == 9);
    CHECK(mesh.positions[3] == Vec3(2, 0, 0));
    CHECK(mesh.positions[8] == Vec3(4, 1, 0));
    CHECK(mesh.triangles == std::vector<Geom::Triangle>{{0, 1, 2}, {3, 4, 5}, {6, 7, 8}});
}

TEST_CASE("readStl ignores control bytes after the last ASCII endsolid") {
    const std::string triangle(StlSamples::cAsciiTriangle);
    REQUIRE(triangle.ends_with('\n'));
    for (const std::string_view tail :
         {std::string_view("\x1A"), std::string_view("\0\0\0\0", 4),
          std::string_view("\r\n\x1A\0 \t\x7F\0", 8), std::string_view("\x01\x1F\n\n")}) {
        CAPTURE(tail);
        sCheckSame(sRead(triangle + std::string(tail)), sUnitTriangleMesh());
    }
    // also right after the name of endsolid, on its line
    sCheckSame(sRead(triangle.substr(0, triangle.size() - 1) + "\x1A"), sUnitTriangleMesh());
    // another block after the padding isn't the last endsolid's tail
    const std::string padded = triangle + "\x1A\nsolid x\nendsolid x\n";
    CHECK(sError(padded) == sErrorAt(ReadErrorKind::UnexpectedToken, padded, "\x1A"));
}

TEST_CASE("readStl reports printable text after the last ASCII endsolid") {
    const std::string triangle(StlSamples::cAsciiTriangle);
    for (const std::string_view tail : {std::string_view("junk"), std::string_view("\x1A\x1Ajunk\n"),
                                        std::string_view("\0 \x80", 3), std::string_view("\n\n~")}) {
        CAPTURE(tail);
        const std::string text = triangle + std::string(tail);
        // the error is at the first word after the endsolid line, control bytes included
        const std::size_t word = text.find_first_not_of(" \t\r\n", triangle.size());
        const auto line = static_cast<std::size_t>(std::ranges::count(text.substr(0, word), '\n')) + 1;
        CHECK(sError(text) == Geom::ReadError{ReadErrorKind::UnexpectedToken, word, line});
    }
}

TEST_CASE("readStl doesn't support a whole ASCII STL on one line: the solid name takes the line") {
    constexpr std::string_view cText =
        "solid x facet normal 0 0 1 outer loop vertex 0 0 0 vertex 1 0 0 vertex 0 1 0 endloop endfacet "
        "endsolid x";
    CHECK(sError(cText) == Geom::ReadError{ReadErrorKind::UnexpectedEnd, cText.size(), 1});
}

TEST_CASE("readStl reads an ASCII solid without facets as an empty mesh") {
    for (const std::string_view text :
         {"solid name\nendsolid name\n", "solid\nendsolid", "solid x\nENDSOLID"}) {
        CAPTURE(text);
        const auto mesh = sRead(text);
        CHECK(mesh.positions.empty());
        CHECK(mesh.triangles.empty());
    }
}

TEST_CASE("readStl reads ASCII numbers with plus signs, exponents, nan and inf") {
    constexpr std::string_view cText = R"(solid numbers
facet normal +0 -0 +1
outer loop
vertex +1.0 -2.5e-3 1.0E5
vertex .5 5. -0
vertex nan inf -INF
endloop
endfacet
endsolid
)";
    const auto mesh = sRead(cText);
    REQUIRE(mesh.positions.size() == 3);
    CHECK(mesh.positions[0] == Vec3(1.0, static_cast<double>(-2.5e-3F), 1.0e5));
    CHECK(mesh.positions[1] == Vec3(0.5, 5.0, 0.0));
    CHECK(std::signbit(mesh.positions[1].z()));
    CHECK(std::isnan(mesh.positions[2].x()));
    CHECK(mesh.positions[2].y() == std::numeric_limits<double>::infinity());
    CHECK(mesh.positions[2].z() == -std::numeric_limits<double>::infinity());
}

TEST_CASE("readStl doesn't parse the three words of an ASCII facet normal") {
    for (const std::string_view normal : {"-nan -nan -nan", "1.#QNAN -1.#IND 1.#QNAN", "x y z", "1,5 0 0"}) {
        CAPTURE(normal);
        const std::string text = "solid\nfacet normal " + std::string(normal) +
                                 "\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\n"
                                 "endsolid\n";
        sCheckSame(sRead(text), sUnitTriangleMesh());
    }
}

TEST_CASE("readStl reports an unexpected ASCII word with its line and offset") {
    struct Case {
        std::string text;
        std::string word;
    };
    const std::string head = "solid t\nfacet normal 0 0 1\nouter loop\n";
    const std::string corners = "vertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\n";
    for (const auto& [text, word] : std::vector<Case>{
             {"solidify\nendsolid\n", "solidify"},
             {"solid t\nvertex 0 0 0\n", "vertex"},
             {"solid t\nfacets normal 0 0 1\n", "facets"},
             {"solid t\nfacet norm 0 0 1\n", "norm"},
             {"solid t\nfacet normal 0 0 1\ninner loop\n", "inner"},
             {"solid t\nfacet normal 0 0 1\nouter loops\n", "loops"},
             {"solid t\nfacet normal 0 0\nouter loop\n", "loop"},
             {head + "endloop\n", "endloop"},
             {head + "vertex 0 0 0\nvertex 1 0 0\nendloop\n", "endloop"},
             {head + corners + "vertex 1 1 0\nendloop\n", "vertex"},
             {head + corners + "endfacet\n", "endfacet"},
             {head + corners + "endloop\nendloop\n", "endloop"},
             {head + corners + "endloop\nendfacet\nendsolid t\nfacet\n", "facet"},
             {"solid t\nendsolid t\nsolid u\nendsolid u\nendsolid\n", "endsolid"},
         }) {
        CAPTURE(text);
        CHECK(sError(text) == sErrorAt(ReadErrorKind::UnexpectedToken, text, word));
    }
}

TEST_CASE("readStl reports an ASCII number it can't read") {
    for (const std::string_view value : {"1e400", "-1e400", "1e-400", "1,5", "1.#QNAN", "abc", "+-1"}) {
        CAPTURE(value);
        const std::string text =
            "solid\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 " +
            std::string(value) + " 0\nendloop\nendfacet\nendsolid\n";
        CHECK(sError(text) == Geom::ReadError{ReadErrorKind::InvalidNumber, text.find(value), 6});
    }
}

TEST_CASE("readStl reports ASCII text that ends early at the end with the last line") {
    const std::string full(StlSamples::cAsciiTriangle);
    for (const std::string_view end : {"solid triangle\n", "solid triangle\n  facet", "facet normal 0 0",
                                       "outer loop", "vertex 1 0", "endloop\n", "endfacet\n"}) {
        CAPTURE(end);
        const std::string text = full.substr(0, full.find(end) + end.size());
        const auto line =
            static_cast<std::size_t>(std::ranges::count(text, '\n')) + (text.ends_with('\n') ? 0 : 1);
        CHECK(sError(text) == Geom::ReadError{ReadErrorKind::UnexpectedEnd, text.size(), line});
    }
    // the name after solid is on the last line
    CHECK(sError("solid name") == Geom::ReadError{ReadErrorKind::UnexpectedEnd, 10, 1});
    CHECK(sError("solid\n\n\n") == Geom::ReadError{ReadErrorKind::UnexpectedEnd, 8, 1});
}

TEST_CASE("readStl never crashes on a prefix of an ASCII file and accepts only prefixes up to endsolid") {
    const std::string text(StlSamples::cAsciiTriangle);
    const std::size_t complete = text.find("endsolid") + std::string_view("endsolid").size();
    for (std::size_t size = 0; size <= text.size(); ++size) {
        CAPTURE(size);
        const auto result = Geom::readStl(bytesOf(std::string_view(text).substr(0, size)));
        CHECK(result.has_value() == (size >= complete));
        if (result) {
            sCheckSame(*result, sUnitTriangleMesh());
        }
    }
}

// --- writing ---

TEST_CASE("writeStl writes the unit triangle as the hand-written binary file") {
    const auto bytes = Geom::writeStl(sUnitTriangleMesh());
    REQUIRE(bytes.has_value());
    CHECK(*bytes == StlSamples::oneTriangle());
    CHECK(Geom::writeStl(sUnitTriangleMesh(), StlFormat::Binary) == bytes);
}

TEST_CASE("writeStl spells out binary and ASCII bytes the same natively and in wasm") {
    // a second face with a normal that isn't exact in float and a coordinate that isn't exact either
    Geom::IndexedMesh mesh = sUnitTriangleMesh();
    mesh.positions.emplace_back(0.1, 0, 0);
    mesh.positions.emplace_back(0, 1, 1);
    mesh.triangles.push_back({0, 3, 4});
    const auto ascii = Geom::writeStl(mesh, StlFormat::Ascii);
    REQUIRE(ascii.has_value());
    CHECK(StlSamples::textOf(*ascii) == R"(solid NACad
  facet normal 0 0 1
    outer loop
      vertex 0 0 0
      vertex 1 0 0
      vertex 0 1 0
    endloop
  endfacet
  facet normal 0 -0.70710677 0.70710677
    outer loop
      vertex 0 0 0
      vertex 0.1 0 0
      vertex 0 1 1
    endloop
  endfacet
endsolid NACad
)");
    const auto binary = Geom::writeStl(mesh);
    REQUIRE(binary.has_value());
    REQUIRE(binary->size() == 184);
    // the header and face 1 as in the one-triangle file, count 2, then face 2
    const auto oneTriangle = StlSamples::oneTriangle();
    CHECK(std::ranges::equal(std::span(*binary).first(80), std::span(oneTriangle).first(80)));
    CHECK(std::ranges::equal(std::span(*binary).subspan(80, 4),
                             std::vector<std::byte>{std::byte{2}, std::byte{0}, std::byte{0}, std::byte{0}}));
    CHECK(std::ranges::equal(std::span(*binary).subspan(84, 50), std::span(oneTriangle).subspan(84, 50)));
    const auto second = std::span(*binary).subspan(134);
    const std::vector<std::uint8_t> expectedSecond{
        0x00, 0x00, 0x00, 0x00, 0xF3, 0x04,
        0x35, 0xBF, 0xF3, 0x04, 0x35, 0x3F,  // normal 0 -0.70710677 0.70710677
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // 0 0 0
        0xCD, 0xCC, 0xCC, 0x3D, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // 0.1 0 0
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x80, 0x3F, 0x00, 0x00, 0x80, 0x3F,  // 0 1 1
        0x00, 0x00};
    CHECK(std::ranges::equal(second, expectedSecond,
                             [](std::byte a, std::uint8_t b) { return a == static_cast<std::byte>(b); }));
}

TEST_CASE("writeStl writes an empty mesh as a header without faces") {
    const auto binary = Geom::writeStl({});
    REQUIRE(binary.has_value());
    CHECK(*binary == StlSamples::binaryStl("NACad binary STL", {}));
    const auto ascii = Geom::writeStl({}, StlFormat::Ascii);
    REQUIRE(ascii.has_value());
    CHECK(StlSamples::textOf(*ascii) == "solid NACad\nendsolid NACad\n");
}

TEST_CASE("writeStl writes a zero normal for a degenerate face") {
    const Geom::IndexedMesh line{{Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(2, 0, 0)}, {{0, 1, 2}}};
    const auto ascii = Geom::writeStl(line, StlFormat::Ascii);
    REQUIRE(ascii.has_value());
    CHECK(StlSamples::textOf(*ascii).find("facet normal 0 0 0\n") != std::string::npos);
    const auto binary = Geom::writeStl(line);
    REQUIRE(binary.has_value());
    CHECK(std::ranges::all_of(std::span(*binary).subspan(84, 12),
                              [](std::byte b) { return b == std::byte{0}; }));
}

TEST_CASE("writeStl rejects a mesh with an out-of-range index") {
    const Geom::IndexedMesh broken{{Vec3(0, 0, 0), Vec3(1, 0, 0)}, {{0, 1, 2}}};
    CHECK_FALSE(Geom::writeStl(broken).has_value());
    CHECK_FALSE(Geom::writeStl(broken, StlFormat::Ascii).has_value());
}

TEST_CASE("writeStl writes NaN and infinite coordinates that readStl reads back") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const Geom::IndexedMesh mesh{{Vec3(nan, 0, 0), Vec3(inf, -inf, 0), Vec3(0, 1, 0)}, {{0, 1, 2}}};
    for (const auto format : {StlFormat::Binary, StlFormat::Ascii}) {
        CAPTURE(static_cast<int>(format));
        const auto bytes = Geom::writeStl(mesh, format);
        REQUIRE(bytes.has_value());
        const auto back = sRead(*bytes);
        REQUIRE(back.positions.size() == 3);
        CHECK(std::isnan(back.positions[0].x()));
        CHECK(back.positions[1] == mesh.positions[1]);
    }
}

// --- round trips ---

void sCheckBytesRoundTrip(const Geom::IndexedMesh& mesh) {
    for (const auto format : {StlFormat::Binary, StlFormat::Ascii}) {
        CAPTURE(static_cast<int>(format));
        const auto bytes = Geom::writeStl(mesh, format);
        REQUIRE(bytes.has_value());
        CHECK(Geom::detectStlFormat(*bytes) == format);
        CHECK(Geom::writeStl(sRead(*bytes), format) == bytes);
    }
}

TEST_CASE("writeStl of readStl gives back the bytes writeStl wrote for a float-exact mesh") {
    for (const auto& mesh : sFloatExactMeshes()) {
        CAPTURE(mesh.triangles.size());
        sCheckBytesRoundTrip(mesh);
    }
}

TEST_CASE("writeStl of readStl gives back the bytes writeStl wrote for a mesh that isn't float-exact") {
    // regression: the normals came from the double positions, not the float32 ones written to the file
    Geom::IndexedMesh thirds = sUnitTriangleMesh();
    thirds.positions[1] = Vec3(0.1, 1.0 / 3.0, 0.7);
    thirds.positions[2] = Vec3(-2.0 / 3.0, 0.3, 1e-5);
    sCheckBytesRoundTrip(thirds);
    std::uint64_t state = 12345;
    for (int meshIndex = 0; meshIndex < 50; ++meshIndex) {
        CAPTURE(meshIndex);
        sCheckBytesRoundTrip(sPseudoRandomMesh(state, 8));
    }
}

TEST_CASE(
    "readStl of writeStl gives the soup of a float-exact mesh, which an exact weld turns back into it") {
    for (const auto& mesh : sFloatExactMeshes()) {
        for (const auto format : {StlFormat::Binary, StlFormat::Ascii}) {
            CAPTURE(static_cast<int>(format));
            CAPTURE(mesh.triangles.size());
            const auto soup = sRead(*Geom::writeStl(mesh, format));
            sCheckSame(soup, sSoupOf(mesh));
            // the weld keeps vertices in first-use order, so compare with the mesh numbered that way
            const auto expected = Geom::Repair::removeUnreferencedVertices(mesh).mesh;
            sCheckSame(Geom::Repair::weld(soup, 0.0).mesh, expected);
        }
    }
}

TEST_CASE("a coordinate that isn't exact in float comes back as its float value from both formats") {
    Geom::IndexedMesh mesh = sUnitTriangleMesh();
    mesh.positions[1] = Vec3(0.1, 1.0 / 3.0, 0);
    const Vec3 expected(static_cast<double>(0.1F), static_cast<double>(1.0F / 3.0F), 0);
    CHECK(sRead(*Geom::writeStl(mesh)).positions[1] == expected);
    CHECK(sRead(*Geom::writeStl(mesh, StlFormat::Ascii)).positions[1] == expected);
}

TEST_CASE("the same mesh written as ASCII and as binary reads back to the same mesh") {
    Geom::IndexedMesh thirds = sUnitTriangleMesh();
    thirds.positions[1] = Vec3(0.1, 1.0 / 3.0, 0.7);
    thirds.positions[2] = Vec3(-2.0 / 3.0, 0.3, 1e-5);
    std::vector<Geom::IndexedMesh> meshes = sFloatExactMeshes();
    meshes.push_back(thirds);
    std::uint64_t state = 54321;
    for (int i = 0; i < 20; ++i) {
        meshes.push_back(sPseudoRandomMesh(state, 8));
    }
    for (std::size_t i = 0; i < meshes.size(); ++i) {
        CAPTURE(i);
        sCheckSame(sRead(*Geom::writeStl(meshes[i], StlFormat::Ascii)), sRead(*Geom::writeStl(meshes[i])));
    }
}

TEST_CASE("readStl rounds ASCII text to float32 once, never through a double") {
    constexpr std::string_view cText = R"(solid once
facet normal 0 0 1
outer loop
vertex 7.038531e-26 -7.038531e-26 1.00000005960464477539062500000001
vertex 1 0 0
vertex 0 1 0
endloop
endfacet
endsolid
)";
    const auto mesh = sRead(cText);
    REQUIRE(mesh.positions.size() == 3);
    CHECK(mesh.positions[0] == Vec3(std::bit_cast<float>(0x15ae43fdU), std::bit_cast<float>(0x95ae43fdU),
                                    std::bit_cast<float>(0x3f800001U)));
    // a coordinate the old double route got wrong round-trips byte for byte and gives the same mesh from
    // both formats
    Geom::IndexedMesh tricky = sUnitTriangleMesh();
    tricky.positions[1] = Vec3(std::bit_cast<float>(0x15ae43fdU), std::bit_cast<float>(0x95ae43fdU), 1);
    const auto ascii = Geom::writeStl(tricky, StlFormat::Ascii);
    REQUIRE(ascii.has_value());
    CHECK(StlSamples::textOf(*ascii).find("vertex 7.038531e-26 -7.038531e-26 1\n") != std::string::npos);
    sCheckBytesRoundTrip(tricky);
    sCheckSame(sRead(*ascii), sRead(*Geom::writeStl(tricky)));
    sCheckSame(sRead(*ascii), sSoupOf(tricky));
}

TEST_CASE("readStl rounds ASCII coordinates to float32 as the STL format defines") {
    constexpr std::string_view cText = R"(solid rounding
facet normal 0 0 1
outer loop
vertex 1e39 -1e39 1e-45
vertex 0.1 3.4028235e38 -1e-50
vertex 0.30000000000000004 1e-38 nan
endloop
endfacet
endsolid
)";
    const auto mesh = sRead(cText);
    REQUIRE(mesh.positions.size() == 3);
    constexpr double cInf = std::numeric_limits<double>::infinity();
    CHECK(mesh.positions[0].x() == cInf);
    CHECK(mesh.positions[0].y() == -cInf);
    CHECK(mesh.positions[0].z() == static_cast<double>(static_cast<float>(1e-45)));
    CHECK(mesh.positions[0].z() == static_cast<double>(std::numeric_limits<float>::denorm_min()));
    CHECK(mesh.positions[1].x() == static_cast<double>(0.1F));
    CHECK(mesh.positions[1].y() == static_cast<double>(std::numeric_limits<float>::max()));
    // below the smallest float subnormal: rounds to zero and keeps the sign
    CHECK(mesh.positions[1].z() == 0.0);
    CHECK(std::signbit(mesh.positions[1].z()));
    CHECK(mesh.positions[2].x() == static_cast<double>(0.3F));
    CHECK(mesh.positions[2].y() == static_cast<double>(static_cast<float>(1e-38)));
    CHECK(std::isnan(mesh.positions[2].z()));
    // out of the double range is still an error (parseScalar stays double)
    std::string tooLarge(cText);
    tooLarge.replace(cText.find("1e39"), 4, "1e400");
    CHECK(sError(tooLarge) == Geom::ReadError{ReadErrorKind::InvalidNumber, cText.find("1e39"), 4});
}

TEST_CASE("readStl reads an ASCII file that starts with a UTF-8 BOM") {
    const std::string text = "\xEF\xBB\xBF" + std::string(StlSamples::cAsciiTriangle);
    CHECK(Geom::detectStlFormat(bytesOf(text)) == StlFormat::Ascii);
    CHECK(Geom::detectStlFormat(bytesOf("\xEF\xBB\xBF \n SOLID x")) == StlFormat::Ascii);
    sCheckSame(sRead(text), sUnitTriangleMesh());
    // offsets count the BOM
    constexpr std::string_view cBad = "\xEF\xBB\xBFsolid t\n  bogus\n";
    CHECK(sError(cBad) == Geom::ReadError{ReadErrorKind::UnexpectedToken, 13, 2});
}

TEST_CASE("readStl reads an exact-size binary file whose header starts with a BOM and solid as binary") {
    auto bytes = StlSamples::oneTriangle();
    constexpr std::string_view cHeader = "\xEF\xBB\xBFsolid but binary";
    for (std::size_t i = 0; i < cHeader.size(); ++i) {
        bytes[i] = static_cast<std::byte>(cHeader[i]);
    }
    CHECK(Geom::detectStlFormat(bytes) == StlFormat::Binary);
    sCheckSame(sRead(bytes), sUnitTriangleMesh());
}

TEST_CASE("readStl treats a BOM alone, after the start or in part as data") {
    // three bytes that don't start with solid: binary, too short
    CHECK(Geom::detectStlFormat(bytesOf("\xEF\xBB\xBF")) == StlFormat::Binary);
    CHECK(sError(std::string_view("\xEF\xBB\xBF")) == Geom::ReadError{ReadErrorKind::Truncated, 3});
    CHECK(Geom::detectStlFormat(bytesOf("\xEF\xBB"
                                        "solid x")) == StlFormat::Binary);
    CHECK(Geom::detectStlFormat(bytesOf(" \xEF\xBB\xBFsolid x")) == StlFormat::Binary);
}

// --- pipeline ---

TEST_CASE("a binary cube soup goes through repair and buildMesh into the closed cube") {
    auto soup = Geom::readStl(StlSamples::binaryStl("cube", sCubeFaces()));
    REQUIRE(soup.has_value());
    CHECK(soup->positions.size() == 36);
    auto repaired = Geom::Repair::repair(std::move(*soup));
    REQUIRE(repaired.has_value());
    const auto built = Geom::buildMesh(std::move(repaired->mesh));
    REQUIRE(built.has_value());
    CHECK(built->mesh.vertexCount() == 8);
    CHECK(built->mesh.faceCount() == 12);
    CHECK(Geom::boundaryLoopCount(built->mesh) == 0);
    CHECK(Geom::eulerCharacteristic(built->mesh) == 2);
    CHECK(Geom::componentCount(built->mesh) == 1);
}
