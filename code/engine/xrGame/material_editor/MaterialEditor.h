#pragma once

#include "EditorCamera.h"
#include "MaterialData.h"
#include "PreviewObject.h"
#include "../../xrEngine/Render.h"
#include <functional>

// The material editor: a mode of the game ("-material_editor", see xrEngine/material_editor_mode.h).
// The level owns one of these in that mode, from its constructor to its destructor, and nothing of it exists in
// a normal game. Its settings and lighting presets are in configs\infernis_engine\material_editor_presets.ltx;
// every setting has a default, so the file may be missing. wiki/MATERIAL_EDITOR.md is the user's side of it.
//
// One texture is edited at a time: its version 2 material ([material] in the sidecar LTX). The edited values
// go to the renderer at once and to the file only with Save. Everything the windows do goes through the public
// calls below, and so do the console commands (me_*), which is how the autotest drives the editor.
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

    // --- the edited texture and its material
    // Takes a base texture to edit. Changes of the texture edited before that were not saved are dropped.
    bool SelectTexture(LPCSTR texture);
    const shared_str& Texture() const { return m_texture; }
    bool HasMaterial() const { return m_has_material; }
    bool Modified() const;
    const material_editor::SMaterial& Material() const { return m_material; }
    // A key of [material] as the sidecar has it ("roughness_scale", "0.3"). False: no material, no such key,
    // or not a value for it.
    bool SetValue(LPCSTR key, LPCSTR value);
    // The whole material at once (the windows edit a copy and give it back)
    void SetMaterial(const material_editor::SMaterial& material);
    // Gives the texture a new material; nothing is written before Save
    bool CreateMaterial();
    bool Save();
    // Back to what the file has
    void Revert();

    // --- what the material is shown on
    // A built-in shape, or a game model by its $game_meshes$ name
    bool SetShape(CPreviewObject::EShape shape, LPCSTR model = nullptr);
    const CPreviewObject& Object() const { return m_object; }
    const xr_vector<shared_str>& ModelTextures() const { return m_model_textures; }

    // --- lighting presets and views
    struct SLight {
        bool spot;
        bool at_camera;    // moves with the camera: a torch. Otherwise it stands by the preview object
        Fvector offset;    // from the object's centre in the level's axes, or right / up / forward of the camera
        Fvector direction; // of a spot by the object; a spot at the camera looks where the camera looks
        Fvector color;
        float range;
        float cone; // radians
        bool shadow;
        ref_light light;
    };
    struct SPreset {
        shared_str id; // the section's name
        shared_str name;
        shared_str weather;
        u32 minutes; // of the day
        float wetness;
        bool has_stage, has_camera;
        Fvector stage, camera_position;
        float camera_yaw, camera_pitch;
        xr_vector<SLight> lights;
    };
    u32 PresetCount() const { return u32(m_presets.size()); }
    const SPreset& Preset(u32 index) const { return m_presets[index]; }
    int CurrentPreset() const { return m_preset; }
    // By the section's name or by number from 1
    bool ApplyPreset(LPCSTR id);
    bool ApplyPreset(u32 index);
    // A view of r4_pbr_debug_view by its name there ("lit", "roughness", ...)
    bool SetView(LPCSTR view);
    // The view that is on, as a number in the order of r4_pbr_debug_view's values
    int CurrentView() const;
    // Shaders are compiled again from their sources, which may have been edited
    void ReloadShaders();
    // The picture without the editor's windows, into the screenshots folder: taken two frames later
    void Screenshot() { m_screenshot = 2; }

private:
    void LoadSettings();
    void Start();
    // The material as it is edited goes to the renderer; rebuild: the preview object is made anew, for what
    // only a new visual shows (textures, alpha mode, having a material at all)
    void Apply(bool rebuild);
    void ApplyDesc(LPCSTR texture, bool has_material, const material_editor::SMaterial& material);
    void PlaceStage(const Fvector& centre);
    void UpdateLights();
    void DropLights();
    void EnsureTextures();
    void SetTextureKind(LPCSTR texture, material_editor::ETextureKind kind);

    // the windows (MaterialEditorUI.cpp)
    static void DrawCallback(void* imgui_context);
    void Draw(void* imgui_context);
    void DrawToolbar();
    void DrawPreviewPanel();
    void DrawDetailsPanel();
    void DrawTexturesPanel();
    void DrawLogPanel();
    // The windows are drawn while the renderer draws; what they ask for is done in the next OnFrame
    void Defer(std::function<void(CMaterialEditor&)> action) { m_deferred.push_back(action); }
    bool MouseOverWindows() const;
    bool KeyboardInWindows() const;

    CEditorCamera m_camera;
    Fvector m_focus_centre;
    float m_focus_radius;
    float m_fly_speed;

    bool m_started;
    Fvector m_start_position;
    float m_start_yaw, m_start_pitch;
    bool m_has_stage;
    Fvector m_stage;
    shared_str m_start_texture;

    CPreviewObject m_object;
    xr_vector<shared_str> m_model_textures;

    shared_str m_texture;
    bool m_has_material, m_saved_has_material;
    material_editor::SMaterial m_material, m_saved;

    bool m_textures_listed;
    xr_vector<material_editor::STextureEntry> m_textures;

    xr_vector<SPreset> m_presets;
    int m_preset;
    xr_vector<SLight> m_lights; // of the current preset

    // windows
    void* m_imgui_context;
    bool m_drag_in_view, m_buttons_were_down;
    string256 m_search;
    bool m_filter[material_editor::tkCount];
    bool m_filter_changed;
    xr_vector<u32> m_filtered;
    int m_pick_slot; // 0: a click in the texture list selects; 1, 2: it fills the normal or the surface slot
    string256 m_model_name;
    u32 m_log_seen;
    xr_vector<std::string> m_log; // the game's log, copied as it grows
    int m_screenshot;             // 2: asked for; 1: the frame without the windows is being drawn
    material_editor::ETextureKind m_kind; // of the selected texture
    xr_vector<std::function<void(CMaterialEditor&)>> m_deferred;
};

// The editor of the running level, or null: no level, or not in the editor mode.
CMaterialEditor* MaterialEditor();
