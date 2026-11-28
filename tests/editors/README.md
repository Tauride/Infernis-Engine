# Editor scenarios

Unattended checks of the level editor SDK (`code/editors`), run against an editor workspace (a folder with an
`fs.ltx`, rawdata and a level). They use the editors' check options (`-frames`, `-shot`, `-camera`, ... in
`code/editors/xrECore/Editor/EditorCommandLine.h`) and read the editor's log.

## Mouse input

`-input <file>` plays a script of mouse and keyboard input: clicks and drags aimed at UI items by their label, so a scenario does
not depend on the window's size or layout. The script moves Dear ImGui's mouse, not the system pointer: the real
mouse is ignored by the editor while a script plays. The commands are described in
`code/editors/xrECore/Editor/EditorInputScript.h`.

```
click "Scene"                                   # a menu, a button, a tab: by its label
click "Templates" "Refresh"                     # ... in that window
drag "Templates" "tile:benches\bench_01" to "canvas" @0.5,0.6
shot logs\after.png
```

`type <text>` and `key <key>` (`key ctrl+a`, `key enter`) go to the widget that has the focus, so a script can fill a
dialog in. Without `-frames` the editor closes a few frames after the script's end. Not covered: the editors' own
shortcuts and the viewport's camera navigation (put the camera with `-camera`).

## Scenarios

| Script | What it checks |
| --- | --- |
| `run_templates_drag.ps1` | Group templates (`-template_check`: save as template, detach, revert, update, thumbnail), then the Templates window by mouse: opened from the menu, a tile clicked, a tile dragged into the viewport, and the placed group saved through the Save As Template dialog with a typed category and name (`templates_drag.input`) |

```powershell
.\tests\editors\run_templates_drag.ps1 -Workspace C:\path\to\workspace -Level '!FinalSP\labx8'
```

The script prints each check, `PASSED` or `FAILED`, and exits with 0 or 1. The scene is not saved, and the template
it makes is removed.
