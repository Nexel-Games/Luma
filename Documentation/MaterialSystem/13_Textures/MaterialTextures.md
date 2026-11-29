---
title: Material Textures
description: Texture expressions, texture sampling, UV coordinates and scene textures.
slug: /materials/textures
category: Materials
sidebar_position: 13
audience:
  - Developers
  - Technical Artists
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Textures

## Texture expression nodes

The graph registry has `TextureSample`, `TextureObject`, `TextureProperty`,
`TextureSampleParameter2D`, `TextureSampleParameterCube`,
`TextureObjectParameter` and `SceneTexture` expressions. `TextureCoordinate`
and the other coordinate expressions are described separately below.
TextureSample has a texture asset property, UV input and channel outputs;
TextureObject and TextureObjectParameter produce a texture-object value for
texture-aware expressions. TextureProperty reads size/texel size and
SceneTexture reads renderer-owned images, not ordinary texture assets. The
exact generated properties and pins are defined by the descriptors; see the
[Node Reference](../08_Nodes/MaterialNodeReference.md).

TextureSample's ordered inputs are UVs (0), Tex (1), MipValue (2), DDX (3)
and DDY (4); outputs are RGB (0), R (1), G (2), B (3), A (4), RGBA (5).
The assigned texture is sampled unless Tex is linked. A 2D sample expects
Float2 UVs; a cube sample expects a Float3 direction and uses the reflection
vector when UVs are unconnected. `TextureObject` is a Texture2D object node;
the cube parameter-sample expression is a separate registered node.

## Sampler properties

| Property | Values | Default | Source-confirmed behavior |
| --- | --- | --- | --- |
| `sampler` | Color, Linear, Normal, Masks, LinearGrayscale | Color | Color selects sRGB handling; Normal unpacks a tangent-space normal; LinearGrayscale samples R and replicates it across RGB. |
| `address` | Wrap, Clamp, Mirror | Wrap | Passed as the texture address mode. |
| `filter` | Linear, Nearest, Anisotropic | Anisotropic | Passed to the sampler state; verify device support and actual resource creation for quality expectations. |
| `mipMode` | Default, Bias, Level, Derivatives | Default | Selects implicit sampling, explicit bias/level, or explicit 2D gradients. |

`MipValue` is used by Bias and Level modes. Derivatives mode uses DDX and DDY
for 2D samples; if either input is disconnected, the helper uses Float2 zero
for that derivative. On the vertex stage, Default and Bias are converted to
explicit level zero because implicit derivatives are unavailable. Derivatives
mode falls back to the ordinary sampling helper for cube textures. Parameter
sample nodes share sampler properties but expose only UVs; they do not declare
the explicit MIP/derivative pins.

The compiler emits one RGBA sample per node and derives the other outputs by
swizzling that shared value. This avoids separate sample calls for RGB and
channel outputs from the same node.

The graph supports `Texture2D` and `TextureCube` value types. This does not
mean every resource kind can be uploaded and sampled in every render path.
In particular, the inspected material GPU flush binds a white fallback for
cube texture parameters because cube uploads are not implemented there. The
graph/compiler schema therefore proves that a cube node can be authored; it
does not prove that the current Vulkan binding path will display its asset.

## UV coordinates and coordinate expressions

TextureCoordinate exposes UV set selection, tiling and optional un-mirroring
through its descriptor. The registered coordinate operations include Panner,
Rotator, world/object/camera positions, screen position, pixel/scene depth,
view size, vertex color and normal/tangent vectors. There is no registered
node in the checked catalogue named WorldAlignedTexture or TriplanarMapping;
do not infer those workflows from the presence of coordinate nodes.

The material context has eight UV slots, but the inspected mesh vertex format
provides only `uv0`. For surface draws, the vertex template assigns the mesh
attribute to slot 0 and initializes slots 1–7 to `(0,0)`. Connected
`CustomUV0`–`CustomUV7` Material Output values replace their corresponding
slots before interpolation to the pixel stage. Therefore selecting an index
above 0 does not read another imported mesh UV set in this path; without a
connected custom UV output, those slots are zero.

