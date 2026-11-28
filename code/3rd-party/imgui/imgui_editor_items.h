// Infernis (not part of Dear ImGui): where the editors' UI items are on screen, by label. Used by the editors'
// scripted mouse input (code/editors/xrECore/Editor/EditorInputScript.h) to aim at a button or a menu item by its
// name instead of by pixel coordinates.
//
// Built into the editors' ImGui DLL only (imgui_editor), which is compiled with IMGUI_ENABLE_TEST_ENGINE: Dear ImGui
// then reports every labelled item through the hooks of its test engine, which imgui_editor_items.cpp implements
// (the test engine itself is not used). The game's static ImGui library has none of this.
#pragma once
#include "imgui.h"

// Recording costs a map insert per labelled item per frame, so it is off until asked for.
IMGUI_API void ImGuiEditorItems_Enable(bool enable);

// The rectangle (min x, min y, max x, max y) of the item drawn with that label in the last frame or the one before.
// - label: as given to the widget ("Refresh", "##filter"), or its visible part ("Refresh" finds "Refresh##2").
// - window: the name of the window the item is in, or the start of it (a child window's name starts with its
//   parent's); NULL or "" for any window.
IMGUI_API bool ImGuiEditorItems_Find(const char* window, const char* label, float rect[4]);

// Records the last item under a label of the caller's choosing: for items Dear ImGui reports no label for (image
// buttons), and to tell apart items that share a label.
IMGUI_API void ImGuiEditorItems_Mark(const char* label);
