---
title: Material Editor Guide
description: Navigate, edit, preview, apply and save graph materials in Luma.
slug: /materials/editor
category: Materials
sidebar_position: 3
audience:
  - Developers
  - Technical Artists
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Editor Guide

## Which editor opens

The editor checks whether an asset is a graph-era material or instance before
opening the graph editors. A recognized graph material opens the Material
Graph Editor; a graph material instance opens the Material Instance Editor.
Legacy fixed-input assets use the earlier material panel. The `.lmat` or
`.lmatinst` extension alone does not distinguish these representations.

The graph editor reports that a file is not a graph material (v4) if the
library cannot load it as `GraphMaterial`.

## Material Graph Editor layout

The primary dock panels are:

* **Graph** — the node canvas and material output.
* **Viewport** — a rendered preview with Sphere, Cube, Plane and Cylinder
  preview shapes. Left-drag in the preview orbits the view.
* **Details** — material settings when no ordinary node is selected, or
  descriptor-driven node properties when one node is selected.
* **Stats** — an optional panel showing generated pixel/vertex statement
  counts, parameter count, texture-slot count, GPU compile text, pending
  compilation state, translator errors and warnings.

The graph palette is searchable and groups expression nodes by registry
category. Clicking a palette action spawns the node near the current graph
view. Nodes and pins are sourced from `ExpressionRegistry`; property controls
are chosen by descriptor kind. Texture asset properties use the editor's
texture picker when one is available.

Unconnected scalar float inputs display an editable `Const <PinName>` value.
This is stored as the graph property `in.<PinName>`, which takes precedence
over the descriptor default.

## Toolbar and editing

| Control | Source-confirmed behavior |
| --- | --- |
| Apply | Put the current model in `MaterialLibrary` and clear the unapplied flag. Graph edits already recompile translator diagnostics. |
| Save | Apply, then serialize the graph asset; reports save success or failure in the editor log. |
| Browse | Ask the editor services to reveal the material in the asset browser. |
| Home | Frame the whole graph. The tooltip notes `F` frames the selection. |
| Stats | Show or hide the Stats panel. |
| Live Update | Apply every graph change as it is edited; turning it on applies any current unapplied change. |

`Ctrl+S` saves when the material editor surface is hovered and a text field
does not have focus. A property-edit gesture is captured as one history entry
when the mouse is released and no text field remains focused. The graph
controller/widget owns graph selection, spawn, movement and undo-history
details; the current graph-widget behavior is summarized below.

Changing a setting updates the model and triggers graph translation. Changing
a node property does the same. Apply and Save do not certify GPU compilation;
the GPU bridge may report a separate pending or failed compile.

## Legacy fixed-input Material Editor

The older Material Editor is a separate panel for fixed-input
`Material`/`MaterialInstance` assets. It does not expose the graph domain,
post-process, translucency-lighting, refraction, or graph shading-model
controls. Do not apply the graph editor's nine-field settings table to this
panel.

### Layout and actions

The legacy panel divides its body between a rendered preview and a scrollable
Details column. Its toolbar provides:

| Control | Behavior |
| --- | --- |
| Save | Serialize the legacy asset; disabled while the editor context says saving is unavailable (for example during play). `Ctrl+S` saves the material under the pointer when no text field has focus. |
| Browse | Reveal the material in the Content Browser when the host callback is available. |
| Preview Mesh | Select Sphere, Cube, Plane, or Cylinder. |
| Sky | Toggle the preview background and sky-light mode; disabled mode uses the dark studio background. |
| Preview drag | Orbit the preview; vertical orbit is clamped near +/-1.45 radians. |

If the preview callback returns no texture, the panel displays “Preview
unavailable.” The preview is a separate renderer callback and should not be
treated as proof that the material's scene-rendering path matches the preview
lighting or pass.

### Parent and instance settings

