#pragma once

// The material editor is a mode of the game: "xrEngine.exe -material_editor" starts straight into the editor's
// preview level, with no main menu, no life simulator and no actor (xrGame/material_editor). This is the one
// question the rest of the engine asks about it. Header only, so that every module can ask.
inline bool material_editor_mode() {
    static const bool on = strstr(Core.Params, "-material_editor") != nullptr;
    return on;
}