The PostProcess vertex path has no mesh input and initializes all eight
texture-coordinate slots from fullscreen UV. `TextureCoordinate` clamps its
index to 0–7, then applies optional un-mirroring and U/V tiling. This is a
shader-context capability, not evidence that the underlying mesh format
stores eight UV sets.

Texture samples use the selected UV connection when provided. An unconnected
UV input may use the expression default; this default is node-specific, so
inspect the descriptor rather than assuming every texture node uses the same
coordinate set.

### Custom UV overrides

The `CustomUV0`–`CustomUV7` Material Output pins are evaluated in the vertex
stage. The compiler emits assignments only for connected pins and sets a
mask bit for each emitted slot. In a surface vertex shader, that mask selects
the custom value instead of the incoming coordinate for that slot; the
selected value is then passed to the pixel stage. An unconnected custom UV
pin does not overwrite the source coordinate with its descriptor's `(0,0)`
default. These outputs are not used by the fullscreen PostProcess path.

This distinction matters when authoring a graph for a mesh with a single UV
attribute: a second coordinate set can be generated with a CustomUV output,
but it is not implicitly present in the mesh. The custom expression must be
valid in the vertex stage; pixel-only expressions cannot feed it. See the
[Material Output reference](../09_MaterialOutput/MaterialOutputReference.md)
for the complete output eligibility and stage rules.

## Texture parameters

Texture parameters are named material inputs and can be overridden on
instances where the parameter type is supported. A texture reference also
depends on asset loading, GPU resource readiness and the material binding
layout. A serialized path alone is not evidence that the texture is resident
or correctly bound.

For generated graphs, use the Python API's typed texture value helpers and
provide an asset path that resolves in the active project. See
[Python Material Generation](../19_Python/PythonMaterialGeneration.md).

## Scene textures

Scene Texture expressions are not ordinary asset texture samples. They read
renderer-provided buffers and are restricted by material domain and/or blend
mode. The current translator performs specific checks for Scene Color and
Scene Depth; invalid use can yield diagnostics or a fallback. Inspect the
expression descriptor and compiler warning/error text for the exact ID and
stage restrictions before relying on a sample.

The Scene Texture ID property currently exposes:

| ID | Buffer |
| ---: | --- |
| 0 | SceneColor |
| 1 | SceneDepth |
| 2 | WorldNormal |
| 3 | BaseColor |
| 4 | Roughness |
| 5 | Metallic |
| 6 | Specular |
| 7 | CustomData |
| 8 | PostProcessInput0 |

PostProcess materials can request all listed IDs. Surface materials using
Translucent, Additive or Modulate are limited by the translator to IDs 0 and
1. The node's outputs are Color (Float4), Size (Float2) and InvSize (Float2);
the latter two return texture dimensions and reciprocal dimensions. The
separate SceneColor node is Surface translucent-family only and returns
opaque scene color plus its screen-space offset.

Translucent refraction reads the opaque scene-colour copy used by the forward
renderer. It does not imply access to the completed output of other
translucent draws. PostProcess materials use Post Process Input 0 for the
current chain input.

## Import and troubleshooting

1. Verify the source texture asset exists and is imported.
2. Verify the material's reference resolves to the intended asset.
3. Check texture dimensionality against the node and parameter type.
4. Confirm UVs exist on the mesh and are in the expected range.
5. Inspect the preview and compiled material diagnostics.
6. If only a cube texture fails, check whether the active renderer path
   supports cube upload and binding.

Texture filtering, addressing, mip generation, sRGB conversion, compression,
anisotropy settings and every scene texture ID have not been comprehensively
documented in this source increment. Do not infer defaults for these from the
material expression alone.

### Sampling mode decision table

