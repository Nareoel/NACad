# AGENTS.md

Guide for AI agents working in **NACad**, a C++23 / OpenGL 3.3 core 3D model viewer (planned editor),
built on the learnopengl.com approach. It also builds for the browser (Emscripten, WebGL2).

## Rules

- **Workflow** (commit/PR message format, secrets, gitleaks hook): [CONTRIBUTING.md](CONTRIBUTING.md).
- **Code style** (naming, files, C++ usage): [docs/CODE_STYLE.md](docs/CODE_STYLE.md). Naming is checked by
  `.clang-tidy`, layout by `.clang-format`.

## Build & run

```console
cmake -S . -B build/Debug -DCMAKE_BUILD_TYPE=Debug && cmake --build build/Debug
cmake -S . -B build/Release -DCMAKE_BUILD_TYPE=Release && cmake --build build/Release
```

- All dependencies come in through `FetchContent` and are downloaded and built inside each build dir
  (`<build>/_deps/`). Build dirs share nothing, so an IDE and the terminal (any generator, any CMake
  version) can't break each other. The first configure of every build dir needs network access and is
  slow (assimp). `CMakeLists.txt` sets `CMAKE_POLICY_VERSION_MINIMUM 3.5`, so CMake ≥ 4 accepts glad's
  old `cmake_minimum_required` without extra flags.
- The executable goes to `<build>/bin/NACad`. A POST_BUILD step copies `shaders/` and `samples/` into
  `<build>/` and copies the assimp/glfw shared libs there too.
- **Assets are found next to the executable**, not via the CWD: at startup `App` takes the first of
  `<exe dir>/..` (the build root), `<exe dir>` and the CWD that contains `shaders/shader.vs`
  (`Viewer::findAssetRoot`), prints it as `Asset root: ...` and loads `shaders/`, `samples/` and
  `imgui.ini` from there. So `./build/Debug/bin/NACad` works from any folder, and so does an IDE's
  run configuration.
- At startup the console prints `OpenGL renderer: ...` and `GLFW platform: ...`; the ImGui window shows
  the FPS. On Linux GLFW uses Wayland when available; `NACAD_GLFW_PLATFORM=x11 ./bin/NACad` forces X11
  (XWayland). On hybrid-GPU laptops the app starts on the integrated GPU; `switcherooctl launch
  ./bin/NACad` runs it on the discrete one.
- `samples/` is **gitignored and empty in the repo**. At runtime `App::initScene_()` expects
  `samples/container.png`, `samples/containerMetalBorder.png`, `samples/matrix.jpg`,
  `samples/backpack/backpack.obj` (the learnopengl backpack) and
  `samples/spider/Only_Spider_with_Animations_Export.obj`. If they are missing, loading fails with
  console messages and nothing crashes.
- clangd and clang-tidy need a `compile_commands.json`: configure the build dir with
  `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON`.
- Code style: `.clang-format` (Google base, 4-space indent, 110 column limit, `SortIncludes: false`, so
  keep the include order as it is).

### Web build (Emscripten)

```console
tools/setup-emsdk.sh                  # once: pinned emsdk 4.0.23 into externals/emsdk (gitignored)
source externals/emsdk/emsdk_env.sh   # in every new shell
emcmake cmake -S . -B build/Web -DCMAKE_BUILD_TYPE=Release && cmake --build build/Web
ctest --test-dir build/Web --output-on-failure        # the same doctest tests, run under Node
python3 -m http.server --directory build/Web/bin      # then open http://localhost:8000/NACad.html
```

- `tools/setup-emsdk.sh` is idempotent. If `$EMSDK` is already set it reuses that SDK (and warns when its
  version differs from the pin); otherwise it clones emsdk into `externals/emsdk`, checks out the pinned
  tag and runs `emsdk install` + `emsdk activate` (never `--permanent`, so your shell profile isn't
  touched). emsdk brings its own Node, and the port/library cache stays under `externals/emsdk`.
