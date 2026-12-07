# ProMesh Icon Pack — Generation Request

Icons for the Luma Engine **ProMesh** modelling panel (an Unreal-Engine
"Modeling Mode"-style tool rail). Each icon becomes a tinted glyph in a tool
button, shown with a text label beneath/beside it.

## Style requirements (read first)

- **Monochrome, single flat colour = pure white (`#FFFFFF`)** on a fully
  **transparent background**. The UI tints them at runtime (grey when at rest,
  white/blue when active), so do **not** bake in colour, gradients, or shadows.
- **One consistent style across the whole set.** Match Unreal's modelling
  icons: clean, simple, mostly **thin-outline line-art** with minimal solid
  fills. Pick line vs. solid and keep it uniform.
- **Square canvas, centred, ~12% padding.** Must stay legible rendered small
  (18–24 px), so avoid fine detail and thin hairlines that disappear.
- **Deliver as SVG** (preferred). If raster, **256×256 PNG**, transparent.
- **Filenames = the Role name** given below (e.g. `PmExtrude.svg`). One file per
  role. Keep the exact spelling — these map 1:1 to code.
- Perspective: use a consistent 3/4 "cube" viewpoint for all mesh glyphs so the
  set looks like a family.

---

## TIER 1 — MUST-HAVE NOW (44 icons)

These back the tools we are wiring in this pass. Generate these first.

### Selection modes (4) — small toolbar glyphs
| Role | What it shows |
|------|---------------|
| `PmSelectObject` | A whole solid cube (select the entire object) |
| `PmSelectVertex` | A cube in wireframe with its corner **points** emphasised (dots at vertices) |
| `PmSelectEdge`   | A cube wireframe with **one edge** highlighted/thicker |
| `PmSelectFace`   | A cube with **one face** filled/highlighted |

### Rail categories (8) — the vertical category rail
| Role | What it shows |
|------|---------------|
| `PmCatCreate`    | A cube with a small **+** (create a primitive) |
| `PmCatXForm`     | A 3-axis **move/rotate/scale gizmo** (arrows) |
| `PmCatModel`     | A cube with **one face pulled out** (polygon editing) |
| `PmCatMesh`      | A **wrench over a mesh** / topology grid (mesh processing) |
| `PmCatNormals`   | A face with an **outward normal arrow** |
| `PmCatUVs`       | A flattened **UV net / unfolded cube** |
| `PmCatMaterials` | A **sphere material swatch** (half-checker) |
| `PmCatDetails`   | An **info / stats list** (lines + numbers) |

### XForm tools (3)
| Role | What it shows |
|------|---------------|
| `PmMove`   | 4-way (or 3-axis) **translate arrows** |
| `PmRotate` | A **circular rotation arrow** |
| `PmScale`  | A box with **corner scale arrows** |

### Model tools (5)
| Role | What it shows |
|------|---------------|
| `PmExtrude`   | A face **pulled outward** along a normal arrow |
| `PmInset`     | A face with a smaller **inset face** inside it |
| `PmDuplicate` | **Two overlapping** faces/shapes |
| `PmDelete`    | A face with an **X** (or a face + trash) |
| `PmWeld`      | **Two points merging** into one |

### Mesh tools (5)
| Role | What it shows |
|------|---------------|
| `PmSubdivide`      | A quad **split into 4 quads** |
| `PmTriangulate`    | A quad **split by a diagonal** into two triangles |
| `PmFillHoles`      | An **open boundary loop being capped** |
| `PmMergeByDistance`| Scattered **points collapsing together** |
| `PmCleanup`        | A **broom / sweep** over a mesh |

### Normals & shading (4)
| Role | What it shows |
|------|---------------|
| `PmFlipNormals`        | A normal arrow **reversing direction** |
| `PmRecalculateNormals` | Several normal arrows **re-pointing outward** from faces |
| `PmSmoothShading`      | A **smooth sphere** |
| `PmFlatShading`        | A **faceted low-poly sphere** |

### UVs (1)
| Role | What it shows |
|------|---------------|
| `PmBoxUV` | A box **projecting UVs** onto its faces |

### Materials (2)
| Role | What it shows |
|------|---------------|
| `PmAssignMaterial` | A **paint brush/bucket** applied to a face |
| `PmMaterialSlot`   | A single **material swatch** chip |

### Details / general actions (3)
| Role | What it shows |
|------|---------------|
| `PmSelectAll`          | A mesh **fully selected** (all highlighted) |
| `PmClearSelection`     | A mesh with **nothing selected** (outline only) |
| `PmConvertToStaticMesh`| An editable mesh **→ arrow → finished mesh asset** |

---

## TIER 2 — GROWTH (for later UE parity; nice to have)

Generate after Tier 1. These cover tools/categories from the Unreal screenshots
that ProMesh will grow into.

### Extra rail categories (7)
`PmCatSelect` (marquee over geometry) · `PmCatDeform` (a bent/warped plane) ·
`PmCatVoxel` (stacked voxel blocks) · `PmCatBake` (texture → mesh arrow) ·
`PmCatSnapping` (a magnet) · `PmCatFavorites` (a star) · `PmCatMore` (three dots / overflow)

### Extra Model tools (4)
`PmBevel` (a **chamfered edge**) · `PmBridge` (**two loops joined** by a tube) ·
`PmLoopCut` (a **ring cut** around a cylinder) · `PmKnife` (a **knife cutting** a face)

### Extra Mesh tools (2)
`PmRemesh` (regular **retopo grid**) · `PmSimplify` (a **dense → sparse** mesh)

### Extra Normals (1)
`PmMarkSharp` (a **hard edge** highlighted on a cube)

### Extra UVs (3)
`PmPlanarUV` (a **plane projecting**) · `PmUnwrap` (a **cube unfolding** into a net) ·
`PmUVTransform` (move/rotate a UV island)

### Extra Materials (1)
`PmMaterialPicker` (an **eyedropper** sampling a face)

### Extra primitives (3)
`PmPrimStairs` (a **staircase**) · `PmPrimRamp` (a **ramp wedge**) · `PmPrimArch` (an **archway**)

> Note: the engine already ships generic `Cube`, `Sphere`, `Plane`, `Cylinder`,
> `Cone`, `Torus` icons. If you want the Create primitives to match this new
> family, you may also regenerate those six in this style under roles:
> `PmPrimBox`, `PmPrimSphere`, `PmPrimPlane`, `PmPrimCylinder`, `PmPrimCone`,
> `PmPrimTorus`, plus `PmPrimCapsule`, `PmPrimPrism`, `PmPrimCustom`
> (a polygon outline with draggable points).

---

**Total: 44 must-have + ~24 growth.** Tier 1 unblocks the panel rebuild.
