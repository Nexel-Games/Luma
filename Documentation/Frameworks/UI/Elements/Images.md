# Images, Sprites, Shapes, and Progress Bars

- **Image** resolves a texture asset to a runtime texture handle, applies tint/opacity, and renders
  the configured normalized UV rectangle. A sprite or atlas region uses the same UV contract.
- **Shape** currently supports filled rectangles and tessellated ellipses/circles.
- **Progress Bar** renders a secondary-color background and a clamped primary-color fill. Fill may
  proceed left-to-right, right-to-left, top-to-bottom, or bottom-to-top.
- All visuals honor computed layout, hierarchy visibility, inherited opacity, ordering, and clips.

Missing textures increment the renderer's missing-resource metric and use the backend's white
fallback, making the problem visible without using an invalid GPU handle.
