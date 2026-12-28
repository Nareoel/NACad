# AGENTS.md

Guide for AI agents working in **NACad**, a C++23 / OpenGL 3.3 core 3D model viewer (planned editor),
built on the learnopengl.com approach. It also builds for the browser (Emscripten, WebGL2).

This file holds what applies everywhere. Each larger folder has its own `AGENTS.md`, see
[Repo map](#repo-map).

## Rules

- **Before you work in a folder, read its `AGENTS.md` and those of its parent folders.** Not every tool
  loads nested files by itself.
- **Workflow** (commit/PR message format, tests policy, secrets, gitleaks hook):
  [CONTRIBUTING.md](CONTRIBUTING.md).
- **Code style** (naming, files, C++ usage, comments): [docs/CODE_STYLE.md](docs/CODE_STYLE.md). Naming is
  checked by `.clang-tidy`, layout by `.clang-format`.
- **Headers hold the contracts** (inputs, results, errors). The `AGENTS.md` files hold the role of each file,
  design decisions, invariants and pitfalls, and don't repeat a header.
- **Keep code and docs in sync.** When you change a source or header file, update in the same commit every
  header comment and `AGENTS.md` that the change makes wrong or incomplete. When you change a rule or
  described behaviour in an MD file, check that the code and header comments still match it. If code and
  docs already disagree, find out which one is wrong; don't change code just to match the text. No doc
  update is needed when nothing described has changed.
- **`geom/` and `viewer/core/` stay GL-free**: no OpenGL, GLFW, ImGui or assimp.
- **CMake lists every source and test file explicitly**, nothing uses GLOB. Add new files to
  `geom/CMakeLists.txt` or `viewer/CMakeLists.txt`.
- **Tests must pass natively and under Node** (the web build).
- The build has no warnings; keep it that way (there is no `-Werror`).

## Repo map

| Path | Content | Read first |
|---|---|---|
| `geom/` | `nacad_geom`, the GL-free geometry library | [geom/AGENTS.md](geom/AGENTS.md) |
| `geom/core/`, `geom/indexed/` | shared basics; the triangle soup and tools on it | [geom/AGENTS.md](geom/AGENTS.md) |
| `geom/io/` | STL, OBJ and MTL readers and writers | [geom/io/AGENTS.md](geom/io/AGENTS.md) |
| `geom/mesh/` | the half-edge `Mesh` | [geom/mesh/AGENTS.md](geom/mesh/AGENTS.md) |
| `geom/repair/` | the repair pipeline | [geom/repair/AGENTS.md](geom/repair/AGENTS.md) |
| `geom/tests/<folder>/` | tests of `geom/<folder>/` | the `AGENTS.md` of the tested folder |
| `viewer/` | `nacad_viewer_core`, the `NACad` executable, their tests, the web page | [viewer/AGENTS.md](viewer/AGENTS.md) |
| `shaders/` | the GLSL files | [viewer/AGENTS.md](viewer/AGENTS.md) |
| `cmake/NacadOptions.cmake` | shared compile options, see [Dependencies](#dependencies-pinned-in-cmakeliststxt) | |
| `tools/setup-emsdk.sh` | installs the pinned Emscripten SDK | |
| `samples/` | local models and images, gitignored and empty in the repo, see [viewer/AGENTS.md](viewer/AGENTS.md#assets-and-samples) | |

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
- The executable is `<build>/bin/NACad` and runs from any folder: it finds its assets relative to itself, see
  [viewer/AGENTS.md](viewer/AGENTS.md#assets-and-samples). A POST_BUILD step copies `shaders/`, `samples/`
  and the assimp/glfw shared libs into `<build>/`.
- clangd and clang-tidy need a `compile_commands.json`: configure the build dir with
  `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON`.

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
- The Emscripten toolchain sets `CMAKE_CROSSCOMPILING_EMULATOR` to emsdk's `node`, which
  `doctest_discover_tests` and CTest use, so `ctest` runs the `.js` test binaries under Node. A tests-only
  web build (`-DNACAD_BUILD_VIEWER=OFF`) works as well.
- The page, its data files, the supported browsers and the differences from the desktop build:
  [viewer/AGENTS.md](viewer/AGENTS.md#web-build).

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

New test files go in `geom/tests/<folder>/test_<module>.cpp` (the folder of the module) or
`viewer/tests/test_<module>.cpp` (viewer core logic).

## Dependencies (pinned in CMakeLists.txt)

Compiler: a C++23 standard library is needed (GCC ≥ 12, Clang/libc++ ≥ 16, MSVC 2022 17.3+).

- **Always fetched:** GLM 1.0.1 (needed by `nacad_viewer_core`), Eigen 3.4.0 and (with tests) doctest
  v2.4.11. Eigen and doctest are download-only (`SOURCE_SUBDIR do-not-add`, so their own CMake never runs)
  and are exposed through our own INTERFACE targets `Eigen3::Eigen` and `doctest::doctest` with SYSTEM
  includes.
- **Viewer only:** glad v0.1.36, GLFW 3.4, assimp v5.3.1, stb (a pinned commit from before
  `stb_image_resize2.h` moved to `deprecated/`), Dear ImGui v1.92.0 (built as a local static lib with the
  glfw and opengl3 backends), nativefiledialog-extended v1.2.1 (linked but not used yet).
- **Web viewer:** only stb and Dear ImGui are fetched (ImGui built with `IMGUI_IMPL_OPENGL_ES3`); glad,
  assimp and nfd aren't used. GLFW is Emscripten's `contrib.glfw3` port: an INTERFACE target `glfw` carries
  `--use-port=contrib.glfw3` on compile and link, so `imgui_impl_glfw.cpp` sees
  `EMSCRIPTEN_USE_PORT_CONTRIB_GLFW3`. Emscripten builds everything static (`BUILD_SHARED_LIBS OFF`) with
  `-fexceptions`.

CMake helpers live in `cmake/NacadOptions.cmake`:

- `nacad_options`: warnings (`-Wall -Wextra -Wpedantic` / `/W4`), linked by every NACad target.
- `nacad_dev_options`: coverage and sanitizers, linked only by `nacad_geom`, `nacad_viewer_core` and their
  tests; native only.
- `nacad_test_options`: linked by the test executables. Empty natively; on the web it sets what they need to
  run under Node and report their exit code.
