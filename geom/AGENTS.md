# geom/: the `nacad_geom` library

Read the root [AGENTS.md](../AGENTS.md) first.

A GL-free static library (pure C++23 + Eigen), CMake alias `nacad::geom`. The `NACad` executable links it but
doesn't use it yet. The headers hold the contracts; the folders `io/`, `mesh/` and `repair/` have their own
`AGENTS.md`.

## From a file to a Mesh

`file -> readFileBytes() -> readStl() / readObj() -> IndexedMesh -> Repair::repair() -> buildMesh() -> Mesh`

- Readers return the file's triangles as they are: unwelded, possibly broken. `repair()` fixes what it can,
  and `buildMesh()` rejects input that breaks `repair()`'s guarantees. `buildMesh()` splits the bowtie
  vertices that `repair()` only reports.
- `readObj()` gives an `ObjData` whose `mesh` is the `IndexedMesh`. A textured model also reads the files in
  `materialLibraries` with `readMtl()` and connects `materialNames` to them with `matchMaterials()`.

## Rules for the whole library

- **Folders** group sources by the data structure they work on. They only organise files: file names stay
  those of their main type, and each header sits next to its source.
- **Includes**: the include root is the repo root, so a header is included with the `geom/` prefix and its
  folder, `#include "geom/mesh/Mesh.h"`. This keeps it apart from the viewer's own headers (e.g.
  `core/Camera.h`).
- **Namespaces**: everything is in `Geom`, except the repair pipeline in `Geom::Repair`.
- **Keep results identical natively and in wasm**, byte for byte; tests spell out arrays and rely on it:
  - The order of any output comes only from loops over the input. Hash maps are for lookups and never iterated
    for output; ties are broken by index.
  - `nacad_geom` is compiled with `-ffp-contract=off` (GCC/Clang/Emscripten; MSVC doesn't contract by
    default), so no fused multiply-add adds further differences.
  - Numbers are read and written with `std::from_chars` / `std::to_chars`, never through the locale.
- **Known exceptions to that**, because Eigen vectorizes natively and `std::atan2` differs between math
  libraries:
  - `triangleNormal()` and `vertexNormals()` may differ in the last bits, so compare them with a tolerance.
    `writeStl()` stores such normals, so rarely one differs in its last float32 bit.
  - `repair()` may flip a piece differently when its signed volume is within rounding error of the threshold.
- **`size_t` is 32-bit in wasm32.** Compute sizes that come from file data or element counts in
  `std::uint64_t`, or so that they can't overflow. Fold a 64-bit hash whose high bits matter
  before cutting it to `size_t` (see `TriangleHash`).
- **Size limit**: ids are 32-bit. `fitsMeshIds()` is the one check for it, used by `readStl()`, `readObj()`,
  `repair()` and `buildMesh()`.
- **Tiny faces**: use `stableNorm()` / `stableNormalized()` on cross products; `norm()` underflows.

## core/: shared basics

| File | Role |
|---|---|
| `Version.h/.cpp` | The library version. |
| `Types.h` | `Scalar` (double), `Vec2`, `Vec3`, `Index`, `Triangle`, `cInvalidIndex`. |
| `BoundingBox.h/.cpp` | An axis-aligned box that reports zeros when empty. |
| `DisjointSets.h/.cpp` | Union-find with the smallest element as root, which keeps results deterministic. |

## indexed/: the triangle soup and tools on it

| File | Role |
|---|---|
| `IndexedMesh.h/.cpp` | `IndexedMesh {positions, triangles}` and checks on it: indices, finite positions, box, size limit. |
| `Normals.h/.cpp` | Face areas, face normals and vertex normals (area or angle weighted). |
| `EdgeTable.h/.cpp` | Every edge with its faces, in first-occurrence order. `buildMesh()` numbers its edges the same way. |
| `CornerFans.h/.cpp` | Groups the face corners around each vertex into fans. Finds bowties for `findNonManifoldVertices()` and `buildMesh()`. |
| `SeamCut.h/.cpp` | `SeamCutter` splits vertices one by one to open seams; `CutSeam` is a cut edge. Used by `cutNonManifoldEdges()`; `orient()` only shares `CutSeam`. |

A **fan** is a group of faces around one vertex that are joined across edges with exactly two faces. An edge
with one face, or with three or more, ends it. The repair steps and `buildMesh()` all rely on this.

`SeamCutter::fan()` marks faces with stamps, so a call doesn't clear a set. It looks up each edge's faces in
the shorter face list of the edge's two ends, so a walk costs more than its fan size when both ends of an edge
have many faces.

## Tests

`geom/tests/` mirrors the folders (`core/`, `indexed/`, `io/`, `mesh/`, `repair/`) and is on the include path
of `nacad_geom_tests`, so helpers are included as `"TestMeshes.h"` or `"repair/BrokenMeshes.h"`.

- `test_main.cpp` only holds the doctest main.
- `TestMeshes.h` builds the shared valid meshes: unit and regular tetrahedron, unit cube with a fan and with a
  symmetric triangulation, triangle strip, flat sheet.
- The helpers of `io/`, `mesh/` and `repair/` are described in the `AGENTS.md` of `geom/io/`, `geom/mesh/` and
  `geom/repair/`.
