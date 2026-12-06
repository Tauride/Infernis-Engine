# Material editor

A mode of the game for looking at and editing version 2 PBR materials: the `[material]` section in the sidecar LTX of a base texture, described in [PBR_MATERIALS.md](PBR_MATERIALS.md). The picture is the game's own renderer on a level of the game, so a material looks in the editor exactly as it will in the game.

DX11 renderer only (`renderer renderer_r4`). The editor turns PBR rendering on for its own run, whatever `enable_pbr_rendering` in `[shader_extensions]` says; the game itself still follows the setting. Leave with the Exit button at the right end of the toolbar, which asks first when the material has unsaved changes.

## Starting it

```
bin\x64\xrEngine.exe -material_editor
```

from the game folder. The game goes straight into the editor's level: no logos, no menu, no actor, no life simulator. Leave with `quit` in the console (the tilde key) or by closing the window; Escape opens no menu here.

The mouse cursor is free in this mode, as with `-i`.

## The windows

The picture fills the game window; the windows are docked around a hole in the middle through which it is seen. They can be dragged by their tabs and docked elsewhere; the arrangement is not kept between starts.

- **Toolbar** (top): Save, Revert, Reload shaders, Screenshot, and the texture being edited. "Bake textures" and "Compare with legacy" are not in this version.
- **Preview** (left): what the material is shown on, the lighting preset, wetness, the view, the camera's field of view.
- **Material** (right): the values of the material.
- **Textures** (bottom): every `.dds` under `textures`, with a search box and a filter by what describes the texture: a version 2 material, PBR layout 1 (`material = pbr`), a legacy LTX, no sidecar. A click selects the texture for editing.
- **Log** (bottom, a tab): the game's log.

### Camera

Over the picture: left drag orbits around the object, the wheel zooms, middle drag pans, F frames the object, right drag looks around and with it held W A S D Q E fly (Shift is four times faster). A drag that starts over a window belongs to the window.

### What the material is shown on

A sphere, a cube or a plane, each a metre across (the plane two) with the edited texture on it, or a game model: type its name under `meshes` (`dynamics\balon\bochka_close_1`) and press Show. A model has its own textures; they are listed, and a click on one edits that one.

The shapes are made in memory in the format of the game's rigid models, so the same shaders draw them as draw any model of the game.

### Editing

A texture without a version 2 material shows "Create material". With one, the Material window has every key of `[material]`: the alpha mode, the normal and surface textures (Pick, then click a texture in the Textures window; Clear empties the slot), the base colour tint, and the strengths and scales. The shading model is shown and cannot be changed yet.

- The tint and the numbers are seen on the next frame: they are shader constants, nothing is compiled.
- The normal and surface textures, the alpha mode and "Create material" need another shader: the preview object is made again, which takes a moment. Level geometry that uses the same texture keeps the shader it was loaded with until the level is loaded again.
- Nothing is written before **Save**. **Revert** takes the material back to what the file has. Selecting another texture drops what was not saved (the log says so).

### Where Save writes

Into the sidecar LTX the game reads for that texture, and only its `[material]` section: other sections, other keys and comments stay as they are.

- A sidecar that an addon pack provides is written in that pack (`addons\<pack>\textures\...`).
- No sidecar yet, and the texture comes from an addon pack: next to the texture, in that pack.
- Otherwise `gamedata\textures\<texture>.ltx`.

## Lighting presets

`gamedata\configs\infernis_engine\material_editor_presets.ltx`; the file explains its lines. `[editor]` has the level, the camera's start, the place of the preview object and the list of presets. A preset is a weather cycle, an hour, a wetness and, if wanted, extra lights (a point or a spot light by the object, or one that moves with the camera: a torch) and another place for the object and the camera.

The time stands still in the editor, and there is no surge manager without the life simulator, so a preset looks the same every time.

The file comes with: Clear noon, Sunset, Overcast, Rain (wet), Moonlit night, Night with torch, Campfire, Torch only, Anomaly glow. They stand on an open place of Zaton. An interior with daylight needs a room; point a preset at one with `stage_position` and `camera_position`.

## Views

The views of `r4_pbr_debug_view`: lit, base colour, normal, roughness, metallic, AO, diffuse light, specular light, shading model, specular level.

## Reload shaders

For work on the shaders themselves. The DX11 shader cache does not notice an edited source, and a shader that is in use is not compiled again. So the button stops the cache being read for the rest of the session, restarts the renderer and loads the level again: the shaders of the renderer, of the level and of the models are then compiled from their sources. (A shader that something keeps over a level restart, as the game's UI does, stays as it was until the game is started again.) The editor comes back with the same texture, shape, preset, view and camera. What was not saved is dropped.

## Console commands

The windows and these commands do the same things; the autotest scenario `tests\autotest\material_editor.cfg` drives the editor with them.

| Command | What it does |
|---|---|
| `me_select_texture <texture>` | the base texture to edit, as shaders name it (`prop\prop_barrel1`); without a name prints the current one |
| `me_shape sphere` / `cube` / `plane` / `<model>` | what the material is shown on |
| `me_get [<key>]` | prints the material, or one key |
| `me_set <key> <value>` | a value as the sidecar has it: `me_set roughness_scale 0.4`, `me_set base_color_tint 1, 0.9, 0.8`, `me_set alpha_mode test`, `me_set normal prop\prop_barrel1_n` |
| `me_create` | a new material for the selected texture |
| `me_save`, `me_revert` | write the sidecar; back to what it has |
| `me_preset [<name or number>]` | a lighting preset; without one lists them |
| `me_camera [<x> <y> <z> <yaw> <pitch>]` | the camera's pose (radians) |
| `me_reload_shaders`, `me_screenshot` | as the buttons |
| `r4_pbr_debug_view <view>` | the view |

## Limits of this version

- One texture is edited at a time, and there is no undo beyond Revert.
- A material cannot be removed from a texture here (delete the `[material]` section by hand).
- No texture thumbnails; no baking of normal and surface textures from the legacy `_bump` pair.
- The picture is the whole game window: the windows cover its edges, and the object stands in the middle of the game window, not of the hole between the windows.
