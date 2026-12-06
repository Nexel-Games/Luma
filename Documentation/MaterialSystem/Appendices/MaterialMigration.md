---
title: Material Migration Notes
description: How legacy fixed-input material assets are translated into graph assets.
slug: /materials/migration
category: Materials
sidebar_position: 32
audience:
  - Developers
  - Engine Programmers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Migration Notes

## Migration goal

`MigrateV3` converts a fixed-input `Material` into a `GraphMaterial`.
`MigrateInstanceV1` converts a legacy fixed-input instance into named parameter
overrides against a resolved parent. The migration builds graph nodes rather
than attempting a byte-level transform.

The supported legacy fixed-input model and graph asset model are described in
[Material Asset Format](MaterialAssetFormat.md).

## Load-time behavior

`MaterialLibrary::LoadGraph<T>` checks graph asset version for graph materials
and graph instances. In the inspected working tree, a version less than 4
enters a legacy conversion branch:

* For a graph material, the library loads the fixed-input `Material` through
  `GetMaterial` and calls `MigrateV3`.
* For a graph instance, it loads the fixed-input `MaterialInstance`, resolves
  its parent, builds a temporary resolved `Material`, and calls
  `MigrateInstanceV1`.
* The converted graph asset enters the graph cache as clean in memory. An
  informational message says the converted asset will be saved in the new
  format on its next save.

This is lazy conversion on load, not a background bulk rewrite. A source
material is not documented as overwritten merely by opening it. Successful
save writes the graph representation to the corresponding graph path.

## Material graph construction

The migration constructs parameters and graph nodes for fixed-input features.
The implementation comments describe a common recipe:

1. UV tiling and offset parameter nodes feed a UV calculation.
2. A texture-sample parameter reads a selected channel.
3. An optional OneMinus node represents inversion.
4. A tint or scale parameter multiplies the sampled value.
5. A static switch selects the texture branch or constant branch.

Specific conversions include:

* Color and scalar fixed inputs become parameterized constant/texture branches.
* The Normal input carries its strength and flip-green setting where the graph
  can represent them.
* Height uses a shared Parallax Occlusion Mapping node for texture UVs.
* Bump uses NormalFromHeight and normal blending.
* Cavity multiplies Ambient Occlusion.
* Emissive uses a separate intensity parameter.

These are source-confirmed graph-construction behaviors. They do not establish
visual equivalence for all source assets without rendering comparisons.

### Generated branch and parameter conventions

Each ordinary color or scalar input gets both a constant branch and a texture
branch. A `StaticSwitchParameter` named `Use <Input> Texture` selects between
them; its default is true only when the legacy input has a non-empty texture
path. This is why a migration can leave a texture-sample node with an empty
asset path in the graph: the default static switch selects the constant
branch, and the inactive branch is not the selected shader permutation.

The generated parameter names follow the legacy input's display name:

| Legacy value | Generated parameters | Value representation |
| --- | --- | --- |
| Base color, emissive color | `<Name>`, `<Name> Texture`, `Use <Name> Texture`, `<Name> Tint`, `<Name> Tiling`, `<Name> Offset` | Vector constant/tint and vector UV values; texture and switch are separate typed parameters |
| Metallic, specular, roughness, AO, opacity mask, cavity | `<Name>`, `<Name> Texture`, `Use <Name> Texture`, `<Name> Scale`, `<Name> Tiling`, `<Name> Offset` | Scalar constant/scale and vector UV values |
| Normal | `Normal`, `Normal Texture`, `Use Normal Texture`, `Normal Strength`, `Normal Tiling`, `Normal Offset` | Vector fallback, texture, scalar strength and vector UV values |
| Height | `Height Texture`, `Use Height Texture`, `Height Scale`, `Height Tiling`, `Height Offset` | Texture object, static switch, scalar strength and vector UV values |
| Bump | `Bump Texture`, `Use Bump Texture`, `Bump Strength`, `Bump Tiling`, `Bump Offset` | Texture object, static switch, scalar strength and vector UV values |
| Emissive intensity | `Emissive Intensity` | Scalar multiplier applied after the emissive color branch |

Color samples use the Color sampler and scalar samples use Linear. A scalar
input reads the selected channel output; an RGB selector on a scalar falls
back to the red component, matching the old scalar input's `.x` behavior. A
non-RGB channel selected on a color input is reduced to that scalar and
reported in the migration notes. Invert inserts `OneMinus` before the tint or
scale. Color tint is vector multiplication; scalar tint uses only its red
component as scale.

### Role-specific approximations

The normal chain samples with the Normal sampler, optionally multiplies the
green component by `-1`, scales sampled XY by `Normal Strength`, preserves Z,
then normalizes. The constant branch is the legacy constant normal. The graph
does not reproduce any other renderer-specific normal-map import convention.
In particular, `BuildNormal` does not read the legacy `invert` flag or emit a
note when it is set. Unlike the ordinary color/scalar texture branch, normal
migration therefore does not insert `OneMinus`; a legacy inverted normal
texture may change behavior without an explicit migration warning. The
inspected normal migration test covers strength and green flip, not inversion.