| Requirement | Node/property choice | Important limitation |
| --- | --- | --- |
| Ordinary 2D color map | TextureSample with Color sampler | Color-space choice must agree with the imported resource/view. |
| Tangent-space normal map | TextureSample with Normal sampler | This invokes normal unpacking but still depends on the mesh tangent basis. |
| Single-channel grayscale/data | LinearGrayscale or a channel output | LinearGrayscale replicates `.r` across all four sampled components. |
| Explicit LOD | MIP Value Mode `Level` with MipValue | Level is a mip index, not a bias. |
| LOD bias | MIP Value Mode `Bias` with MipValue | Vertex-stage Default/Bias sampling is forced to level zero. |
| Explicit gradients | MIP Value Mode `Derivatives` with DDX/DDY | Gradient mode is for 2D sampling; cube sampling falls back to ordinary sampling. |
| Texture dimensions | TextureObject -> TextureProperty | Accepts Texture2D only; reports a diagnostic for other object kinds. |
| Scene color/depth/GBuffer | SceneTexture | Domain/blend eligibility applies; this is not an asset sampler. |

When diagnosing a blurry or unstable sample, separate the problem into asset
creation, color-space metadata, sampler filter/address mode, mip chain,
UV/derivative values, shader stage, and GPU binding. Changing a graph's
filter property cannot repair a missing image upload or invalid asset path.

### Pixel and vertex sampling behavior

The compiler places an ordinary TextureSample at the stage in which its
consumer is compiled. Implicit texture derivatives are unavailable in the
vertex shader, so Default and Bias modes become explicit level-zero
sampling there. Level mode remains an explicit level request. Derivatives
mode compiles its DDX/DDY inputs for 2D sampling; disconnected derivatives
use a zero Float2 default, which may not represent a useful footprint.

TextureSample's output ports are views of one cached RGBA sample per node in
the current compilation scope. Connecting RGB and A to separate consumers
does not, by itself, mean the graph emits two texture fetches. A different
scope or sampling property set may still produce a distinct resource slot.

## Import settings versus runtime texture behavior

The image-import pipeline exposes settings that look similar to runtime
sampler controls. They are separate paths, and the current source does not
consume every displayed import setting:

| Import setting | Default and choices | Behavior in the inspected path |
| --- | --- | --- |
| `importTextures` | `true` | Gates texture asset requests. When false, the texture pipeline emits no texture requests. |
| `colorSpace` | `Auto`; `Auto`, `sRGB`, `Linear` | Copied into the imported asset's settings metadata. The graph scene bridge currently determines the GPU sRGB flag by calling `IsTextureSRGB(file, nullptr)`, so this import field is not used by that runtime decision. |
| `generateMips` | `true` | Serialized with the import settings, but not read by `TextureFactory`. The current Vulkan texture cache creates a full mip chain and blits it during upload. |
| `maxSize` | `None`; 256, 512, 1024, 2048, 4096 or 8192 | Read by `TextureFactory`; images larger than the selected maximum edge are decoded, downscaled with aspect ratio preserved, and re-encoded as PNG. |
| `filter` | `Linear`; `Linear`, `Nearest` | Serialized in the import settings, but not read by `TextureFactory`. Runtime filtering is selected by the material sample node's sampler properties. |
| `address` | `Wrap`; `Wrap`, `Clamp`, `Mirror` | Serialized in the import settings, but not read by `TextureFactory`. Runtime addressing is selected by the material sample node's sampler properties. |

`TextureFactory` always decodes PSD files and re-encodes them as PNG, even
when no size reduction is required. Other supported formats are copied as-is
unless a non-`None` maximum size causes a resize. The image decoder accepts
PNG, JPG/JPEG, TGA, BMP, PSD, HDR and EXR; decoded buffers are normalized to
RGBA. For an HDR/EXR image that is actually downscaled, the current downscale
path clips float samples to `[0,1]` and writes 8-bit PNG, so it does not
preserve the source's HDR range. Leaving `maxSize` at `None` avoids that
resize/re-encode path.

