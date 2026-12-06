# Layout System

`LayoutEngine` converts each live element's `RectTransform` and `LayoutComponent` into a physical
pixel `computedRect`. It has no renderer or editor dependency.

## Coordinates and scaling

- Physical output uses a top-left origin, +X right, and +Y down.
- Anchors are normalized within the parent rectangle.
- Equal min/max anchors place a preferred-size rectangle around the anchor using the pivot.
- Split anchors stretch between parent-relative anchor edges plus scaled offsets.
- `ScaleWithScreenSize` uses the smaller viewport/reference-resolution ratio, preserving authored
  proportions without cropping. `ConstantPixelSize` uses scale `1`.
- Safe-area insets are physical pixels removed from the root Canvas rectangle.

The verified resolution matrix covers 1920x1080, 2560x1080 ultrawide, 1440x1080 4:3, and
1080x1920 portrait output.

## Layout components

`LayoutComponent` provides padding, spacing, preferred/minimum/maximum size, flex weight, grid
columns, and an optional aspect ratio. Maximum size `0` means unbounded on that axis. Negative
constraints and zero grid columns fail Canvas Asset validation with `UI-LAYOUT-001`.

Parent layout modes are:

- `None` and `Overlay`: arrange children from their anchors and offsets.
- `Horizontal` and `Vertical`: arrange fixed preferred sizes, spacing, and weighted flex space.
- `Grid`: uniform row/column cells with a configured column count.
- `Wrap`: preferred-size items flow left-to-right and wrap onto new rows.

Size Box behavior is represented by preferred/minimum/maximum constraints on an element. Aspect
Ratio Box behavior is represented by `aspectRatio`; both remain composable with every parent
container rather than requiring special hierarchy-only element classes.

## Invalidation

Hierarchy operations increment the registry's layout revision automatically. After changing
`RectTransform` or `LayoutComponent` directly, call `Registry::InvalidateLayout(handle)`.
`LayoutEngine::Update` reuses prior results when the registry revision and viewport context are
unchanged. Viewport, reference resolution, safe-area, or scale-policy changes force recomputation.

Resolve raw element pointers from handles at point of use. Creating elements may grow registry
storage and invalidate previously resolved pointers; handles remain valid.
