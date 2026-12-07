# ProMesh Icon Pack — STILL NEEDED (V2 request)

V1 delivered 31 icons, but they were mostly the **growth** set. The **25 core
icons below were not generated** — these are the most important ones (the whole
rail + the primary tools). ProMesh currently falls back to generic engine icons
for all of these; it works, but they won't look like the metallic family.

**Same style as V1:** metallic silver/graphite, controlled amber/cyan accents,
raised faces, transparent background. **Filename = Role** (e.g. `PmExtrude.svg`),
SVG + 256px PNG. Keep the exact spellings — they map 1:1 to code.

## Rail category icons (8) — HIGHEST PRIORITY (the vertical rail)
| Role | Shows |
|------|-------|
| `PmCatCreate`    | A cube with a small **+** |
| `PmCatXForm`     | A 3-axis **move/rotate/scale gizmo** |
| `PmCatModel`     | A cube with **one face pulled out** |
| `PmCatMesh`      | A **wrench over a mesh** / topology grid |
| `PmCatNormals`   | A face with an **outward normal arrow** |
| `PmCatUVs`       | A flattened **UV net / unfolded cube** |
| `PmCatMaterials` | A **sphere material swatch** (half-checker) |
| `PmCatDetails`   | An **info / stats list** |

## Selection modes (4)
| Role | Shows |
|------|-------|
| `PmSelectObject` | A whole **solid cube** |
| `PmSelectVertex` | A cube wireframe, **corner points** emphasised |
| `PmSelectEdge`   | A cube wireframe, **one edge** highlighted |
| `PmSelectFace`   | A cube with **one face** filled |

## XForm tools (3)
`PmMove` (4-way translate arrows) · `PmRotate` (circular arrow) · `PmScale` (box with corner arrows)

## Model tools (5)
`PmExtrude` (face pulled out along a normal) · `PmInset` (face with inner inset face) ·
`PmDuplicate` (two overlapping faces) · `PmDelete` (face with an X) · `PmWeld` (two points merging)

## Mesh tools (5)
`PmSubdivide` (a quad split into 4 quads) · `PmTriangulate` (a quad split by a diagonal) ·
`PmFillHoles` (an open boundary being capped) · `PmMergeByDistance` (points collapsing) ·
`PmCleanup` (a broom sweeping a mesh)

---
**Total still needed: 25.** Once these arrive I'll drop the generic fallbacks and
the panel will be fully metallic.