The current runtime sRGB heuristic is based on exact, case-insensitive name
tokens split by underscore, hyphen, period or space. Color tokens
(`diff`, `diffuse`, `albedo`, `basecolor`, `color`, `col`, `emissive`) select
sRGB. Data tokens (`normal`, `nor`, `nrm`, `rough`, `roughness`, `metal`,
`metallic`, `metalness`, `ao`, `occlusion`, `orm`, `arm`, `mask`, `opacity`,
`height`, `disp`, `displacement`, `normals`, `bump`, `cavity`, `gloss`,
`glossiness`, `spec`, `specular`, `alpha`, `translucency`) select linear when
no color token is present. If neither class is present, the heuristic defaults
to sRGB. A color token wins when a name contains both kinds, as in
`rusty_metal_diff`.

`IsTextureSRGB` can accept an explicit `LumaTextureMetadata::isSRGB` flag, but
the inspected material scene bridge passes no metadata to it. Do not assume
that selecting `sRGB` or `Linear` in the import panel overrides the current
filename-based runtime decision. Likewise, do not treat the import `filter`
or `address` fields as substitutes for the texture-sample node's runtime
settings.

### Existing test evidence

| Test | Verified behavior | Not established |
| --- | --- | --- |
| `Texture color space is inferred from token-delimited names` (`[texture]`) | Delimiter-separated data tokens select linear, color tokens select sRGB, a color token wins when both appear, and a partial word such as `Snormal` does not match `normal` | Import-panel overrides |
| `Texture metadata sRGB flag overrides the name` (`[texture]`) | An explicit `LumaTextureMetadata::isSRGB` value takes precedence in `IsTextureSRGB` | Use of that metadata by the material scene bridge |
| `Texture view is sRGB only for color parameters` (`[texture]`) | BaseColor selects the sRGB view when available; Normal and Roughness select the linear view | Every material parameter and texture sampler combination |
| `PSD imports as PNG and maxSize downscales only when needed` (`[import][factory]`) | A small PSD is emitted as PNG without resizing; a 1024x1024 BMP with a 256 maximum is emitted at 256x256 | HDR preservation during an actual HDR/EXR resize |
| `Bridge samples color textures as sRGB and data textures as linear` (`[bridge]`) | `T_Wood_diff` and `T_Wood_nor` are uploaded with different color-space flags; changing the color texture file refreshes its GPU binding | Whether the import panel's `colorSpace` setting controls the runtime flag |

These selections passed during this documentation increment: 308 assertions
across 35 cases for `[texture],[import][factory],[bridge]`. The tests do not
cover every image format, maximum-size boundary, sampler state, or metadata
setting.

## Source references

* `Engine/Material/Expressions/src/`
* `Engine/Material/Expressions/include/`
* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/AssetImport/src/Pipelines/TexturePipeline.cpp`
* `Engine/AssetImport/src/Factories/TextureFactory.cpp`
* `Engine/AssetImport/src/Translators/ImageTranslator.cpp`
* `Engine/Asset/src/ImageDecode.cpp`
* `Engine/Asset/src/TextureColorSpace.cpp`
* `Editor/MaterialBridge/src/MaterialSceneBridge.cpp`
* `Engine/Rendering/Vulkan/src/Vulkan/Textures/VulkanTextureCache.cpp`
* `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp`
* `Engine/Rendering/RHI/include/Luma/RHI/MeshData.h`
* `Engine/Rendering/Vulkan/shaders/material_template.vert`
* `Engine/Material/Compiler/src/PassAssembly.cpp`
* `Engine/Rendering/Vulkan/shaders/material_pixel.glsl`
* `Engine/Rendering/Vulkan/shaders/material_params.glsl`
* `Engine/Material/src/MaterialLibrary.cpp`
* `Tests/Asset/TextureColorSpaceTests.cpp`
* `Tests/Asset/Import/FactoryTests.cpp`
* `Tests/Editor/MaterialSceneBridgeTests.cpp`