Legacy instances display a searchable Parent picker over the host-provided
material list, excluding the current asset path. The model accepts only a
valid parent path that does not introduce a cycle. Failure leaves the previous
parent intact, shows the error in the Details panel, and writes a user-facing
log message. The low-level parent validation belongs to
`MaterialLibrary::CanSetParent`, not the graph-era instance model.

The panel displays only these legacy settings:

| Setting | Material editor | Instance editor |
| --- | --- | --- |
| Blend Mode | UI choices are Opaque or Masked | Optional override; UI choices are Opaque or Masked |
| Shading Model | UI choices are Default Lit or Unlit | Inherited; no instance override control |
| Two Sided | Editable Boolean | Optional override |
| Opacity Mask Clip | Clamped 0–1 spin/slider | Optional override |

An unchecked instance setting override displays the effective inherited value
dimmed and does not apply direct edits. Enabling an override starts with the
resolved parent's value. Disabling it removes the optional override so the
instance follows the parent. Legacy overrides do not represent every setting
in the graph v4 `MaterialSettings` structure.
These are the current legacy-panel choices, not a complete list of values
accepted by the legacy serializer and native enum. Existing files containing
other legacy enum values may not have a corresponding selector choice in this
panel.

### Fixed input sections

The Details list contains the legacy fixed `MaterialParameter` set. Each
section is collapsible and provides a constant value; most sections also
provide an optional texture, channel selection, and UV controls.

| Parameter | Input widgets and interpretation |
| --- | --- |
| Base Color | Color value, texture picker, RGB/channel selection, color tint, tiling and offset |
| Metallic | Scalar value, data texture, channel, scale, invert, tiling and offset |
| Specular | Scalar value, data texture, channel, scale, invert, tiling and offset |
| Roughness | Scalar value, data texture, channel, scale, invert, tiling and offset |
| Normal | Float3 tangent-space value, texture/channel, tiling/offset, normal strength 0–8 and Flip Green |
| Emissive Color | Color value, texture/channel, tint, tiling/offset, and emissive intensity 0–1000 |
| Ambient Occlusion | Scalar value, data texture, channel, scale, invert, tiling and offset |
| Opacity Mask | Scalar value, data texture, channel, scale, invert, tiling and offset |
| Cavity | Scalar value, data texture, channel, scale, invert, tiling and offset |
| Height | Scalar value, data texture, channel, tiling/offset, and parallax height scale 0–0.3 |
| Bump | Scalar value, data texture, channel, tiling/offset, and bump strength 0–16 |

Color inputs use color pickers; Normal uses a three-component field; remaining
constant values use a 0–1 control. For color textures, the tint multiplies
texture color. Data textures expose a scalar scale where applicable and a
`1 - value` invert option except for Normal. Tiling is clamped to 0.01–256 per
axis; offset is clamped to -16–16 per axis. The Normal, Height, and Bump
parameters use their specialized strength controls instead of the generic
texture scale.

Texture rows include a thumbnail when available, searchable picker, clear
button and Browse action. Clearing the texture reveals the constant Value
input as the effective source. The channel selector offers RGB, R, G, B and A
for packed maps. A reference that no longer resolves is shown as missing; the
model keeps the stored asset path for editing while rendering resolution may
use a cleared-texture fallback. This separation prevents a temporary missing
file from silently deleting the authored reference.

For an instance, each fixed input has an override checkbox. Turning it off
removes the local override and shows the parent's input dimmed; enabling it
initializes the local input from the inherited value. Edits to inherited,
dimmed rows are ignored. This is indexed fixed-input inheritance, distinct
from graph instances' named parameter overrides.

### Legacy save and persistence boundary

The panel title adds `*` when its model reports the asset dirty. `Save`
delegates to the legacy material library and reports failure instead of
clearing the dirty state. This panel has no graph Apply stage or node
translation diagnostics. It should not be used to infer graph v4 serialization
or Python `set_settings` behavior.

### Graph interaction reference

The graph canvas uses the shared `GraphEditorWidget`. These gestures describe
the current widget implementation, not a promise that every older editor
panel uses the same controls.

