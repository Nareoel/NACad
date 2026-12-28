# geom/io/: readers and writers

Read [geom/AGENTS.md](../AGENTS.md) first. What each format reader accepts and every error it gives is in its
header.

## Design

- **Bytes, not paths.** Readers take `std::span<const std::byte>`, so the same code runs in the browser. Only
  `readFileBytes()` touches the file system. Text is read as `char` over the bytes without a copy.
- **Bad input never crashes.** Truncated or garbage input gives a `ReadError` with the exact offset (and line,
  for text), never an exception. Allocate for a declared element count only after checking it against the size
  of the data.
- **Readers don't clean up.** No welding, no dropped faces: STL stays a soup, OBJ keeps the file's numbering.
  That is `repair()`'s job.
- **STL is float32, OBJ is double.** The STL format defines float32, so ASCII coordinates go through
  `parseFloat32()` and both STL formats give the same mesh. OBJ text has no such limit and uses
  `parseScalar()`.
- **`std::from_chars` differs between libstdc++ and libc++ for out-of-range values.** Always parse
  floating-point numbers with `parseScalar()` / `parseFloat32()`, which handle it.
- **Round trips.** `writeStl(readStl(f))` gives back the bytes of any `f` that the same build's `writeStl()`
  wrote in the same format. `readObj(writeObj(d))` gives `d` back bit for bit (except a NaN's sign and
  payload); `writeObj()` refuses data that wouldn't read back the same. A change to a reader or writer must
  keep this.
- **`#` in OBJ and MTL**: `TextScanner::nextLine()` skips whole-line comments. Later on a line, number data
  ends at a word starting with `#` (`LineWords::next()`), while names and paths keep it (`LineWords::rest()`).

## Files

| File | Role |
|---|---|
| `ReadError.h/.cpp` | The error type shared by every reader, and its text. |
| `TextScanner.h/.cpp` | Shared text tools: words, statements and their locations, number parsing. STL reads words with `next()`, OBJ and MTL read statements with `nextLine()` and `LineWords`. |
| `Stl.h/.cpp` | Format detection, `readStl()`, `writeStl()` (binary and ASCII). |
| `Obj.h/.cpp` | `readObj()` into `ObjData` (mesh, corner attributes, materials by name), `writeObj()`. |
| `Mtl.h/.cpp` | `readMtl()` into `ObjMaterial`s, `matchMaterials()` for the names of an `ObjData`. |
| `FileBytes.h/.cpp` | `readFileBytes()`: a whole file, with `std::error_code` errors. |

## Tests (`geom/tests/io/`)

Test data is written by hand, without our writers, so a writer bug can't hide a reader bug.

- `IoTestUtil.h`: `bytesOf(text)` and `textOf(bytes)`.
- `StlSamples.h`: the builder `binaryStl(header, faces, declaredCount, extraBytes)`, a one-triangle file
  written byte by byte (134 bytes) and an ASCII sample.
- `ObjSamples.h`: a textured box of quads with two materials, relative indices, mixed corner forms (CRLF,
  tabs, upper case, a continued line) and forward references.
- `MtlSamples.h`: an exporter-style file (every classic key, a repeated name, skipped keys) and one with map
  options, CRLF, upper case and a continued line.
- `ObjSamples::cAll` and `MtlSamples::cAll` list the samples for the prefix and mutation tests; add new
  samples there.
