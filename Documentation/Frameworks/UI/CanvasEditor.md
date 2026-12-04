# Canvas Editor

`Editor/CanvasEditor` is a separate editor module built on the native Canvas Asset contract. A
Content Browser activation of a `.lcanvas` file opens one dedicated, docked asset workspace per
canonical file path.

The workspace uses dockable Slate panels for the hierarchy, element library, design surface,
details, and animation timeline. Search the library or drag an element onto the canvas. Use the
surface for selection, moving, resizing, rotation, zoom and panning. The hierarchy supports
reparenting, sibling ordering, and subtree duplication. Details includes Canvas Settings, exposed
bindings, project font and texture selection, and validation.

New elements start at authoring sizes suited to their types. Image begins as a 320 × 320 square,
Panel begins as a 640 × 360 rectangle, and Text starts with a 48 px title in a 480 × 96 box.
Use the on-canvas handles for placement and sizing. Element Details groups the relevant design
controls by type and puts numeric transforms, padding, and constraints under Advanced Properties.
Texture and font slots open searchable Inspector-style pickers beneath their thumbnails. Font Size
is available directly below Text Style, while Wrap stays in Advanced Properties. The Canvas actor
Inspector offers searchable Canvas Asset and Target Camera slots.

`CanvasDocument` owns dirty state and undo/redo. A continuous surface drag commits as one edit.
Save validates before writing the asset atomically. In the Content Browser, choose Create > Canvas
to create an asset in the current folder. Double-click a Canvas actor in the World Outliner to
open its asset or create and assign one in `Assets/UI`.

Choose Active Camera to view the primary scene camera or Selected Camera to pick a camera in the
scene. The renderer composites the camera snapshot beneath the UI and omits editor selection,
gizmos, and the grid from the image. Canvas Only hides and releases the camera snapshot.
Interactive Preview tests button hover, press, and activation without mutating the asset.

Set a scene Canvas actor's Render Mode to World Space to display that asset in the main level
viewport. The actor transform places and rotates the canvas plane, and Pixels Per Unit converts
the asset's reference-resolution pixels to world units. The viewport projection preserves canvas
textures, text, element rotation, and batching, clips the result to the scene view, draws it below
viewport chrome and gizmos, and reloads the asset after it is saved.

Use the Anchors preset grid to choose a point or stretch mode and set a pivot while preserving the
element's current bounds. Advanced reveals numeric controls. Color swatches open the Slate picker
for text, tint, progress track, canvas fill, and the editor-only preview background.

The Timeline authors, scrubs, and plays keyframes for element position offset, rotation, and
opacity. Tracks are serialized with the asset and sampled on an isolated runtime instance.