| Action | Gesture / result |
| --- | --- |
| Select a node | Left-click its body. |
| Add/remove a node from selection | Ctrl-click a node. |
| Add node to selection | Shift-click a node. |
| Select a group | Left-drag a marquee on empty canvas. Plain marquee replaces selection; Shift adds; Alt removes; Ctrl inverts. Nodes are selected on overlap; comments require full containment. |
| Move nodes | Left-drag a selected node. Nodes contained by a selected comment move with it. |
| Pan | Drag with middle or right mouse button. |
| Zoom | Use the mouse-wheel over the graph. |
| Connect pins | Left-drag from one pin to another. Dragging from an output pin to empty graph opens a filtered action palette that can spawn a compatible next node. |
| Replace an input connection | Connect another output to the occupied input; the editor model reports the replace action. |
| Break a link | Alt-click a pin, or right-click the pin and choose Break Link(s). |
| Insert reroute | Double-click a wire, or right-click the wire and choose Add Reroute Node. |
| Frame graph/selection | Home toolbar button frames the whole graph. `F` frames the selection when non-empty, otherwise the graph. |
| Edit an unconnected scalar | Click its inline Const field to type; horizontal drag scrubs the value. Shift makes scrubbing 10x faster; Ctrl makes it 10x slower. |
| Resize a comment | Drag the bottom-right corner; the widget enforces a minimum of 80 by 60 graph units. |

Right-clicking a node opens its context menu with Delete, Duplicate and
Create Comment. Right-clicking a wire provides reroute/break actions.
Right-clicking empty graph opens the full action palette. The palette search
filters nodes by their action metadata; Enter picks the first visible result.
Escape or a click outside closes the floating palette.

### Keyboard shortcuts

Shortcuts are active when the graph canvas is hovered and no text field has
focus. `Ctrl+S` is handled by the material editor surface instead of the
canvas.

| Shortcut | Action |
| --- | --- |
| Delete | Delete selected removable nodes/comments. |
| Ctrl+C | Copy selected removable graph objects into the editor clipboard format. |
| Ctrl+X | Copy, then delete the selected removable objects. |
| Ctrl+V | Paste graph objects at the current graph-space mouse position. |
| Ctrl+D | Duplicate the current selection with a small offset. |
| Ctrl+Z | Undo the most recent graph edit. |
| Ctrl+Shift+Z or Ctrl+Y | Redo the most recent graph edit. |
| C | Create a comment around the selection, or at the mouse position when nothing is selected. |
| F | Frame the selection, or the whole graph if no node is selected. |

The clipboard format serializes selected graph objects, not source code.
Connections between copied nodes are preserved by the model's copy/paste path;
external connections are not a substitute for copying the referenced assets.
The history stack records edits such as links, node creation/removal, paste,
movement, property edits and comment resizing. Selection changes alone are not
graph-edit transactions.

### Connection checks

The editor validates a connection before it calls the low-level graph
operation. The interactive path checks that pin directions oppose, source
and target are distinct nodes, both indices exist, a link would not create a
cycle, and the graph value types are compatible. Linking to an occupied
input offers replacement.

This is stricter than the storage-level `Graph::Connect` API, which only
checks basic node existence/self-link conditions. Code-generated or
deserialized graphs can therefore contain links the editor would not create.
When a generated graph compiles differently from an interactively connected
graph, inspect its serialized pin indices and run the translator rather than
assuming the editor's visual checks were performed.

### Palette and compatible-node discovery

The docked Palette drawer filters registered graph actions by category and
search text. The floating palette opened by a drag-off pin is titled
“Actions taking this pin” and receives the source pin, allowing the model to
filter offered actions. A newly picked action is spawned near the graph view
or cursor depending on which palette was used. When spawned from a pin, the
controller attempts to connect the first compatible opposite-direction pin;
it does not promise to choose the semantically correct pin when a node has
several compatible inputs.

The Material Output node is part of the graph model but not an ordinary
palette-created expression. Its fixed pins are described in the
[Output Reference](../09_MaterialOutput/MaterialOutputReference.md).

