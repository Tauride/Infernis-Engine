#pragma once

#include "EditorCamera.h"

// The material editor: a mode of the game ("-material_editor", see xrEngine/material_editor_mode.h).
// The level owns one of these in that mode, from its constructor to its destructor, and nothing of it exists in
// a normal game. Its settings are in configs\infernis_engine\material_editor_presets.ltx (section [editor]);
// every one of them has a default, so the file may be missing.
class CMaterialEditor {
public:
    CMaterialEditor();
    ~CMaterialEditor();

    // The level the editor starts into ([editor] level). The level is not loaded yet when this is asked.
    static shared_str StartLevel();
    // Console commands of the editor (me_*). Registered once with the game's own, whatever the mode:
    // outside the editor they only say so.
    static void RegisterConsoleCommands();

    // Once a frame from the level, after the objects were updated.
    void OnFrame();

    // Input, from the level's own handlers. In the editor the level gives its input here and to nobody else.
    void OnMouseMove(int dx, int dy);
    void OnMouseWheel(int direction);
    void OnKeyboardPress(int dik);

    CEditorCamera& Camera() { return m_camera; }

    // Where "frame" (F) looks: the place of the preview object, and its size.
    void SetFocus(const Fvector& centre, float radius);
    void FrameFocus() { m_camera.Frame(m_focus_centre, m_focus_radius); }

private:
    void LoadSettings();

    CEditorCamera m_camera;
    Fvector m_focus_centre;
    float m_focus_radius;
    float m_fly_speed;
};

// The editor of the running level, or null: no level, or not in the editor mode.
CMaterialEditor* MaterialEditor();
