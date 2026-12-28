# geom/mesh/: the half-edge mesh

Read [geom/AGENTS.md](../AGENTS.md) first. `Mesh.h` holds the contract of the mesh: links, boundary rules,
ids, deletion, properties.

## Invariants

- **`validate()` defines a correct mesh.** Every mesh `buildMesh()` returns passes it, and so does a mesh
  after `deleteFaces()` or `garbageCollect()`. Most functions expect it. `buildMesh()` and `garbageCollect()`
  assert it in debug builds; `deleteFaces()` doesn't, because it is linear in the whole mesh (the tests check
  it).
- **`buildMesh()` is the only way to a non-empty mesh.** It is a friend function that computes the links in
  local arrays and moves them in through the private constructor. The only other friend is the test helper
  `MeshTestAccess`.
- **One rotation per vertex.** A vertex has one fan and at most one boundary gap. `buildMesh()` and
  `deleteFaces()` split a vertex with several fans into copies; the first fan (in corner order), or the one
  with the lowest face, keeps the id.
- Links take 16 bytes per half-edge (`static_assert`ed).

## Deletion and garbage

- `deleteFaces()` only flags elements (one `std::uint8_t` per vertex, edge and face) and relinks the vertices
  it touched. `garbageCollect()` removes the flagged slots and renumbers.
- So **ids and scratch arrays are bounded by the slot counts** (`vertexSlotCount()`, ...), not by the live
  counts (`vertexCount()`, ...). The element ranges skip deleted slots.
- `deleteFaces()` plans first, then reserves every array it grows, then changes links and flags. Keep that
  order: a failed reservation then happens before any change. Arrays grow geometrically, so deleting one face
  per call stays cheap.

## Ranges

- `vertices()`, ..., `halfedgesAround(v)`, ... are the only iterator API.
- They are forward, const-iterable, borrowed views ended by `std::default_sentinel`, so range-for,
  `std::ranges::to` and `std::views::transform` work on them. Don't build them on `std::views::filter`: it
  isn't const-iterable.
- They and the property views point into the mesh, so the overloads for a temporary `Mesh` are deleted. Do the
  same for new accessors that return a view.

## Properties

- **Lifetime rule:** properties are only for long-lived data that must survive edits, garbage collection and
  copies (a selection, ROI/handle masks, maybe cached normals). Whoever adds a property removes it with
  `removeProperty()`. Algorithm scratch data goes in a local `std::vector` sized by the slot count. Hold
  handles, never pointers or references into the values.
- A scoped (RAII) handle that removes its property by itself is planned for roadmap days 16 and 18.
- Positions stay a fixed member, not a property.
- New code that adds, removes or renumbers slots must update every property column too
  (`PropertyArrays::appendCopies()`, `compact()`).

## Files

| File | Role |
|---|---|
| `MeshIds.h/.cpp` | Typed ids: `VertexId`, `HalfedgeId`, `EdgeId`, `FaceId`. They print as `v3`, `h7`, ..., also in doctest messages. |
| `Mesh.h/.cpp` | The half-edge `Mesh`: topology queries, positions, deletion, garbage collection, properties. |
| `MeshProperties.h/.cpp` | Property handles, views and `PropertyArrays`, the type-erased columns behind them. |
| `MeshRanges.h` | The element ranges and the rings around a vertex. |
| `MeshBuild.h/.cpp` | `buildMesh()` from an `IndexedMesh` and `toIndexedMesh()` back. |
| `MeshValidate.h/.cpp` | `validate()`: the first violated invariant. Safe on corrupt links. |
| `MeshTopology.h/.cpp` | Euler characteristic, boundary loops, components, isolated vertices. |

## Tests (`geom/tests/mesh/`)

- `MeshTestUtil.h`: `meshOf(input)` (builds or fails the test), `ids<IdT>({...})`, `stateOf(mesh)` (all links,
  flags and positions, to compare two meshes exactly) and `checkMeshInvariants(mesh)` (ranges, rings and face
  queries of any valid mesh, also one with deleted elements).
- `MeshTestAccess.h`: overwrites single links and deletion flags, so the `validate()` tests can corrupt a
  mesh.