Height creates one Parallax Occlusion Mapping node shared as the UV source
for texture samples. The migration applies tiling and offset in the height
texture's coordinate space and maps the displaced UV back into the base UV
space before using it for the other samples. The POM ratio is Height Scale
multiplied by U tiling; a non-uniform U/V tiling emits a note because depth
uses the U factor. Height inversion is not implemented and is reported.

Bump uses NormalFromHeight and BlendAngleCorrectedNormals, then switches
between that result and the incoming normal. Channel, invert and tint settings
do not map exactly to this node chain; the migration note warns that those
values are only partially represented by Bump Strength. Cavity is multiplied
with Ambient Occlusion before driving the graph output.

There is a shading-model-specific compatibility adjustment: the Phase-1
Unlit path used Base Color plus Emissive, while graph Unlit renders Emissive
only. For an Unlit source material, migration adds the Base Color branch to
the intensity-scaled emissive branch and connects the sum to EmissiveColor.
The focused migration test checks the resulting constant sum; this is a
conversion behavior, not a general claim that all legacy Unlit lighting is
pixel-identical.

`MigrateV3` copies Blend Mode, Shading Model, Two Sided and Opacity Mask Clip.
The remaining graph-era settings have no corresponding fields in the
fixed-input structure and therefore retain their graph defaults. Review
translated output eligibility after migration, especially when source
settings or connected values are not supported by the graph material path.

## Instance migration limitations

Instance inputs become named scalar/vector/texture/static-switch overrides.
Parameter names are derived from the fixed input's display name, such as
`Roughness`, `Roughness Texture`, `Use Roughness Texture`, and associated
tiling/offset values.

For each legacy input marked overridden, the migrator writes the complete set
of expressible parameter values for that input: its constant when applicable,
texture-selection switch, non-empty texture path, tint or scale where
applicable, tiling, offset and role-specific strength/intensity. Height and
Bump do not get a constant-value override; their texture and strength drive
their graph chains. This reflects the old instance's whole-input override
model rather than a field-by-field delta. An input not marked overridden does
not produce that parameter bundle.

The migration source explicitly records non-representable changes:

* A changed blend mode cannot be expressed as a parameter because blend mode
  changes shader structure; migration notes that the parent's blend mode is
  used.
* Texture channel, invert, and flip-green are graph-structure settings, not
  instance parameters; differences from the parent are reported in notes and
  the parent's settings are used.

The actual migration notes are logged as `Materials` information output.
Consumers should review those lines instead of assuming every legacy override
survived.

## Evidence and tests

`Tests/Material/MaterialMigrationV4Tests.cpp` covers constant branches,
textured branches, channel and inversion, normal/emissive/height/bump/cavity
node chains, settings copying, and instance conversion. The graph-asset tests
cover serialization. These tests establish those fixtures, not every possible
legacy file or unsupported version.

## Version compatibility caveat

The current source has multiple historical format concepts:

* `MaterialSerializer` can read older flat `constants` layouts and a current
  fixed-input version.
* `MaterialInstanceSerializer` reads the older fixed-input instance schema.
* `GraphAssetSerializer` writes graph-era assets at version 4 in this checkout.
* The `MaterialLibrary` migration branch compares graph asset version against
  the graph material version constant and migrates values below it.

Because `.lmatinst` has legacy and graph meanings, a full test matrix should
cover every historically released version/type pair. The source investigation
has not established a complete release history. Do not claim compatibility
with all versions solely from this conversion condition.

## Reproduction outline

The tests use temporary project roots and do not overwrite user project files.
For a manual investigation, use a copied test fixture in an isolated project:

1. Place an older fixed-input `.lmat` in the fixture's Assets/Materials.
2. Load it using the graph-material path in `MaterialLibrary`.
3. Inspect the conversion information in the log.
4. Inspect the graph before saving and verify generated parameter defaults.
5. Save the graph asset to a separate disposable fixture path.
6. Reopen the saved asset and compare its settings and graph structure.
7. Repeat with an instance whose channel, invert, flip-green, or blend-mode
   override differs from its parent and record the migration notes.

No manual project asset was created or modified during this documentation pass.

## Source references

* `Engine/Material/include/Luma/Material/MaterialMigrationV4.h`
* `Engine/Material/src/MaterialMigrationV4.cpp`
* `Engine/Material/src/MaterialLibrary.cpp`
* `Engine/Material/src/MaterialSerializer.cpp`
* `Engine/Material/src/MaterialInstanceSerializer.cpp`
* `Tests/Material/MaterialMigrationV4Tests.cpp`
