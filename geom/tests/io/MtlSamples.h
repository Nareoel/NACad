#pragma once

#include <array>
#include <string_view>

#include "io/IoTestUtil.h"

// MTL test data written by hand
namespace MtlSamples {

using IoTestUtil::bytesOf;

// what a typical exporter writes: every classic key, a bump map with options, double spaces before file
// names, an opacity map, Tr, a name with spaces, a repeated name and keys the reader skips (Ni, PBR)
constexpr std::string_view cExporterMtl = R"(# exported materials
# Material Count: 5

newmtl Body
Ns 225.000000
Ka 1.000000 1.000000 1.000000
Kd 0.800000 0.800000 0.800000
Ks 0.500000 0.500000 0.500000
Ke 0.000000 0.000000 0.000000
Ni 1.450000
d 1.000000
illum 2
map_Kd body_diffuse.jpg
map_Ks body_specular.jpg
map_Bump -bm 0.500000  detail_normal.jpg

newmtl Eye
Ns 849.285036
Ka 1.000000 1.000000 1.000000
Kd 0.000000 0.000000 0.000000
Ks 1.000000 1.000000 1.000000
Ke 0.100000 0.200000 0.300000
Ni 1.000000
d 1.000000
illum 3
map_Ke eye_glow.png

newmtl Fur
Ns 37.254902
Kd 0.640000 0.640000 0.640000
Ks 0.000000 0.000000 0.000000
d 0.000000
illum 1
map_Kd  fur_colour.png
map_d  fur_alpha.png
Pr 0.5
map_Pr fur_roughness.png

newmtl Glass Pane
Kd 0.2
Tr 0.75
illum 4
map_Ka -s 2 2 -o 0.5 glass ambient.png

newmtl Body
Kd 0 1 0
map_Kd other.jpg
)";

// spec options, comments, a continued line, CRLF and upper-case keys
constexpr std::string_view cOptionsMtl =
    "newmtl Tiles\r\n"
    "KD 0.5 0.25 0.125 # a comment\r\n"
    "MAP_KD -blendu off -blendv ON -boost 1.5 -mm 0 1 -t 0.1 0.2 -texres 512 \\\r\n"
    "  -clamp on -imfchan l -type cube_top -cc off textures\\tiles.png\r\n"
    "bump -imfchan R -bm 2 tiles_bump.png\r\n"
    "\r\n"
    "newmtl Plain\r\n";

constexpr std::array<std::string_view, 2> cAll{cExporterMtl, cOptionsMtl};

}  // namespace MtlSamples
