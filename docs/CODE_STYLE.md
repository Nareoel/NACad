# NACad code style

Two tools enforce these rules, and this document covers what they can't:

- **`.clang-format`** handles layout: Google base, 4-space indent, 110 columns, `SortIncludes: false`.
  Format every file you touch.
- **`.clang-tidy`** checks naming (`readability-identifier-naming`). Editors with clangd show its
  warnings while you type. From the terminal, run `clang-tidy -p <build-dir> <files>`. The build dir
  needs a `compile_commands.json`, so configure it with `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON`.

Rules marked *(manual)* can't be checked by clang-tidy, so they're checked in review.

## Naming

| Element | Rule | Example |
|---|---|---|
| Files *(manual)* | PascalCase, named after the main class, `.h` / `.cpp` | `ShaderProgram.h`, `Camera.cpp` |
| Classes, structs, enums | PascalCase | `Camera`, `PointLight`, `TextureType` |
| Enum values | PascalCase, always `enum class` | `TextureType::Diffuse`, `Camera::MovementType::Forward` |
| Type aliases | `using`, PascalCase | `using TextureID = unsigned int;` |
| Functions and methods | lowerCamelCase | `setModelTr()`, `processKeyboard()` |
| Private / protected methods | lowerCamelCase + trailing `_` | `init_()`, `processNode_()` |
| Private / protected data members | lowerCamelCase + trailing `_` | `position_`, `modelTr_`, `vao_` |
| Public struct fields | lowerCamelCase, no suffix | `shininess`, `ambientIntence` |
| Variables and parameters | lowerCamelCase | `deltaTime`, `filePath` |
| Constants (global, namespace-scope and `constexpr`) | `c` + PascalCase | `cPointLightsNumber`, `cDefaultColor`, `cSensitivity` |
| File-local helper functions *(manual)* | in an anonymous namespace, `s` + PascalCase | `sLoadImage()`, `sSetupImGui()` |
| Namespaces | PascalCase (exception: the alias `namespace fs = std::filesystem;`) | `Utils` |
| Macros | UPPER_CASE (avoid macros where possible) | `GLFW_INCLUDE_NONE` |

Abbreviations *(manual)*: `Tr` means transform (`localTr_`, `projectionTr`). Spell other words in full.

## Files and headers

- Every header starts with `#pragma once`.
- Include order in a `.cpp`: its own header first, then other project headers, then third-party and
  standard headers. In a header: standard, then third-party, then project headers. Includes aren't
  sorted automatically, so keep this order by hand.
- File-local helpers and constants go in an anonymous namespace (`namespace { ... }  // namespace`),
  never `static`.

## C++ usage

- Initialise members with default member initializers in braces: `double yaw_{-90.0};`.
- Functions that can fail return `std::optional` when the caller doesn't need the reason (see
  `ShaderProgram::createShaderProgram`), and `std::expected` when it does.
- No exceptions: errors go through `std::optional` / `std::expected`. Code doesn't throw or catch, and an
  allocation failure (`std::bad_alloc`) is not handled. Use the `std::error_code` overloads of
  `std::filesystem`. Tests are the exception: doctest's `REQUIRE` throws, which is why the web build keeps
  `-fexceptions`.
- Take parameters by `const&` when they aren't cheap to copy. Use `auto` when the type is obvious.
- Prefer range-based `for` and `std::ranges` / `std::views`.

## Comments

- **Comment sparingly.** Add a comment only when the code can't be understood without it: a non-obvious
  why, a math formula or paper reference, a workaround, an invariant the code relies on.
- Don't restate what the code says (`// increment i`, `// returns the version`), don't narrate steps,
  and don't leave commented-out code. Prefer clearer names over a comment.
- **Public declarations in headers** use Doxygen comments (`///`), see below. Everything else (private
  members, `.cpp` files, tests) uses `//` and starts in lowercase.

### Header comments (Doxygen)

A header comment is the contract: what a caller needs to use the declaration correctly. Headers are the
source of truth for it; the MD files link to them instead of repeating them.

- Start with a one-sentence summary ending in a period (a noun phrase is fine), then a blank `///` line before
  any details.
- Skip the comment when the name and type say enough (`vertexCount()`). Not everything needs one.
- Use `\param`, `\return` and `\pre` only for facts the signature doesn't show: units, ranges, ownership,
  special values, what the input must fulfil.
- List every error a caller can get, with its cause.
- Use a list for three or more parallel facts, and aim for at most 15 lines per comment.
- Explain how an algorithm works in the `.cpp`, unless callers depend on the outcome (for example, which
  vertex keeps its id).
- Use `///<` for short notes after a struct field or enum value.
- Put symbols such as `\n`, `#` or `<name>` in backticks: Doxygen reads them as commands or HTML.
- State each fact once.

```cpp
/// Cuts the mesh so that every edge has at most two faces.
///
/// An edge with exactly two faces is never torn.
///
/// \pre Indices are valid and no face repeats an index.
/// \return The cut mesh, the affected edges and one seam per edge split off.
NonManifoldCutResult cutNonManifoldEdges(IndexedMesh mesh);
```
