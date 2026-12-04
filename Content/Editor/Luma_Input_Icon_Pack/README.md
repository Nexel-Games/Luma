# Luma Engine — Input System Editor Icon Pack

**54 distinct icons**, individually exported in **Default** (steel/silver with orange details) and **Active** (orange selection) styles.

## File layout

- `PNG/default/16/` through `PNG/default/256/`: transparent default PNGs
- `PNG/active/16/` through `PNG/active/256/`: transparent highlighted PNGs
- `SVG/`: original editable resolution-independent icon sources
- `PREVIEW_contact_sheet.png`: full icon library visual index
- `PREVIEW_editor_tab.png`: editor-tab icon states
- `manifest.json`: inventory and export information

## Sizes

16, 24, 32, 48, 64, 128, 256 pixels. PNG icon artwork uses transparency; no opaque square background (except the intentional inner panel of the editor-tab icon).

## Key IDs

| Use case | Asset name |
|---|---|
| Input System editor tab | `input_editor_tab` |
| Input Actions asset | `input_actions_asset` |
| Action map | `action_map` |
| Gamepad | `gamepad` |
| Face/action button | `gamepad_button` |
| Left analog stick | `left_stick` |
| Right analog stick | `right_stick` |
| Stick press | `left_stick_click`, `right_stick_click` |
| Joystick | `joystick` |
| Mouse and mouse buttons | `mouse`, `mouse_left_button`, `mouse_right_button` |
| Keyboard | `keyboard`, `keyboard_key`, `keyboard_wasd` |
| Composite binding | `binding_composite` |

## Integration note

Use 16 or 24 px assets for action rows, 24 or 32 px for section headings and tabs, and 48+ px for palette previews. Maintain high-DPI clarity by selecting a higher-resolution file, or rendering an SVG. Each icon has the same normalized 128×128 drawing area.

This library is custom-designed for Luma Engine. It is not extracted from Unity or Unreal Engine.