### Property editing and inline input defaults

Selecting one non-output expression displays descriptor-backed properties in
Details. The editor maps Boolean, integer, float, Vec4, enum, asset and string
properties to corresponding widgets. A descriptor's `min`/`max` range is
applied to float controls when the range is non-empty; otherwise the spin
box remains unrestricted by that descriptor metadata. Integer controls use
their widget's integer editor.

Unconnected Float1 pins with a name have a separate inline `Const <PinName>`
field. Editing this value stores a node property `in.<PinName>`, which takes
precedence over the descriptor's default. Connecting a value suppresses that
inline field for the pin. This is how a default input value differs from an
ordinary named node property.

Property drags are grouped into a history entry when the mouse is released
and no text field remains focused. Color/vector property edits use a swatch
and four-component vector field. Texture asset properties can use the
texture-picker service when the editor has that service available; other
asset property types fall through to a text field in the current editor.

## Settings panel

The material Details panel exposes Domain, Blend Mode, Shading Model, Two
Sided and Opacity Mask Clip. Post-process location and priority are shown only
for PostProcess domain. Translucency lighting and refraction are shown for
Translucent, Additive or Modulate blend modes. Values and eligibility are
listed in [Material Properties](../05_MaterialProperties/MaterialPropertiesReference.md).

## Preview and diagnostics

The graph preview receives a unique key for the editor instance and calls the
provided preview-render callback. If no image is returned, the panel displays
“Preview unavailable.” Preview shape controls select the four built-in
primitives.

Translation errors are associated with nodes and shown in Stats. Warnings are
listed separately. A GPU error callback is also rendered when present. The
Stats statement counts describe generated base pass bodies, not final SPIR-V
instruction counts or GPU timing.

The Stats row reports generated base-pass pixel/vertex statement counts,
material parameter count, texture sampler count, and GPU compile state. GPU
compile errors are presented separately from translator errors/warnings.
Pending shader compilation is a state, not a success or failure result.
Node badges aggregate compiler messages by node; the Stats list includes a
display name (or “Material” for node ID zero) followed by the diagnostic.

Preview controls orbit the selected primitive by dragging in the preview.
Yaw is updated from horizontal mouse delta; pitch is updated vertically and
clamped to approximately +/-1.4 radians. The shape buttons choose Sphere,
Cube, Plane or Cylinder. The preview callback may return no image, in which
case the panel shows “Preview unavailable.” Preview output is not proof that
the selected asset's scene draw path, lighting, or GPU pass is identical to
the main viewport.

## Save, dirty state and close

The graph editor title adds `*` when it has unapplied model edits or the
library asset is dirty. Saving applies first and then calls
`MaterialLibrary::SaveGraphAsset`. Closing a dirty editor opens a Save / Don't
Save / Cancel decision in the owning editor. Save failure leaves the close
request unresolved and reports the error; Don't Save reloads/reverts the
library asset.

## Limitations

This source-based guide covers both graph and legacy fixed-input material
panels, but does not establish persistent dock-layout behavior, every preview
lighting setting, all compile-scheduling races, or visual interaction
evidence. Some shortcuts and controls are source-derived and have not been
independently exercised in the running editor. See the
[Image Manifest](../Visuals/ImageManifest.md).

## Source references

* `Editor/MaterialEditors/src/MaterialGraphEditor.cpp`
* `Editor/MaterialEditors/src/MaterialGraphModel.cpp`
* `Editor/panels/MaterialEditor/src/MaterialEditor.cpp`
* `Editor/panels/MaterialEditor/src/MaterialEditModel.cpp`
* `Editor/LumaEditor/EditorScreen.cpp`
* `Editor/GraphEditor/` (shared graph canvas/controller implementation)
* `Editor/GraphEditor/src/GraphEditorWidget.cpp`
* `Editor/GraphEditor/src/GraphController.cpp`
* `Editor/GraphEditor/src/GraphPalette.cpp`
