#pragma once

#include <array>
#include <string_view>

#include "io/IoTestUtil.h"

// OBJ test data written by hand, so a writer bug can't hide a reader bug
namespace ObjSamples {

using IoTestUtil::bytesOf;
using IoTestUtil::textOf;

// a closed unit box of six outward quads with a texture coordinate per quad corner, a normal per side and two
// materials (three sides each)
constexpr std::string_view cTexturedBox = R"(# a unit box
mtllib box materials.mtl
o box
v 0 0 0
v 1 0 0
v 1 1 0
v 0 1 0
v 0 0 1
v 1 0 1
v 1 1 1
v 0 1 1
vt 0 0
vt 1 0
vt 1 1
vt 0 1
vn 0 0 -1
vn 0 0 1
vn 0 -1 0
vn 0 1 0
vn 1 0 0
vn -1 0 0
g sides
usemtl Side A
s 1
f 1/1/1 4/2/1 3/3/1 2/4/1
f 5/1/2 6/2/2 7/3/2 8/4/2
f 1/1/3 2/2/3 6/3/3 5/4/3
usemtl Side B
s off
f 4/1/4 8/2/4 7/3/4 3/4/4
f 2/1/5 3/2/5 7/3/5 6/4/5
f 1/1/6 5/2/6 8/3/6 4/4/6
)";

// position-only faces with relative indices and comments after data
constexpr std::string_view cRelativeQuad = R"(v 0 0 0
v 1 0 0 # second corner
v 1 1 0
v 0 1 0
f -4 -3 -2 -1
)";

// every corner form, mixed in one face, with upper-case directives, CRLF line ends, tabs and a continued line
constexpr std::string_view cMixedForms =
    "V 0 0 0\r\n"
    "v\t1 0 0\r\n"
    "v 1 1 0 1\r\n"
    "v 0 1 0 0.5 0.25 0.125\r\n"
    "VT 0.5\r\n"
    "vt 0.25 0.75 0\r\n"
    "Vn 0 0 1\r\n"
    "\r\n"
    "f 1 2/1 3//1 \\\r\n"
    "  4/2/1\r\n"
    "USEMTL plain\r\n"
    "F 1/2/1 2/1/1 3/1/1\r\n";

// faces that refer to entries defined later in the file
constexpr std::string_view cForwardReferences = R"(f 1/1/1 2/2/1 3/3/1
v 0 0 0
v 1 0 0
v 0 1 0
vt 0 0
vt 1 0
vt 0 1
vn 0 0 1
)";

constexpr std::array<std::string_view, 4> cAll{cTexturedBox, cRelativeQuad, cMixedForms, cForwardReferences};

}  // namespace ObjSamples
