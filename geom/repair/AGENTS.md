# geom/repair/: the repair pipeline (`Geom::Repair`)

Read [geom/AGENTS.md](../AGENTS.md) first. `Repair.h` holds the options, the report, the output guarantees and
the meaning of the maps.

## Pipeline

`repair()` runs the steps in this order. Each one relies on what the earlier ones did:

| Step | Expects | Gives |
|---|---|---|
| `fitsMeshIds()` | | fails with `TooManyElements` before any face is looked at |
| `dropCorruptFaces()` | | valid indices and finite corners; `repair()` fails with `TooManyCorruptFaces` above the allowed ratio |
| `weld()` | valid indices | shared vertices |
| `removeDegenerateFaces()` | valid indices | no repeated index in a face |
| `removeDuplicateFaces()` | | no two faces over the same three vertices |
| `cutNonManifoldEdges()` | valid indices, no repeated index | at most two faces per edge |
| `orient()` | the same, and at most two faces per edge (asserted) | neighbours that agree |
| `findNonManifoldVertices()` | valid indices | the bowties, for the report only; `buildMesh()` splits them |
| `removeUnreferencedVertices()` | valid indices | the final numbering |

Then `repair()` composes the maps of the steps and moves the report to output indices.

- **It never fails because of the mesh's shape**, only on corrupt or oversized data.
- **At most two faces per edge** is asserted in debug builds after the cuts and at the end; the tests check it
  with `countNonManifoldEdges()`.
- **Vertices the cuts copy are not in `vertexMap`**, only in `report.cutSeams`: non-manifold seams first, then
  orientation seams. Both sides of a seam are used by faces, so `removeUnreferencedVertices()` can't drop one
  (asserted).
- A new step that drops or renumbers elements must return a map, and `repair()` must compose it.

## Design notes

- **Weld**: the grid starts at the box of the vertices that faces use, and so does the default epsilon, so
  unused outliers can't change the result.
- **Zero-area faces are kept** on purpose: dropping them would open cracks.
- **Cutting an edge with 3+ faces** splits off one unit of one or two faces per pass and then recomputes
  everything, because a cut can leave another edge with exactly two faces and so join fans that were apart.
  Units computed once tore edges with two faces. The cost is quadratic in the number of faces on one edge in
  the worst case.
- **The unit with the lowest face keeps the edge only while that edge is being cut.** Cutting another edge
  later may move those faces to a copy too. So the output may have no edge between the two vertices that
  `report.nonManifoldEdges` names.
- **Non-manifold seams are read off the finished mesh**, not recorded while cutting: output edges that come
  from the same input edge are one seam each against the first. This also covers cuts that moved faces off
  another edge.
- **`orient()` opens only the edges that contradict themselves** (Möbius strips), with the fewest new
  vertices, and may flip open pieces as a whole (`Outward`). Both are by design.

## Files

| File | Role |
|---|---|
| `Repair.h/.cpp` | `repair()`, and `analyze()` for the report alone; `Options`, `Report`, `Result`, `Failure`. |
| `CorruptFaces.h/.cpp` | Drops faces with bad indices or non-finite corners. |
| `Weld.h/.cpp` | Merges close vertices on a hash grid, or only bit-identical ones. |
| `FaceCleanup.h/.cpp` | Degenerate faces, duplicate faces, unreferenced vertices. |
| `Manifold.h/.cpp` | Cuts edges with 3+ faces; counts them; finds bowties. |
| `Orientation.h/.cpp` | Makes neighbours agree, cuts contradictions, turns pieces outward. |

## Tests (`geom/tests/repair/`)

`BrokenMeshes.h` builds the defective meshes: unwelded pairs, weld-boundary points, duplicates, fin, bowtie,
Möbius strips, interleaved cones, inside-out octahedron, NaN vertex, bad index and more.
`BrokenMeshes::all()` lists them for the invariant checks; add new ones there. One test in `test_repair.cpp`
spells out the output arrays, so running it under Node checks that native and wasm agree on it.
