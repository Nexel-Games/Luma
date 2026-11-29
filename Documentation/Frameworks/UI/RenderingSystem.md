# Rendering System

Canvas rendering is produced by `CanvasRenderer` and `CanvasDrawList` in the runtime-only
`Luma::UIRuntime` module. It does not link or call Slate.

## Output contract

`CanvasRenderer::Build` traverses enabled and visible elements in stable hierarchy/sibling order and
produces the engine's existing `UIDrawData`:

- screen-space `UIVertex` positions and normalized UVs;
- RGBA8 vertex color packed as `0xAABBGGRR`;
- indexed triangles;
- texture handles;
- per-batch physical-pixel scissor rectangles.

`CanvasRenderer::Submit(Renderer&)` forwards that data through `Renderer::DrawUI`. The Vulkan UI
pass consumes this contract using dynamic vertex/index buffers, source-alpha blending, dynamic
scissors, and its white fallback texture. Multiple UI submissions are supported between
`BeginFrame` and `EndFrame`.

## Visual model

`VisualComponent` currently supports rectangles, images, and progress bars. It stores tint,
secondary color, opacity, texture asset reference, UV rectangle, child clipping, progress, and fill
direction. These properties serialize in `.lcanvas`; live instances copy them and may mutate their
own values without changing the source asset.

Opacity multiplies through the hierarchy. Hidden or disabled parents suppress their complete
subtree. Rotation uses the element's `RectTransform` rotation and pivot. Progress bars emit a
background quad followed by a clamped directional fill quad.

Texture asset strings are resolved to runtime `TextureHandle` values by a caller-supplied resolver.
Unresolved images are counted in `CanvasRenderMetrics::missingResources` and use texture handle `0`,
which the backend maps to its white fallback; this preserves visible diagnostic geometry rather
than dereferencing an invalid resource.

## Clipping and batching

`clipChildren` pushes the element's computed rectangle. Nested clips intersect, so descendants
cannot escape an ancestor. Consecutive geometry batches when texture and clip rectangle match;
visual ordering is never changed merely to reduce draw calls.

Metrics expose visited/visible elements, quads, batches, and missing resources. Later profiling
work will feed these values into the engine profiler.

## Verified boundaries

- Native geometry/order/batching/clipping/opacity/rotation/progress: automated RHI-data tests.
- Renderer submission: capturing `Renderer` integration test.
- Vulkan texture/descriptor backend: existing hardware-facing test, 451 assertions with no
  validation errors.
- A screenshot of a gameplay-authored Canvas remains a Phase 06/07 acceptance task because text,
  resource loading, and visual authoring are not yet complete.