- Output: `build/Web/bin/NACad.{html,js,wasm,data}`. `.data` holds `shaders/` (preloaded at `/shaders`
  in the virtual file system) and the three container images from `samples/` (at `/samples/...`, only
  those that exist at configure time; re-run `emcmake cmake` after adding them, otherwise the
  containers render black); the page comes from `viewer/web/shell.html`. The page must be served over
  HTTP (`file://` can't fetch the `.wasm`/`.data`); `emrun build/Web/bin/NACad.html` works too.
- Tests: the Emscripten toolchain sets `CMAKE_CROSSCOMPILING_EMULATOR` to emsdk's `node`, which
  `doctest_discover_tests` and CTest use, so `ctest` runs the `.js` test binaries under Node. A
  tests-only web build (`-DNACAD_BUILD_VIEWER=OFF`) works as well.
- How the web build differs from the desktop one:
  - no models (assimp and nfd aren't built), so no backpack or spider; the containers are textured;
  - no glad: GL comes from `<GLES3/gl3.h>` through `viewer/app/GlApi.h`; GLFW is Emscripten's
    `contrib.glfw3` port; the GL context is WebGL2 (OpenGL ES 3.0);
  - the shader files keep `#version 330 core`; at load time `prepareShaderSource` swaps it for
    `#version 300 es` plus default precisions;
  - the app starts in interactive mode (free cursor), because the browser only grants pointer lock after
    a user gesture. I locks the pointer for mouse look; Esc (handled by the browser) releases it and
    goes back to interactive mode. The window can't be closed from inside, so Esc doesn't quit;
  - the console prints `OpenGL renderer`, `OpenGL version` and `Max fragment uniform vectors` (the
    shader's three `int[256]` layer arrays need ~800; WebGL2 only guarantees 224, desktop browsers give
    ~1024) instead of `GLFW platform`;
  - WebGL2 has no `glPolygonMode`, so a wireframe mode (roadmap day 11) needs an edge index buffer drawn
    with `GL_LINES` instead.
- **Browser support.** WebGL2 is required. Emscripten 4.0.23's defaults (`src/settings.js`) target
  Chrome ≥ 85 (`MIN_CHROME_VERSION`), Firefox ≥ 79 (`MIN_FIREFOX_VERSION`), Safari ≥ 15.0
  (`MIN_SAFARI_VERSION = 150000`) and Node ≥ 16.0 (`MIN_NODE_VERSION = 160000`). The build uses no
  threads, wasm SIMD or WebGPU, so the server needs no COOP/COEP headers.

### Options

| Option | Default | Effect |
|---|---|---|
| `NACAD_BUILD_VIEWER` | ON | Builds the `NACad` executable and its deps (glad, glfw, assimp, stb, imgui, nfd). OFF gives a fast tests-only build without assimp (`nacad_viewer_core` and glm are still built). |
| `NACAD_BUILD_TESTS` | ON | `enable_testing()`, fetches doctest, builds `nacad_geom_tests` and `nacad_viewer_tests`. |
| `NACAD_COVERAGE` | OFF | `--coverage -O0 -g` on `nacad_geom`, `nacad_viewer_core` + their tests (GCC/Clang) and a `coverage` target (needs `gcovr`; reports `geom/` without `geom/tests/`, and `viewer/core/`). Native only: ignored with a warning in Emscripten builds. |
| `NACAD_SANITIZE` | OFF | ASan + UBSan on `nacad_geom`, `nacad_viewer_core` + their tests (GCC/Clang). Not applied to the `NACad` executable. Native only: ignored with a warning in Emscripten builds. |

### Tests

**All functionality must be covered by unit tests** (doctest + CTest); see the testing policy in
[CONTRIBUTING.md](CONTRIBUTING.md#tests). Each `TEST_CASE` is its own CTest test (`doctest_discover_tests`).

```console
# fast, tests only (no assimp)
cmake -S . -B build/Tests -DCMAKE_BUILD_TYPE=Debug -DNACAD_BUILD_VIEWER=OFF && cmake --build build/Tests
ctest --test-dir build/Tests --output-on-failure
# sanitizers
cmake -S . -B build/Asan -DCMAKE_BUILD_TYPE=Debug -DNACAD_BUILD_VIEWER=OFF -DNACAD_SANITIZE=ON && cmake --build build/Asan
ctest --test-dir build/Asan --output-on-failure
# coverage (HTML report in build/Coverage/coverage/index.html; the target runs ctest itself)
cmake -S . -B build/Coverage -DCMAKE_BUILD_TYPE=Debug -DNACAD_BUILD_VIEWER=OFF -DNACAD_COVERAGE=ON
cmake --build build/Coverage && cmake --build build/Coverage --target coverage
```

New test files go in `geom/tests/<folder>/test_<module>.cpp` (geometry, the folder of the module) or
`viewer/tests/test_<module>.cpp` (viewer core logic) and must be added to the explicit source list in
`geom/CMakeLists.txt` or `viewer/CMakeLists.txt` (as must new library and app sources; nothing uses GLOB).

## Dependencies (pinned in CMakeLists.txt)

Compiler: a C++23 standard library is needed (GCC ≥ 12, Clang/libc++ ≥ 16, MSVC 2022 17.3+).

Viewer only: glad v0.1.36, GLFW 3.4, assimp v5.3.1, stb (a pinned commit from before
`stb_image_resize2.h` moved to `deprecated/`), Dear ImGui v1.92.0 (built as a local static lib with
the glfw and opengl3 backends), nativefiledialog-extended v1.2.1 (linked but not used yet). The web
build fetches only stb and Dear ImGui (built with `IMGUI_IMPL_OPENGL_ES3`); GLFW is Emscripten's
`contrib.glfw3` port (an INTERFACE target `glfw` carrying `--use-port=contrib.glfw3` on compile and
link, so `imgui_impl_glfw.cpp` sees `EMSCRIPTEN_USE_PORT_CONTRIB_GLFW3`), and glad, assimp and nfd
aren't used. Emscripten builds everything static (`BUILD_SHARED_LIBS OFF`) with `-fexceptions`.
Always fetched: GLM 1.0.1 (needed by `nacad_viewer_core`), Eigen 3.4.0 and (with tests) doctest
v2.4.11. Eigen and doctest are download-only (`SOURCE_SUBDIR do-not-add`, so their own CMake never
runs) and are exposed through our own INTERFACE targets `Eigen3::Eigen` and `doctest::doctest` with
SYSTEM includes.

CMake helpers live in `cmake/NacadOptions.cmake`: `nacad_options` (warnings `-Wall -Wextra -Wpedantic`
/ `/W4`, linked by every NACad target), `nacad_dev_options` (coverage + sanitizers, linked only by
the GL-free libraries `nacad_geom`, `nacad_viewer_core` and their tests; native only) and
`nacad_test_options` (linked by the test executables; empty natively, and on the web
`DOCTEST_CONFIG_COLORS_NONE` plus `-sEXIT_RUNTIME=1 -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=node` so they
run under Node and report their exit code).

## `geom/`: the `nacad_geom` library

A GL-free static library (pure C++23 + Eigen; no OpenGL, GLFW, ImGui or assimp), CMake alias `nacad::geom`.
The viewer (`NACad`) links it. Sources are grouped by the data structure they work on, in folders under
`geom/`: `core/` (shared basics), `indexed/` (the `IndexedMesh` triangle soup and tools on it), `io/` (readers
and writers), `mesh/` (the half-edge `Mesh`) and `repair/` (the repair pipeline). Each header sits next to its
source. The library's include root is the repo root, so a header is included with the `geom/` prefix and its
folder, `#include "geom/mesh/Mesh.h"`, which keeps it apart from the viewer's own headers (e.g.
`core/Camera.h`). Everything is in namespace `Geom`, except the repair pipeline in `Geom::Repair`. Folders
only organise files; file names stay those of their main type. `nacad_geom` is compiled with
`-ffp-contract=off` (GCC/Clang/Emscripten; MSVC doesn't contract by default), so no fused multiply-add changes
results between native and wasm builds. Tests mirror the folders: `geom/tests/core/`, `indexed/`, `io/`,
`mesh/` and `repair/` (the test target has `geom/tests/` on its include path; `test_main.cpp` only holds the
doctest main; `TestMeshes.h` builds the shared valid meshes: unit and regular tetrahedron, unit cube with a
fan and a symmetric triangulation, triangle strip, flat sheet; `repair/BrokenMeshes.h` builds the defective
ones for the repair tests: unwelded pairs, weld-boundary points, duplicates, fin, bowtie, Möbius strips,
interleaved cones, inside-out octahedron, NaN vertex, bad index, ..., and `BrokenMeshes::all()` lists them for
invariant checks; `mesh/MeshTestAccess.h` is a friend of `Geom::Mesh` that overwrites single links and
deletion flags, so the `validate()` tests can corrupt a mesh; `mesh/MeshTestUtil.h` holds the mesh tests'
shared helpers: `meshOf(input)` (builds or fails the test), `ids<IdT>({...})` and `checkMeshInvariants(mesh)`
(the ranges, circulators and face queries of any valid mesh, also one with deleted elements);
`io/IoTestUtil.h` holds `bytesOf(text)` and `textOf(bytes)`; `io/StlSamples.h` builds STL test data without
`writeStl`: the builder `binaryStl(header, faces, declaredCount, extraBytes)`, the hand-written 134-byte
one-triangle file and ASCII samples; `io/ObjSamples.h` holds hand-written OBJ samples: a textured box of quads
with two materials, relative indices, mixed corner forms with CRLF/tabs/upper case/a continued line, forward
references, and `cAll` for the prefix and mutation tests; `io/MtlSamples.h` holds hand-written MTL samples: an
exporter-style file with every classic key, a repeated name and skipped keys, a file with every texture map
option, CRLF, upper case and a continued line, and `cAll`). The half-edge `Geom::Mesh` is built from a
repaired `IndexedMesh`: `file -> readFileBytes -> readStl / readObj -> IndexedMesh -> Repair::repair() ->
buildMesh() -> Mesh` (`readObj` gives an `ObjData` whose `mesh` is that `IndexedMesh`; a textured model also
reads the `.mtl` files of `materialLibraries` with `readMtl` and connects `materialNames` to them with
`matchMaterials`); `buildMesh()` rejects input that breaks `repair()`'s guarantees (bad or repeated indices,
3+ faces on an edge, two faces running an edge the same way) and splits the bowtie vertices `repair()` only
reports.

### `geom/core/`: shared basics

| File | Role |
|---|---|
| `Version.h/.cpp` | `Geom::version()` returns `"0.1.0"`. |
| `Types.h` | `Scalar` (= `double`, used everywhere in geom), `Vec2`, `Vec3` (`Eigen::Matrix<Scalar, 2 / 3, 1>`), `Index` (`uint32_t`), `Triangle` (`std::array<Index, 3>`), `cInvalidIndex` (marks a removed vertex in an index map). |
| `BoundingBox.h/.cpp` | `BoundingBox` around `Eigen::AlignedBox`: `extend(point / box)`, `isEmpty`, `min`, `max`, `center`, `sizes`, `diagonalLength`; an empty box (the default) returns zero for all of them, never ±DBL_MAX. Free `boundingBox(span<const Vec3>)`. |
| `DisjointSets.h/.cpp` | Union-find whose set root is always the smallest element, so results don't depend on the order of `unite` calls. |

### `geom/indexed/`: the triangle soup and tools on it

| File | Role |
|---|---|
| `IndexedMesh.h/.cpp` | `IndexedMesh {positions, triangles}`: the triangle soup readers produce (may be unwelded or broken); `==` compares values (NaN ≠ NaN, −0 = +0). `hasValidIndices(mesh)` (every index < `positions.size()`), `hasFinitePositions(mesh)`, `boundingBox(mesh)` (over all positions, unreferenced ones too), `fitsMeshIds(vertexCount, faceCount)` (whether every half-edge and vertex id of the half-edge `Mesh`, bowtie copies included, stays below `cInvalidIndex`; `repair()` and `buildMesh()` reject larger input). |
| `Normals.h/.cpp` | `crossProduct(mesh, triangle)` (twice the area along the normal; expects valid indices), `triangleNormal(p0, p1, p2)` (unit, zero for a degenerate triangle), `faceAreas`, `faceNormals` (`triangleNormal` of every face) and `vertexNormals(mesh, NormalWeighting::{Area (default), Angle})` (zero for isolated vertices). All but `crossProduct` return `std::nullopt` on an out-of-range index. Tiny faces are handled with `stableNorm`/`stableNormalized`. |
| `EdgeTable.h/.cpp` | `EdgeTable` + `buildEdgeTable(mesh)`: edges (smaller index first) in first-occurrence order, the faces per edge (ascending) in compressed rows (`edgeFaceOffsets` as `size_t`, `edgeFaceList`, read with `facesOf(edge)`), edges per face; `edgeCount()` returns the edge count as `Index`, so edge loops run with `Index`. |
| `CornerFans.h/.cpp` | `cornerFans(mesh, table)`: a fan id per corner `3 f + k` (the fan's smallest corner); corners at one vertex share a fan when joined across edges with exactly two faces. Used by `findNonManifoldVertices` and `buildMesh`. |
| `SeamCut.h/.cpp` | `CutSeam {original, copy}` (the faces on one side of a cut edge use `original`, the other side `copy`, at the same positions; one end may be the same in both when only the other end was split) and `SeamCutter`, which keeps the faces per vertex up to date while it splits vertices: `fan(vertex, start, blocked)` (faces reachable around the vertex from the start faces across edges with exactly two faces, never into a blocked face; `blocked` sorted), `splitVertex` (gives that fan a new copy), `cutEdge` (both ends). Per-face stamps and the shorter of the two vertices' face lists keep it linear in the fan size. |

### `geom/io/`: readers and writers

Readers take the file's bytes (`std::span<const std::byte>`), never a path, so the same code runs in the
browser; text is read as `char` over the bytes without a copy. Errors come back as `ReadError`, never as
exceptions or crashes, also for truncated or garbage input.

| File | Role |
|---|---|
| `ReadError.h/.cpp` | The error type shared by every reader: `ReadError {kind, offset, line}` (byte offset; 1-based line for text, 0 for binary), `ReadErrorKind` = `Empty` (no bytes; STL only, an empty OBJ or MTL is a valid empty result), `Truncated`, `TrailingData`, `UnexpectedToken`, `InvalidNumber`, `UnexpectedEnd`, `TooManyElements` (vertices or faces beyond `fitsMeshIds`, or more OBJ material names than an `Index` counts), `InvalidIndex` (not a non-zero integer of at most 64 bits, or a malformed OBJ corner), `IndexOutOfRange` (refers to no element, or beyond the 32-bit `Index`). `describe(error)` gives e.g. `"truncated at byte 650"` or `"invalid number at line 7"` (the line when there is one). |
| `TextScanner.h/.cpp` | Shared text tools (STL, OBJ, MTL): `TextScanner` splits at ASCII whitespace (space, `\t`, `\r`, `\n`, `\v`, `\f`, so LF and CRLF work), counts lines at `\n` (lines end at `\n` only: CR-only line ends aren't supported, a lone CR is whitespace), `next()` (empty at the end), `skipLine()`, `onlyControlLeft()` (only whitespace and control bytes below 0x20 or 0x7F left, for STL's Ctrl-Z/NUL padding), `offset()`/`line()` of the last word (at the end: the text size and the last line with content). A UTF-8 BOM (`EF BB BF`, `cUtf8Bom`) in the first three bytes is skipped in both modes; offsets still count it, a BOM anywhere else or a partial one is data. Line mode for OBJ/MTL: `nextLine()` → `std::optional<TextLine {text, offset, line}>`, the next statement that isn't blank (line break removed; a physical line whose first non-whitespace character is `#` is a whole-line comment and skipped, and never continues even after a backslash; a `#` later on a line is text the readers interpret; a backslash as the last non-whitespace character of a line joins the next physical line whatever it holds, the backslash becoming a space; a statement that would start with `#` after blank continued lines is skipped too; joined statements live in a scanner-owned buffer until the next call, plain ones are views into the bytes); `locate(part)` → `TextLocation {offset, line}` of a view into the last statement, exact also inside joined lines. `LineWords(text)` walks one statement: `next()` (an empty view at the end, pointing at the end, or at a word starting with `#`, pointing at the `#`, which stays unconsumed: number data ends at a trailing comment, `v 1 2 3 # note`; a `#` inside a word such as `3#x` is part of it), `rest()` (the trimmed remainder, inner whitespace and `#` kept, for names and paths: `usemtl Material #1`), `atEnd()` (only whitespace or a trailing comment left). `isAsciiSpace`, `equalsIgnoringCase(word, keyword)` (ASCII letters only, no locale). `parseScalar(word)` → `std::optional<Scalar>`: `std::from_chars` (locale independent), one leading `+` stripped, the whole word must be read (`"1,5"`, `"1.#QNAN"` fail), `nan`/`inf`/`infinity` accepted, out of the double range (`1e400`, `1e-400`) fails, because libstdc++ and libc++ disagree on the value. `parseFloat32(word)` → `std::optional<float>` accepts and rejects the same words but rounds the text once to the nearest float32 with `std::from_chars(float)` (through a double, `"7.038531e-26"` would round twice and miss by one ulp); beyond the float range it gives ±inf, below the smallest subnormal ±0 (decided from the double, as libstdc++ and libc++ write different values there). STL uses `parseFloat32` for vertices; OBJ uses `parseScalar`. |
| `Stl.h/.cpp` | `detectStlFormat(bytes)` → `StlFormat {Ascii, Binary}`: binary when the size is exactly 84 + 50 n (n = little-endian count at byte 80, computed in `uint64_t`, as `size_t` is 32-bit in wasm32), even if the header starts with `solid`; else ASCII when the text starts with `solid` (any case) after an optional UTF-8 BOM and whitespace; else binary. `readStl(bytes)` → `std::expected<IndexedMesh, ReadError>`: a **triangle soup**, face f = positions 3f, 3f+1, 3f+2 in file order (welding is `repair()`'s job); stored normals and attributes are skipped, NaN/inf coordinates kept; ASCII coordinates are read as float32 (`parseFloat32`) as the STL format defines, so ASCII and binary give the same mesh for the same data. Binary is strict: shorter than 84 + 50 n → `Truncated` (offset = size), longer → `TrailingData` (offset = 84 + 50 n); it reserves only after that check. ASCII: keywords in any case, several `solid` blocks appended, the names after `solid`/`endsolid` are the rest of the line (not compared; so a whole ASCII STL on one line isn't supported), the facet normal's three words aren't parsed, exactly three `vertex` lines, a missing `endsolid` → `UnexpectedEnd`; after the last `endsolid` line only whitespace and control bytes (below 0x20, 0x7F: Ctrl-Z, NUL padding) may follow, any other word there → `UnexpectedToken`. `writeStl(mesh, format = Binary)` → `std::optional<std::vector<std::byte>>` (`std::nullopt` for a bad index or more than 2^32 − 1 faces): every face's corners written out as float32, normals = `triangleNormal()` of the float32 positions (zero for a degenerate face), so `writeStl(readStl(f))` gives back the bytes of any `f` it wrote; binary header `"NACad binary STL"` zero-padded (never starts with `solid`), attribute 0; ASCII `solid NACad` ... `endsolid NACad` with the shortest `std::to_chars` text of each float32 value, so the bytes are the same natively and in wasm. Either format read back gives `double(float(x))`. |
| `Obj.h/.cpp` | `readObj(bytes)` → `std::expected<ObjData, ReadError>`; `ObjData {mesh, texCoords (Vec2 u, v), normals (as written), cornerTexCoords, cornerNormals (per triangle corner, `cInvalidIndex` when absent, also when the file has no vt/vn), faceMaterials (per triangle, `cInvalidIndex` before the first `usemtl`), materialNames (first-`usemtl` order), materialLibraries}`, `==` compares values; corner and face arrays are always parallel to `mesh.triangles`. Reads `v`, `vt`, `vn`, `f`, `usemtl`, `mtllib` in any case and skips every other line (`o`, `g`, `s`, `l`, `p`, curves, unknown words); statements come from `TextScanner::nextLine()` (whole-line comments, continuations, CRLF, a leading UTF-8 BOM); in `v`, `vt`, `vn`, `f` a word starting with `#` ends the data (`v 1 2 3 # note`, `f 1 2 3 #x`), a `#` inside a word makes it a bad number or index (`3#x`). Entries keep the file's numbering, no welding. Numbers are doubles (`parseScalar`): `v` at least 3 (more, e.g. w or a colour, must be numbers and are dropped), `vt` 1–3 kept as (u, v) with v = 0 when missing, `vn` exactly 3. Corners `v`, `v/vt`, `v//vn`, `v/vt/vn`, mixed within a face; indices are `std::from_chars` `int64` with one optional `+`; negative = relative to the entries read so far (checked at once), positive may refer forward (checked after the last line, at the reference's offset; errors found while reading come first); a 1-based index above 4294967295 (0-based ≥ `cInvalidIndex`) fails at once. Polygons become the fan (c0, ck, ck+1) with every corner's vt/vn and the face's material; repeated corners stay (`repair()` drops degenerate faces). `usemtl` / `mtllib` take the trimmed rest of the line as one name, `#` included (`usemtl Material #1`, `mtllib a#b.mtl`; a backslash at a line end always continues the line, even after another one: `usemtl a\\` before a blank line or the end gives the name `a\`, which `writeObj` refuses). An empty file or one without data gives an empty `ObjData`. Errors: missing number/corner/name → `UnexpectedEnd` (at the statement's end or its trailing `#` comment), bad number → `InvalidNumber`, extra words after `vt`/`vn` → `UnexpectedToken`, malformed corner (at the word) or index not a non-zero 64-bit integer (at the number) → `InvalidIndex`, dangling index → `IndexOutOfRange`, beyond `fitsMeshIds` → `TooManyElements`; every error has the exact offset and line, also on continued lines. `writeObj(ObjData)` / `writeObj(IndexedMesh)` → `std::optional<std::vector<std::byte>>`: `# NACad`, `mtllib` lines, every `v`, `vt`, `vn` (unused ones too), then `f` lines with 1-based indices in the shortest form per corner and `usemtl` whenever the material changes (names no face uses yet get their `usemtl` line in order, so `materialNames` round-trips); numbers are the shortest `std::to_chars` double text (non-finite ones as `nan`, `-nan`, `inf`, `-inf`), LF, so `readObj(writeObj(d))` gives `d` back bit for bit (except a NaN's sign and payload) and the text is the same natively and in wasm. `std::nullopt` for an out-of-range index, wrong array lengths, a face without a material after one with a material, a duplicate material name, or a name that is empty, has leading/trailing whitespace or a line break, or ends with a backslash (`#` is fine, it reads back as part of the name). The `IndexedMesh` overload writes only `v` and `f`. |
| `Mtl.h/.cpp` | `readMtl(bytes)` → `std::expected<std::vector<ObjMaterial>, ReadError>`: the materials in file order (an empty file or one without data gives none). `ObjMaterial {name, ambient (Ka, default 0), diffuse (Kd, 1), specular (Ks, 0), emission (Ke, 0), shininess (Ns, 0), opacity (d, else 1 − Tr, 1), illumination (illum, 0), ambientMap, diffuseMap, specularMap, emissionMap, shininessMap, opacityMap, bumpMap}`; `TextureMap {path, options}` (empty path = none), `TextureMapOptions {bumpMultiplier (-bm, 1), offset (-o, 0 0 0), scale (-s, 1 1 1), clamp (-clamp, off)}`; all three compare with `==`. Values are kept as written (colours and opacity aren't clamped). Reads `newmtl`, `Ka`, `Kd`, `Ks`, `Ke`, `Ns`, `d`, `Tr`, `illum`, `map_Ka`, `map_Kd`, `map_Ks`, `map_Ke`, `map_Ns`, `map_d`, `map_Bump` / `bump` in any case; skips `Ni`, `disp`, `decal`, `refl`, PBR keys (`Pr`, `Pm`, `norm`, ...) and any unknown key, also before the first `newmtl`; statements come from `TextScanner::nextLine()` (whole-line comments, continuations, CRLF, a leading UTF-8 BOM); in colours, `Ns`, `d`, `Tr`, `illum` and option values a word starting with `#` ends the data (`Kd 1 1 1 # red`). `newmtl` takes the trimmed rest of the line as the name, `#` included (`newmtl Material #1`); a repeated name keeps the first material (the later block is still read and checked, then dropped). Colours take 1 number (grey) or 3; `spectral` and `xyz` forms are skipped (the value doesn't change). `Ns`, `d` (optionally `d -halo factor`, `-halo` dropped) and `Tr` take one number (`d` wins: `Tr` sets opacity = 1 − Tr only while the block has no `d` line, in either order), `illum` one `int`. Map lines: options first, each with its spec value count (`-blendu`, `-blendv`, `-clamp`, `-cc` on/off; `-boost`, `-texres`, `-bm` one number; `-mm` two; `-o`, `-s`, `-t` one to three, following words taken while they are numbers, missing ones at their defaults; `-imfchan r/g/b/m/l/z`; `-type sphere/cube_*`; names and words in any case); `-bm`, `-o`, `-s`, `-clamp` are kept, the others checked and dropped; then the path = the trimmed rest of the line as written (inner spaces, backslashes, absolute paths and `#` kept, `map_Kd tex#1.png`; the viewer resolves it relative to the `.mtl` file). A later line of the same key replaces the earlier value. Errors at the exact offset and line: a known key before the first `newmtl`, extra words, an unknown option (any word starting with `-` where an option may stand, so a path can't start with `-`), a bad on/off, channel or type word → `UnexpectedToken`; a missing name, value or path → `UnexpectedEnd`; a bad number or a non-`int` `illum` → `InvalidNumber`. `matchMaterials(names, materials)` → per name the index of the first material with exactly that name, `cInvalidIndex` when none; used with `ObjData::materialNames`, so a triangle's material is `materials[match[faceMaterials[t]]]` when both indices are valid, and the viewer draws the rest with its default material. |
| `FileBytes.h/.cpp` | `readFileBytes(path)` → `std::expected<std::vector<std::byte>, std::error_code>`: the whole regular file, through the `std::error_code` overloads of `std::filesystem` and a non-throwing `std::ifstream`; a missing file or a directory gives an error. |

### `geom/mesh/`: the half-edge mesh

| File | Role |
|---|---|
| `MeshIds.h/.cpp` | `Id<Tag>` (an `Index` that default-constructs to invalid = `cInvalidIndex`, compares, hashes) and `VertexId`, `HalfedgeId`, `EdgeId`, `FaceId`; `operator<<` prints `v3`, `h7`, `e2`, `f0` (`v-` when invalid), which doctest uses in failure messages. |
| `Mesh.h/.cpp` | The half-edge `Mesh` of triangles: a value type with read-only topology (`to`, `from`, `next`, `prev`, `face`, `halfedge(v / f / e, side)`, `isBoundary`, `isIsolated`) and mutable positions. Face queries as fixed arrays in one corner order (corner k = `from(faceHalfedges(f)[k])`, `halfedge(f)` first): `faceHalfedges`, `faceVertices`, `faceNeighbours` (neighbour k across half-edge k, invalid across a boundary edge). Elements and rings are ranges (`MeshRanges.h`): `vertices()`, `halfedges()`, `edges()`, `faces()`, and per vertex `halfedgesAround(v)` (outgoing), `verticesAround(v)`, `edgesAround(v)`, `facesAround(v)`, plus `valence(v)`; there is no other iterator API. Half-edges come in pairs: `opposite(h) = h ^ 1`, `edge(h) = h >> 1`. Per half-edge one 16-byte `{to, next, prev, face}`; a boundary half-edge has no face and boundary half-edges are linked into loops; a boundary vertex's `halfedge(v)` is its outgoing boundary half-edge (so `isBoundary(v)` is O(1)); an isolated vertex has none. Only `buildMesh()` creates a non-empty mesh: it is the one friend function, computes the links in local arrays and moves them in through the private constructor (the public default constructor gives an empty, valid mesh); the test-only friend `MeshTestAccess` overwrites single links and deletion flags. Accessors assert valid ids in range. **Deletion** only flags (`std::uint8_t` per vertex, edge, face; a half-edge is deleted with its edge): `isDeleted(v / h / e / f)`, `hasGarbage()`; `vertexCount()` (and half-edge/edge/face) counts live elements, `vertexSlotCount()` (...) the stored slots, which bound ids and scratch arrays; the element ranges skip deleted slots, and live elements never refer to deleted ones. `deleteFaces(span<const FaceId>)` / `deleteFace(f)` → `DeleteResult {splitOrigin}`: the batch is sorted and deduplicated (the result doesn't depend on its order; repeats and already deleted faces are skipped), faces are flagged, edges left without a face and vertices left without an edge are flagged too (vertices isolated before stay), and each touched vertex is relinked from its old rotation: every fan's incoming boundary half-edge is linked to its outgoing one, so each fan is its own rotation. A vertex with several fans is then split once: the fan with the lowest face keeps it, every other fan gets an appended copy (same position, vertex properties copied), in vertex order, then by lowest face; `splitOrigin[k]` = original of copy k. Deterministic, O((B + ring sizes) · log B) for a batch of B faces (arrays grow geometrically, so deleting one face per call stays cheap), and `validate()` passes afterwards (checked by the tests; not asserted, as it is O(n)). `garbageCollect()` → `GarbageMaps {vertex, edge, face}` (old → new, invalid when removed; `halfedge(h)` = `2 edge[h / 2] + (h & 1)`) compacts links, positions, flags and every property stably. **Properties** (`MeshProperties.h`): `addVertexProperty<T>(name, init)` → `std::optional<VertexProperty<T>>` (empty when the name is taken for that kind), `findVertexProperty<T>(name)` (empty when missing or of another type), `hasProperty(handle)`, `removeProperty(handle)`, `vertexPropertyNames()` (in add order), values through `mesh.property(handle)[v]` (a `PropertyView`, const for a const mesh; refused for a temporary mesh, the `&&` overloads are deleted); the same for half-edges, edges, faces. Handles are checked in every build by slot and type: for a default-constructed handle, a removed property or a slot holding another type (e.g. a handle from another mesh) `hasProperty` is false, `removeProperty` does nothing and `property` gives an empty view. Deletion plans first, then reserves every array it grows (all property columns before any grows), then relinks; the code neither throws nor catches, and an allocation failure is not recovered from, but a failed reservation happens before any change. A moved-from mesh is empty and valid. Positions stay a fixed member. |
| `MeshProperties.h/.cpp` | `PropertyArrays`, one per element kind in `Mesh`: named, type-erased columns (`std::vector<T>`) as long as the kind's slot count, deep-copied with the mesh (so `Mesh` keeps the rule of zero), appended by bowtie copies, compacted by `garbageCollect()`, untouched by deletion. A handle `Property<Tag, T>` (`VertexProperty<T>`, ...) is the column's slot number, valid on copies and after `garbageCollect()`; a removed column leaves an empty slot that is never reused, and lookup by name is linear (properties are few and long-lived); a handle is checked by slot and type in every build (`PropertyArrays::has`). `T` must satisfy `PropertyValue` (a copyable object type, not `bool`: use `std::uint8_t`). A `PropertyView` points into the column, so anything that adds or removes slots or removes the property leaves it dangling. |
| `MeshRanges.h` | `ElementRange<IdT>` (the live ids in order, skipping deleted slots) and the circulator `VertexRing<IdT>` (holds a `const Mesh*`, so the mesh must outlive it): forward, const-iterable, borrowed views ended by `std::default_sentinel`, so `std::ranges::to`, `std::views::transform` and range-for work. Both hold a `const Mesh*`, so neither can be taken from a temporary `Mesh` (the `const&&` overloads are deleted). Rings turn **counter-clockwise**, `h -> opposite(prev(h))`, from `halfedge(v)`, so a boundary vertex starts with its outgoing boundary half-edge (the ring starts at `to(halfedge(v))`); an isolated vertex gives an empty ring. `facesAround(v)` skips the boundary gap: a boundary vertex yields `valence(v) - 1` faces. Expects a mesh that passes `validate()`. No `std::views::filter` inside (it isn't const-iterable). |
| `MeshBuild.h/.cpp` | `buildMesh(IndexedMesh)` (by value: the positions move into the mesh, so a mesh passed with `std::move` is consumed even when the build fails) → `std::expected<MeshBuild {mesh, splitOrigin}, BuildError {kind, face, otherFace}>`. Rejects, in this order: `TooManyElements` (ids must fit `Index`, see `fitsMeshIds`), per face `InvalidIndex` then `RepeatedIndex`, then per edge (table order) `NonManifoldEdge` (3+ faces: third and first face) or `InconsistentOrientation` (two faces running the same way: second and first face). Mesh edge `e` is `buildEdgeTable` edge `e`; half-edge `2e` lies in the edge's first face, `2e + 1` in its second face or on the boundary. Every bowtie vertex is split by corner fans: the first fan in corner order keeps the vertex, every further one gets a copy appended (same position), `splitOrigin[k]` = original of copy `k`. Non-finite positions are accepted. `toIndexedMesh(mesh)` gives back the faces in id order (corner 0 = `from(halfedge(f))`), so it round-trips a mesh without bowties; only live elements are written, numbered as `garbageCollect()` would number them (so with garbage triangle k isn't `FaceId(k)`: call `garbageCollect()` first if you need ids to match); `std::nullopt` when a face loop isn't a triangle. |
| `MeshValidate.h/.cpp` | `validate(mesh)` → `std::expected<void, ValidationError {kind, element}>`, checks the live elements only (deleted ones' own links are skipped) and returns the first violation in this order: ids out of range (half-edge links, face half-edge, vertex half-edge), a live element referring to a deleted one (`HalfedgeLinkDeleted`, `FaceHalfedgeDeleted`, `VertexHalfedgeDeleted`), next/prev mismatch, loop not connected, mixed-face loop, self-loop edge, edge without faces, wrong face half-edge, not a triangle, wrong vertex half-edge, boundary vertex with an interior `halfedge(v)`, vertex with more than one fan (a counter-clockwise rotation `opposite(prev(h))`, bounded by the out-degree so corrupt links can't loop, that misses outgoing half-edges, or more than one outgoing boundary half-edge, which crossed boundary links could otherwise hide). O(H + V + F), no hashing. `describe(error)` gives e.g. `"next/prev mismatch at h12"`. `buildMesh` asserts it in debug builds. |
| `MeshTopology.h/.cpp` | `isolatedVertexCount`, `eulerCharacteristic` (the surface's χ = (V − isolated) − E + F), `boundaryLoopCount`, `componentCount` (pieces with faces; isolated vertices don't count); all over the live elements. |

**Property lifetime rule.** Properties are only for long-lived data that must survive edits, garbage
collection and copies (a selection, ROI/handle masks, maybe cached normals). Algorithm scratch data goes in
local `std::vector`s sized `vertexSlotCount()` (or the other slot counts). Whoever adds a property removes it
with `removeProperty()`; a scoped (RAII) handle that does this automatically is planned for roadmap days 16
and 18. Hold handles, never pointers or references into the values.

### `geom/repair/`: the repair pipeline (`Geom::Repair`)

| File | Role |
|---|---|
| `Repair.h/.cpp` | `repair(IndexedMesh, Repair::Options)` → `std::expected<Repair::Result, Repair::Failure>` and the read-only `analyze(mesh, options)` → the same report. Runs the steps below in a fixed order (see *Repair pipeline*). `Result` = repaired `mesh`, `report`, `vertexMap` (input vertex → output, `cInvalidIndex` if removed), `faceMap` (output face → input face), `faceFlipped` (per output face, corners 1 and 2 swapped). `Report` = counts of every step, the weld epsilon used (0 when `weld` merged exactly), sorted `nonManifoldEdges` (the edges that had 3+ faces and were cut down to at most two, in the indices of the vertices that kept the originals) / `nonManifoldVertices` and the `cutSeams`, all in output indices. `Failure` carries an `Error` (`TooManyElements`, checked first, or `TooManyCorruptFaces`) and the corrupt-face counts (0 for `TooManyElements`). |
| `CorruptFaces.h/.cpp` | `dropCorruptFaces`: drops faces with an out-of-range index or a NaN/infinite corner, counted per reason (bad index wins). |
| `Weld.h/.cpp` | `weld(mesh, epsilon)`: hash grid (cells a hair over epsilon, relative to the minimum of the box of the vertices faces use, 27 cells searched); each vertex joins the earliest kept vertex within epsilon (distance ≤ eps), kept vertices stay in input order at their exact positions. eps ≤ 0, or a used-vertex box wider than 2^62 cells, merges bit-identical positions only (−0.0 = +0.0); an unused vertex outside the int64 cell range merges with bit-identical ones only, so an outlier can't disable the grid; NaN/inf positions are never merged. `WeldResult::usedGrid` tells whether the grid was used (false for the exact fallbacks). |
| `FaceCleanup.h/.cpp` | `removeDegenerateFaces` (repeated index dropped; exactly-zero-area faces kept and counted), `removeDuplicateFaces` (same three vertices: one winding → keep the first, both windings → drop all), `removeUnreferencedVertices` (renumbers in first-use order). |
| `Manifold.h/.cpp` | `cutNonManifoldEdges`: the faces of an edge (a, b) with 3+ faces are grouped into sheets (faces joined around a or b across edges with exactly two faces). A sheet holding 3+ faces of the edge is regrouped by its fans around a alone; a fan never crosses the edge, so it holds at most two of them (its ends). A group with a single face on the edge pairs with the next such group running the opposite way. The unit with the lowest face keeps the edge; one other unit per pass gets a copy of a (whole fans, so nothing is torn) and a copy of b when its fans around b hold no other face of the edge, then the groups are recomputed (a cut can join fans elsewhere), until the edge has at most two faces; each pass scans the edge's faces and the fans around a and b, so the worst case is quadratic in the number of faces on one edge. Afterwards **every edge has at most two faces** (asserted) and no edge with exactly two faces has been torn. Seams are read off the result: every output edge that comes from the same input edge as an earlier one is one `CutSeam` (also when a cut of one edge moved faces off another 3+-face edge); a seam may keep one end. `countNonManifoldEdges` counts edges with 3+ faces. `findNonManifoldVertices`: more than one fan across edges with exactly two faces (bowties). |
| `Orientation.h/.cpp` | `orient(mesh, OrientationPolicy, insideOutVolumeRatio)` (expects at most two faces per edge, asserted): BFS per piece from its first face across two-face edges; edges where the walk contradicts itself (Möbius) are cut per vertex: around each of their vertices the faces split into fans (cut edges and edges without exactly two faces are borders), the bordering fan with the lowest face keeps the vertex and every other bordering fan gets one copy. Edges with exactly two faces that don't contradict always join their fans, so only the contradicting edges open (two boundary edges per recorded seam), with the fewest new vertices. `Outward` then flips a piece whose signed volume from its box centre is below −ratio × its box volume. This applies to open pieces too, by design: a curved patch wound towards its concave side is flipped. `AsInFile` never flips a whole piece. |

### Repair pipeline

`Geom::Repair::repair()` first fails with `Repair::Error::TooManyElements` when the input breaks
`fitsMeshIds` (too many vertices or faces for the ids of the half-edge `Mesh`), then runs: `dropCorruptFaces`
(fails with `Repair::Error::TooManyCorruptFaces` when more than `maxCorruptFaceRatio` of the faces are
corrupt) → `weld` → `removeDegenerateFaces` → `removeDuplicateFaces` → `cutNonManifoldEdges` → `orient` →
`findNonManifoldVertices` (report only; `buildMesh()` splits the bowties) → `removeUnreferencedVertices`,
then composes the per-step maps. It fails only on corrupt or oversized data, never because of the mesh's
shape. The size limit is checked on the input only: in theory the seam copies could push `buildMesh()` of the
output over it (about 4G elements). The output has at most two faces per edge (asserted in debug builds; the
tests check it with `countNonManifoldEdges`). The copies the two cutting steps make are not in `vertexMap`:
an input vertex maps to the output vertex it kept, and the copies are listed in `report.cutSeams` only
(non-manifold seams first, then orientation seams; every seam vertex is used by a face, which `repair()`
asserts).

| `Repair::Options` | Default | Effect |
|---|---|---|
| `weldEpsilon` | empty | Absolute weld distance; empty = `cRelativeWeldEpsilon` (1e-6) × the box diagonal of the vertices faces use (unused outliers don't inflate it). ≤ 0 (or NaN) means exact merging; that, and the fallback for a grid too fine for int64 cells, is reported as 0. |
| `maxCorruptFaceRatio` | 0.01 | Corrupt faces allowed before failing, clamped to [0, 1] (NaN = 0): 0 rejects any, 1 never fails. Compared as an integer allowance, `floor(ratio × faces × (1 + 1e-12))`, so exactly 1% (or 29 of 100 at 0.29) passes. |
| `orientation` | `Outward` | `Outward` (may flip open pieces too, see `Orientation.h`) or `AsInFile` (only make neighbours agree). |
| `insideOutVolumeRatio` | 0.1 | `Outward` flips a piece when signed volume < −ratio × box volume. |

Determinism: output order comes only from loops over the input; hash maps are used for lookups only and
never iterated for output, ties are broken by index, and `-ffp-contract=off` keeps the floating point
identical, so the result is byte-identical natively and under Node (a test spells out the arrays). The
steps expect valid indices (`dropCorruptFaces` first); the cutting steps also expect no repeated index in
a face.

## Source map (`viewer/`, ~1.5k LOC)

Namespace `Viewer` (texture helpers in `Viewer::Utils`); `main()` is global. Sources are listed
explicitly in `viewer/CMakeLists.txt`, so add every new `.cpp` there.

### `viewer/core/`: the `nacad_viewer_core` library

A GL-free static library (C++23 + glm only), CMake alias `nacad::viewer_core`, included with the
prefix (`#include "core/Camera.h"`). Viewer logic that can be unit-tested goes here; its tests are in
`viewer/tests/` (`nacad_viewer_tests`).

| File | Role |
|---|---|
| `Camera.h/.cpp` | FPS-style `Camera` (yaw/pitch, pitch clamp ±89, FOV clamp 1–45, speed 2.5, mouse sensitivity 0.1). `resetView()` swaps with a default-constructed camera. Getters for position, front, up, yaw, pitch, FOV. |
| `Projection.h/.cpp` | `aspectRatio(width, height)` (returns `cDefaultAspectRatio` = 4/3 for an empty framebuffer, e.g. a minimised window) and `perspective(fovDeg, aspect)` (near 0.1, far 100). |
| `MouseLook.h/.cpp` | Turns cursor positions into offsets; `delta(x, y)` returns no delta on the first event, so the camera does not jump. `reset()` makes the next event a first event again; `App` calls it when interactive mode is toggled. |
| `AssetPaths.h/.cpp` | `findAssetRoot(exe, cwd, hasAssets)`: picks the asset folder from `<exe dir>/..`, `<exe dir>`, the CWD (fallback). The existence check is passed in, so tests don't touch the disk. On the web the executable path is empty and the CWD is `/`, so the root is `/`. |
| `ShaderSource.h/.cpp` | `ShaderDialect` (`Glsl330Core`, `GlslEs300`), `shaderHeader(dialect)` and `prepareShaderSource(src, dialect)`: replaces the first non-blank, non-`//` line if it is a `#version` directive with the dialect's header (or prepends the header, followed by `#line 1`, when there is none). Leading blank/comment lines stay above it; when the header is longer than one line, `#line N` restores the file's line numbers. A desktop file that starts with `#version 330 core` comes out byte-identical. |

### `viewer/app/`: the `NACad` executable (GL, GLFW, ImGui, assimp on the desktop)

Code under `__EMSCRIPTEN__` is the web build; everything else is unchanged on the desktop.

| File | Role |
|---|---|
| `main.cpp` | Entry point: `Viewer::App app; if (!app.init()) return 1; app.run();`. On the web `app` is `static`, because the browser keeps calling the main loop after `main()` has gone. |
| `GlApi.h` | The only place that includes the GL headers: `<GLES3/gl3.h>` on the web, `<glad/glad.h>` otherwise. App code includes `"GlApi.h"`, never glad directly. |
| `App.h/.cpp` | Owns all viewer state: window, `Camera`, `MouseLook`, timing, framebuffer size, light toggles and lights, materials, shader, cube `RenderMesh`, the backpack and spider `Model`s (the spider is ~200 units across, so it is scaled by 0.02), `interactiveMode_`. `init()` sets up GLFW, GLAD, the scene (`initScene_()`) and ImGui; `run()` loops over `frame_()` (input, `drawScene_()`, `drawImGui_()`). GLFW callbacks are free functions that get the `App*` from `glfwGetWindowUserPointer` and forward to `onFramebufferSize/onKey/onMouseMove/onScroll`. `setInteractiveMode(bool)` sets the mode, resets `MouseLook` and applies the cursor mode (the I key and, on the web, the pointer-lock change/error callbacks use it). The projection aspect comes from the framebuffer size. `shutdown()` (idempotent, also run by the destructor) frees the GL objects while the context is alive, then shuts down ImGui and GLFW. On the web: `run()` hands `frame_()` to `emscripten_set_main_loop_arg`, the context is ES 3.0 (WebGL2), ImGui uses `#version 300 es` and `ImGui_ImplGlfw_InstallEmscriptenCallbacks(window, "#canvas")` (the canvas follows the browser window size), the models are compiled out, and the app starts in interactive mode. The container material gets its `TextureData` only when the texture load returned a non-zero id. |
| `ShaderProgram.h/.cpp` | Defines the **core data types** (`TextureType`, `TextureData`, `Material`, `GlobalLight`, `PointLight`, `SpotLight`) and the move-only `ShaderProgram` class (destructor calls `glDeleteProgram`): compile/link through the `createShaderProgram(vs, fs)` factory (returns `std::optional`; each source goes through `prepareShaderSource` with `Glsl330Core`, or `GlslEs300` on the web) plus `setUniform` overloads for scalars, `vec3`, `mat4` and each struct. |
| `RenderMesh.h/.cpp` | `Vertex` (pos, normal, uv) and the move-only `RenderMesh` (owns VAO/VBO/EBO and frees them in its destructor, material, `modelTr_` + `localTr_`, `unsigned int` indices). `draw()` sets the transforms and material, draws, then calls `clearMaterial`. Also `createCubeRenderMesh()` (24 verts, 36 indices). The name `Mesh` is reserved for `Geom::Mesh`. |
| `Model.h/.cpp` | Loads a file with assimp (`Triangulate | FlipUVs`), walks the nodes recursively, turns each `aiMesh` into a `RenderMesh`, then packs every unique texture into **one** texture array (owned by the `Model`, which is move-only) and assigns per-mesh `Material`s. Every mesh is kept; one with no textures (or an out-of-range material index) gets the default color. `setModelTr(mat4)` applies a transform to all its meshes. |
| `Utils.h/.cpp` | `Utils::createTextureFromImages(set<path>)` loads the images with stb, normalises them to the max width/height/channels (resizing with `stbir_resize_uint8_linear`), uploads them as layers of a `GL_TEXTURE_2D_ARRAY` (sized internal format `GL_R8`/`GL_RG8`/`GL_RGB8`/`GL_RGBA8`, which WebGL2 requires, with the matching unsized external format) and returns `{textureId, path -> layerIndex}`. The caller owns the texture. |
| `../web/shell.html` | The page template for the web build (`--shell-file`): a full-window `<canvas id="canvas">`, `Module.print`/`printErr` routed to the browser console. |
| `stb_image.cpp` | The single translation unit that holds `STB_IMAGE_IMPLEMENTATION` and `STB_IMAGE_RESIZE2_IMPLEMENTATION`. Don't define these anywhere else. |

## Rendering architecture

- **Single shader** for everything: `shaders/shader.vs` + `shaders/shader.fs`. The files are written as
  `#version 330 core`; `ShaderProgram` runs them through `prepareShaderSource`, which on the web swaps
  that line for `#version 300 es` + `precision highp float/int/sampler2DArray` (and a `#line` so error
  line numbers still match the file). Keep the GLSL valid in both dialects (explicit `float(...)`
  conversions, no desktop-only built-ins). `shaderLightSource.fs`
  is currently unused, and the light cubes are drawn with the main shader using a solid `material.color`.
- Transform chain: `projectionTr * viewTr * modelTr * localTr * pos`.
- Lighting is Phong with one `globalLight` (directional, where `position` means −direction), `pointlights[4]`
  and one `spotLight` (a flashlight attached to the camera).
- **Texture model**: a material does not hold separate textures. It holds one texture-array id plus,
  for each `TextureType`, a list of layer indices. The fragment shader averages all the layers of each
  type. Emission scrolls with the `time` uniform and is masked where specular is present.
  `material.color` is added on top, so it should be black (0) for textured meshes.
- Uniform names are built as strings in C++ and **must match the GLSL exactly**:
  - `material.{diffuse,specular,emission}LayersIndices[i]` / `...LayersCount`, `material.shininess`, `material.color`
  - light fields use the misspelling `ambientIntence` / `diffuseIntence` / `specularIntence` on both
    sides. Rename both or neither.
  - the array is called `pointlights` (lowercase L).
  - `cPointLightsNumber` in `App.cpp` must equal `NR_POINT_LIGHTS` in `shader.fs`.
  - GLSL arrays hold at most 256 layer indices per type.
- Projection: `Viewer::perspective(camera FOV, Viewer::aspectRatio(framebuffer size))`, so resizing the
  window keeps proportions (the 1600×1200 start window gives 4:3).

## Controls

WASD move, Space/C up/down, mouse look, scroll zoom, F reset camera, G/P/Q toggle the
global/point/spot light, I toggle interactive mode (frees the cursor for ImGui), Esc quit. On the web
the app starts in interactive mode, I locks the pointer, and Esc releases it (back to interactive mode)
instead of quitting.

## Known quirks and pitfalls (verify before you rely on them)

- Meshes without textures render as flat unlit color, because `shader.fs` multiplies the lighting by
  the texture colors.
- The viewer compiles with `-Wall -Wextra -Wpedantic` (via `nacad_options`) and has no warnings; keep it
  that way (there is no `-Werror`).
- On GNOME Wayland, interactive window resizing drops to ~10 FPS and looks jerky (GLFW 3.4's Wayland
  resize handshake, not our rendering: the same build stays at 60 FPS under X11). Wayland is kept as the
  default on purpose; revisit after a GLFW update.
- The ImGui window holds placeholder text plus the FPS readout.
