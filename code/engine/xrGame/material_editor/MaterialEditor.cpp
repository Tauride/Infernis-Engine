#include "stdafx.h"
#include "MaterialEditor.h"
#include "../Level.h"
#include "../../xrEngine/material_editor_mode.h"
#include "../../xrEngine/xr_input.h"
#include "../../xrEngine/xr_ioconsole.h"
#include "../../xrEngine/xr_ioc_cmd.h"
#include "../../xrEngine/IGame_Persistent.h"
#include "../../xrEngine/Environment.h"
#include "../../xrEngine/xr_imgui.h"

extern bool g_bDisableAllInput;

using namespace material_editor;

namespace {
const char* const kSettingsFile = "infernis_engine\\material_editor_presets.ltx";
const char* const kSection = "editor";
const char* const kPresetList = "presets";

// Defaults: an open place near the Zaton start, the one the PBR reference scenario uses.
const char* const kDefaultLevel = "zaton";
const Fvector kDefaultPosition = { 256.24f, 21.4f, 550.82f };
const float kDefaultYaw = 3.1416f;
const float kDefaultPitch = -0.25f;
const float kStageDistance = 3.f; // from the camera's start place to the preview object
const float kStageHeight = 1.f;   // of the object's centre over the ground

const float kOrbitRadiansPerPixel = 0.005f;
const float kFlyRadiansPerPixel = 0.003f;
const float kPanPerPixel = 1.f / 720.f; // one picture height for 720 pixels of mouse travel
const float kFastFactor = 4.f;

// The time of the editor's level does not run (a thousandth of real time: nothing in the game likes a zero),
// so a preset looks the same whenever it is looked at
const float kTimeFactor = 0.001f;

// The values of r4_pbr_debug_view, in its order
const char* const kViews[] = { "lit",     "base_color", "normal",   "roughness", "metallic",
                               "ao",      "diffuse",    "specular", "material",  "specular_level" };

// "nan" and "inf" are numbers to sscanf and to the settings reader; a camera there draws nothing
bool valid_pose(const Fvector& p, float yaw, float pitch) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) && std::isfinite(yaw) && std::isfinite(pitch);
}

// The settings file, or null when the game has none. The caller closes it.
CInifile* open_settings() {
    string_path path;
    if (!FS.exist(path, "$game_config$", kSettingsFile))
        return nullptr;
    return xr_new<CInifile>(path, TRUE, TRUE, FALSE);
}

// "prop\prop_barrel1": lower case, back slashes, no extension, no spaces around
shared_str texture_name(LPCSTR text) {
    string_path name;
    xr_strcpy(name, text ? text : "");
    xr_strlwr(name);
    LPSTR begin = name;
    while (*begin == ' ' || *begin == '\t')
        ++begin;
    for (LPSTR end = begin + xr_strlen(begin); end > begin && (end[-1] == ' ' || end[-1] == '\t'); --end)
        end[-1] = 0;
    for (LPSTR c = begin; *c; ++c)
        if (*c == '/')
            *c = '\\';
    if (LPSTR extension = strext(begin))
        if (0 == xr_strcmp(extension, ".dds") || 0 == xr_strcmp(extension, ".ogf"))
            *extension = 0;
    return shared_str(begin);
}

// A key's text; the fallback for a key that is absent or left empty ("weather ="), for which the reader gives null
LPCSTR read_text(CInifile& ini, LPCSTR section, LPCSTR key, LPCSTR fallback) {
    LPCSTR value = ini.line_exist(section, key) ? ini.r_string(section, key) : nullptr;
    return value && value[0] ? value : fallback;
}

// "13:30" as minutes of the day
u32 read_time(LPCSTR text, u32 fallback) {
    int hours = 0, minutes = 0;
    if (sscanf(text, "%d:%d", &hours, &minutes) < 1 || hours < 0 || hours > 23 || minutes < 0 || minutes > 59)
        return fallback;
    return u32(hours * 60 + minutes);
}

bool read_light(CInifile& ini, LPCSTR section, CMaterialEditor::SLight& light) {
    if (!ini.section_exist(section)) {
        Msg("! material editor: %s has no light section [%s]", kSettingsFile, section);
        return false;
    }
    LPCSTR type = read_text(ini, section, "type", "point");
    LPCSTR at = read_text(ini, section, "at", "stage");
    light.spot = 0 == stricmp(type, "spot");
    light.at_camera = 0 == stricmp(at, "camera");
    light.offset.set(0.f, 0.f, 0.f);
    light.direction.set(0.f, -1.f, 0.f);
    light.color.set(1.f, 1.f, 1.f);
    if (ini.line_exist(section, "offset"))
        light.offset = ini.r_fvector3(section, "offset");
    if (ini.line_exist(section, "direction"))
        light.direction = ini.r_fvector3(section, "direction");
    if (ini.line_exist(section, "color"))
        light.color = ini.r_fvector3(section, "color");
    if (light.direction.square_magnitude() < EPS)
        light.direction.set(0.f, -1.f, 0.f);
    light.direction.normalize();
    light.range = clampr(READ_IF_EXISTS(&ini, r_float, section, "range", 6.f), 0.1f, 200.f);
    light.cone = deg2rad(clampr(READ_IF_EXISTS(&ini, r_float, section, "cone", 60.f), 1.f, 170.f));
    light.shadow = !!READ_IF_EXISTS(&ini, r_bool, section, "shadow", TRUE);
    return valid_pose(light.offset, light.range, light.cone) && valid_pose(light.color, 0.f, 0.f);
}

void read_preset(CInifile& ini, LPCSTR section, CMaterialEditor::SPreset& preset) {
    preset.id = section;
    // in quotes in the file: the reader drops the spaces of a bare value
    preset.name = read_text(ini, section, "name", nullptr) ? ini.r_string_wb(section, "name") : shared_str(section);
    preset.weather = read_text(ini, section, "weather", "default_clear");
    preset.minutes = read_time(read_text(ini, section, "time", "12:00"), 12 * 60);
    preset.wetness = clampr(READ_IF_EXISTS(&ini, r_float, section, "wetness", 0.f), 0.f, 1.f);
    preset.has_stage = !!ini.line_exist(section, "stage_position");
    if (preset.has_stage)
        preset.stage = ini.r_fvector3(section, "stage_position");
    preset.has_camera = !!ini.line_exist(section, "camera_position");
    preset.camera_yaw = READ_IF_EXISTS(&ini, r_float, section, "camera_yaw", kDefaultYaw);
    preset.camera_pitch = READ_IF_EXISTS(&ini, r_float, section, "camera_pitch", kDefaultPitch);
    if (preset.has_camera) {
        preset.camera_position = ini.r_fvector3(section, "camera_position");
        preset.has_camera = valid_pose(preset.camera_position, preset.camera_yaw, preset.camera_pitch);
    }
    if (preset.has_stage && !valid_pose(preset.stage, 0.f, 0.f))
        preset.has_stage = false;

    if (LPCSTR list = read_text(ini, section, "lights", nullptr)) {
        string256 item;
        for (int i = 0, count = _GetItemCount(list); i < count; ++i) {
            _GetItem(list, i, item);
            CMaterialEditor::SLight light;
            if (item[0] && read_light(ini, item, light))
                preset.lights.push_back(light);
        }
    }
}

// What the editor was showing, over a restart of its level ("Reload shaders")
struct SSession {
    bool valid;
    shared_str texture, model;
    CPreviewObject::EShape shape;
    int preset, view;
    Fvector camera_position;
    float camera_yaw, camera_pitch, camera_distance;
} g_session = {};

// --- console commands: all of them are the editor's public calls
typedef void (*EditorCommand)(CMaterialEditor& editor, LPCSTR name, LPCSTR args);

class CCC_Editor : public IConsole_Command {
public:
    CCC_Editor(LPCSTR name, EditorCommand command, LPCSTR info) : IConsole_Command(name), m_command(command), m_info(info) {
        bEmptyArgsHandled = TRUE;
    }
    virtual void Execute(LPCSTR args) {
        CMaterialEditor* editor = MaterialEditor();
        if (!editor) {
            Msg("! %s works in the material editor only (-material_editor)", cName);
            return;
        }
        m_command(*editor, cName, args ? args : "");
    }
    virtual void Save(IWriter*) {} // the editor's state is not a game setting
    virtual void Info(TInfo& I) { xr_sprintf(I, "material editor: %s", m_info); }

private:
    EditorCommand m_command;
    LPCSTR m_info;
};

// me_camera                       prints the pose
// me_camera <x> <y> <z> <yaw> <pitch>   sets it (radians); commas between the numbers are fine too
void command_camera(CMaterialEditor& editor, LPCSTR name, LPCSTR args) {
    CEditorCamera& camera = editor.Camera();
    if (!*args) {
        const Fvector& p = camera.Position();
        Msg("- %s %.2f %.2f %.2f %.4f %.4f", name, p.x, p.y, p.z, camera.Yaw(), camera.Pitch());
        return;
    }
    string256 text;
    xr_strcpy(text, args);
    for (char* c = text; *c; ++c)
        if (*c == ',')
            *c = ' ';
    Fvector p;
    float yaw, pitch;
    if (5 != sscanf(text, "%f %f %f %f %f", &p.x, &p.y, &p.z, &yaw, &pitch) || !valid_pose(p, yaw, pitch)) {
        Msg("! %s <x> <y> <z> <yaw> <pitch>", name);
        return;
    }
    camera.SetPose(p, yaw, pitch);
}

void command_select(CMaterialEditor& editor, LPCSTR name, LPCSTR args) {
    if (!*args)
        Msg("- %s %s", name, editor.Texture().size() ? editor.Texture().c_str() : "(none)");
    else if (!editor.SelectTexture(args))
        Msg("! %s: no texture [%s]", name, args);
}

void command_shape(CMaterialEditor& editor, LPCSTR name, LPCSTR args) {
    if (!*args) {
        Msg("- %s %s", name, editor.Object().Shape() == CPreviewObject::sModel ? editor.Object().Model().c_str()
                                                                              : CPreviewObject::ShapeName(editor.Object().Shape()));
        return;
    }
    bool ok;
    if (0 == stricmp(args, "sphere"))
        ok = editor.SetShape(CPreviewObject::sSphere);
    else if (0 == stricmp(args, "cube"))
        ok = editor.SetShape(CPreviewObject::sCube);
    else if (0 == stricmp(args, "plane"))
        ok = editor.SetShape(CPreviewObject::sPlane);
    else
        ok = editor.SetShape(CPreviewObject::sModel, args);
    if (!ok)
        Msg("! %s: cannot show [%s] (a shape needs a texture selected, a model must exist)", name, args);
}

void command_set(CMaterialEditor& editor, LPCSTR name, LPCSTR args) {
    string256 key;
    LPCSTR value = args;
    u32 length = 0;
    while (*value && *value != ' ' && *value != '\t' && length + 1 < sizeof(key))
        key[length++] = *value++;
    key[length] = 0;
    while (*value == ' ' || *value == '\t' || *value == '=')
        ++value;
    if (!key[0] || !editor.SetValue(key, value))
        Msg("! %s <key> <value>: [%s] is not a key of the material with that value, or the texture has no material", name, args);
}

void command_get(CMaterialEditor& editor, LPCSTR name, LPCSTR args) {
    if (!editor.Texture().size()) {
        Msg("- material: no texture selected");
        return;
    }
    Msg("- material of %s: %s%s", editor.Texture().c_str(), editor.HasMaterial() ? "version 2" : "none",
        editor.Modified() ? ", not saved" : "");
    if (!editor.HasMaterial())
        return;
    for (LPCSTR const* key = material_keys; *key; ++key) {
        if (*args && 0 != xr_strcmp(args, *key))
            continue;
        string256 value;
        get_value(editor.Material(), *key, value);
        Msg("- material %s = %s", *key, value);
    }
}

void command_create(CMaterialEditor& editor, LPCSTR name, LPCSTR) {
    if (!editor.CreateMaterial())
        Msg("! %s: select a texture without a version 2 material first", name);
}

void command_save(CMaterialEditor& editor, LPCSTR name, LPCSTR) {
    if (!editor.Save())
        Msg("! %s: nothing was saved", name);
}

void command_revert(CMaterialEditor& editor, LPCSTR, LPCSTR) { editor.Revert(); }

void command_preset(CMaterialEditor& editor, LPCSTR name, LPCSTR args) {
    if (!*args) {
        for (u32 i = 0; i < editor.PresetCount(); ++i)
            Msg("- %s %u: %s (%s)%s", name, i + 1, editor.Preset(i).id.c_str(), editor.Preset(i).name.c_str(),
                int(i) == editor.CurrentPreset() ? " *" : "");
        return;
    }
    if (!editor.ApplyPreset(args))
        Msg("! %s: no preset [%s]", name, args);
}

void command_reload_shaders(CMaterialEditor& editor, LPCSTR, LPCSTR) { editor.ReloadShaders(); }
void command_screenshot(CMaterialEditor& editor, LPCSTR, LPCSTR) { editor.Screenshot(); }
} // namespace

CMaterialEditor* MaterialEditor() { return g_pGameLevel ? Level().MaterialEditor() : nullptr; }

shared_str CMaterialEditor::StartLevel() {
    shared_str level = kDefaultLevel;
    if (CInifile* ini = open_settings()) {
        if (ini->section_exist(kSection))
            level = read_text(*ini, kSection, "level", kDefaultLevel);
        xr_delete(ini);
    }
    return level;
}

void CMaterialEditor::RegisterConsoleCommands() {
    static CCC_Editor commands[] = {
        CCC_Editor("me_camera", command_camera, "camera pose, <x> <y> <z> <yaw> <pitch>"),
        CCC_Editor("me_select_texture", command_select, "the base texture to edit, as shaders name it"),
        CCC_Editor("me_shape", command_shape, "what the material is shown on: sphere, cube, plane or a model's name"),
        CCC_Editor("me_set", command_set, "a value of the material, <key> <value> as in the sidecar's [material]"),
        CCC_Editor("me_get", command_get, "prints the material, or one <key> of it"),
        CCC_Editor("me_create", command_create, "a new material for the selected texture"),
        CCC_Editor("me_save", command_save, "writes the material into the texture's sidecar LTX"),
        CCC_Editor("me_revert", command_revert, "the material as the sidecar LTX has it"),
        CCC_Editor("me_preset", command_preset, "a lighting preset by name or number; without one lists them"),
        CCC_Editor("me_reload_shaders", command_reload_shaders, "compiles the shaders again from their sources"),
        CCC_Editor("me_screenshot", command_screenshot, "the picture without the editor's windows, into the screenshots folder"),
    };
    for (CCC_Editor& command : commands)
        Console->AddCommand(&command);
}

CMaterialEditor::CMaterialEditor()
    : m_focus_radius(1.f), m_fly_speed(5.f), m_started(false), m_start_yaw(kDefaultYaw), m_start_pitch(kDefaultPitch),
      m_has_stage(false), m_has_material(false), m_saved_has_material(false), m_textures_listed(false), m_preset(-1),
      m_imgui_context(nullptr), m_drag_in_view(false), m_buttons_were_down(false), m_filter_changed(true),
      m_pick_slot(0), m_log_seen(0), m_screenshot(0), m_kind(tkNoSidecar) {
    m_focus_centre.set(0.f, 0.f, 0.f);
    m_start_position = kDefaultPosition;
    m_stage.set(0.f, 0.f, 0.f);
    m_search[0] = 0;
    m_model_name[0] = 0;
    for (bool& filter : m_filter)
        filter = true;
    LoadSettings();
    xr_imgui::SetGameDraw(&CMaterialEditor::DrawCallback);
}

CMaterialEditor::~CMaterialEditor() {
    xr_imgui::SetGameDraw(nullptr);
    DropLights();
    // what was not saved must not outlive the editor in the renderer
    if (m_texture.size() && Modified())
        ApplyDesc(m_texture.c_str(), m_saved_has_material, m_saved);
    m_object.Clear();
}

void CMaterialEditor::LoadSettings() {
    if (CInifile* ini = open_settings()) {
        if (ini->section_exist(kSection)) {
            if (ini->line_exist(kSection, "camera_position"))
                m_start_position = ini->r_fvector3(kSection, "camera_position");
            m_start_yaw = READ_IF_EXISTS(ini, r_float, kSection, "camera_yaw", m_start_yaw);
            m_start_pitch = READ_IF_EXISTS(ini, r_float, kSection, "camera_pitch", m_start_pitch);
            m_camera.SetFov(READ_IF_EXISTS(ini, r_float, kSection, "camera_fov", m_camera.Fov()));
            m_fly_speed = READ_IF_EXISTS(ini, r_float, kSection, "fly_speed", m_fly_speed);
            if (ini->line_exist(kSection, "stage_position")) {
                m_stage = ini->r_fvector3(kSection, "stage_position");
                m_has_stage = valid_pose(m_stage, 0.f, 0.f);
            }
            m_start_texture = texture_name(read_text(*ini, kSection, "texture", ""));
        }
        // the presets, in the order of the list
        if (LPCSTR list = ini->section_exist(kSection) ? read_text(*ini, kSection, kPresetList, nullptr) : nullptr) {
            string256 item;
            for (int i = 0, count = _GetItemCount(list); i < count; ++i) {
                _GetItem(list, i, item);
                if (!item[0])
                    continue;
                if (!ini->section_exist(item)) {
                    Msg("! material editor: %s lists the preset [%s] and has no such section", kSettingsFile, item);
                    continue;
                }
                SPreset preset;
                read_preset(*ini, item, preset);
                m_presets.push_back(preset);
            }
        }
        xr_delete(ini);
    }
    if (!valid_pose(m_start_position, m_start_yaw, m_start_pitch)) {
        Msg("! material editor: the camera pose in %s is not a pose, the default is used", kSettingsFile);
        m_start_position = kDefaultPosition;
        m_start_yaw = kDefaultYaw;
        m_start_pitch = kDefaultPitch;
    }
    if (m_presets.empty()) {
        // no file, or none in it: the day as the reference scenario has it
        SPreset preset;
        preset.id = "clear_noon";
        preset.name = "Clear noon";
        preset.weather = "default_clear";
        preset.minutes = 12 * 60;
        preset.wetness = 0.f;
        preset.has_stage = preset.has_camera = false;
        preset.camera_yaw = preset.camera_pitch = 0.f;
        m_presets.push_back(preset);
    }
    m_camera.SetPose(m_start_position, m_start_yaw, m_start_pitch, kStageDistance);
    SetFocus(m_camera.Target(), 1.f);
}

void CMaterialEditor::SetFocus(const Fvector& centre, float radius) {
    m_focus_centre = centre;
    m_focus_radius = radius;
}

// The first frame of the loaded level: the stage, the first preset, the texture the settings name
void CMaterialEditor::Start() {
    m_started = true;

    if (!m_has_stage) {
        // In front of the camera, a metre over the ground there
        m_stage = m_camera.Target();
        Fvector from = m_stage, down = { 0.f, -1.f, 0.f };
        from.y += 3.f;
        collide::rq_result hit;
        if (Level().ObjectSpace.RayPick(from, down, 30.f, collide::rqtStatic, hit, NULL))
            m_stage.y = from.y - hit.range + kStageHeight;
    }
    PlaceStage(m_stage);

    if (g_session.valid) {
        // the level was started again by "Reload shaders": the editor is as it was left
        g_session.valid = false;
        ApplyPreset(u32(g_session.preset));
        if (g_session.texture.size())
            SelectTexture(g_session.texture.c_str());
        if (g_session.shape != CPreviewObject::sSphere)
            SetShape(g_session.shape, g_session.model.c_str());
        SetView(kViews[g_session.view]);
        m_camera.SetPose(g_session.camera_position, g_session.camera_yaw, g_session.camera_pitch, g_session.camera_distance);
        return;
    }
    ApplyPreset(u32(0));

    if (m_start_texture.size() && !SelectTexture(m_start_texture.c_str()))
        Msg("! material editor: %s names the texture [%s] and the game has none", kSettingsFile, m_start_texture.c_str());
}

void CMaterialEditor::PlaceStage(const Fvector& centre) {
    m_object.SetPosition(centre);
    SetFocus(m_object.Centre(), m_object.Radius());
}

void CMaterialEditor::OnFrame() {
    if (!Level().bReady)
        return;
    if (!m_started)
        Start();

    // "Screenshot": the frame drawn after the request has no windows (Draw skips them); the next OnFrame finds
    // it in the back buffer and takes the picture
    if (m_screenshot == 2)
        m_screenshot = 1;
    else if (m_screenshot == 1) {
        m_screenshot = 0;
        ::Render->Screenshot();
    }

    if (!m_deferred.empty()) {
        xr_vector<std::function<void(CMaterialEditor&)>> actions;
        actions.swap(m_deferred);
        for (auto& action : actions)
            action(*this);
    }

    // A drag belongs to where it began: over the picture it moves the camera, over a window it is the window's
    const bool buttons_down =
        pInput && (pInput->iGetAsyncBtnState(0) || pInput->iGetAsyncBtnState(1) || pInput->iGetAsyncBtnState(2));
    if (!buttons_down)
        m_drag_in_view = false;
    else if (!m_buttons_were_down)
        m_drag_in_view = !MouseOverWindows();
    m_buttons_were_down = buttons_down;

    // Fly: the right mouse button held, and the movement keys
    if (m_drag_in_view && pInput->iGetAsyncBtnState(1) && !Console->bVisible && !g_bDisableAllInput && !KeyboardInWindows()) {
        float step = m_fly_speed * Device.fTimeDelta;
        if (pInput->iGetAsyncKeyState(DIK_LSHIFT) || pInput->iGetAsyncKeyState(DIK_RSHIFT))
            step *= kFastFactor;
        const float forward = float(!!pInput->iGetAsyncKeyState(DIK_W)) - float(!!pInput->iGetAsyncKeyState(DIK_S));
        const float right = float(!!pInput->iGetAsyncKeyState(DIK_D)) - float(!!pInput->iGetAsyncKeyState(DIK_A));
        const float up = float(!!pInput->iGetAsyncKeyState(DIK_E)) - float(!!pInput->iGetAsyncKeyState(DIK_Q));
        if (forward != 0.f || right != 0.f || up != 0.f)
            m_camera.FlyMove(forward * step, right * step, up * step);
    }

    m_camera.Update();
    UpdateLights();
}

void CMaterialEditor::OnMouseMove(int dx, int dy) {
    if (!pInput || !m_drag_in_view)
        return;
    // A growing yaw turns the view to the left (Fvector::setHP), a growing pitch turns it up
    if (pInput->iGetAsyncBtnState(1)) // right: look around, the view follows the mouse
        m_camera.FlyRotate(-float(dx) * kFlyRadiansPerPixel, -float(dy) * kFlyRadiansPerPixel);
    else if (pInput->iGetAsyncBtnState(0)) // left: around the target, the scene follows the mouse
        m_camera.OrbitRotate(-float(dx) * kOrbitRadiansPerPixel, -float(dy) * kOrbitRadiansPerPixel);
    else if (pInput->iGetAsyncBtnState(2)) // middle: the target follows the hand
        m_camera.OrbitPan(-float(dx) * kPanPerPixel, float(dy) * kPanPerPixel);
}

void CMaterialEditor::OnMouseWheel(int direction) {
    if (!MouseOverWindows())
        m_camera.OrbitZoom(direction > 0 ? 1.f : -1.f);
}

void CMaterialEditor::OnKeyboardPress(int dik) {
    if (KeyboardInWindows())
        return;
    if (dik == DIK_F && pInput && !pInput->iGetAsyncBtnState(1))
        FrameFocus();
}

// --- the texture and its material

bool CMaterialEditor::Modified() const {
    return m_has_material != m_saved_has_material || (m_has_material && !m_material.Equal(m_saved));
}

void CMaterialEditor::ApplyDesc(LPCSTR texture, bool has_material, const SMaterial& material) {
    IRender_interface::MaterialEditorDesc desc;
    desc.normal = material.normal.size() ? material.normal.c_str() : "";
    desc.surface = material.surface.size() ? material.surface.c_str() : "";
    desc.alpha_test = material.alpha_test;
    desc.tint = material.tint;
    desc.normal_strength = material.normal_strength;
    desc.roughness_scale = material.roughness_scale;
    desc.metallic_scale = material.metallic_scale;
    desc.specular = material.specular;
    desc.ao_strength = material.ao_strength;
    if (!::Render->MaterialEditorSet(texture, has_material ? &desc : nullptr)) {
        static bool said = false;
        if (!said)
            Msg("! material editor: this renderer has no version 2 materials, the DX11 one has (renderer_r4)");
        said = true;
    }
}

void CMaterialEditor::Apply(bool rebuild) {
    if (!m_texture.size())
        return;
    ApplyDesc(m_texture.c_str(), m_has_material, m_material);
    if (rebuild && m_object.Visible()) {
        m_object.Rebuild();
        SetFocus(m_object.Centre(), m_object.Radius());
    }
}

bool CMaterialEditor::SelectTexture(LPCSTR texture) {
    const shared_str name = texture_name(texture);
    if (!name.size() || !texture_exists(name.c_str()))
        return false;

    const bool on_model = m_object.Shape() == CPreviewObject::sModel &&
                          m_model_textures.end() != std::find(m_model_textures.begin(), m_model_textures.end(), name);
    bool rebuild_model = false;
    if (m_texture.size() && Modified()) {
        Msg("* material editor: the changes of %s were not saved and are dropped", m_texture.c_str());
        ApplyDesc(m_texture.c_str(), m_saved_has_material, m_saved);
        rebuild_model = true;
    }

    m_texture = name;
    m_saved_has_material = load_material(name.c_str(), m_saved);
    m_has_material = m_saved_has_material;
    m_material = m_saved;
    m_pick_slot = 0;

    if (on_model) {
        if (rebuild_model)
            m_object.Rebuild();
    } else {
        const CPreviewObject::EShape shape = m_object.Shape() == CPreviewObject::sModel ? CPreviewObject::sSphere : m_object.Shape();
        m_model_textures.clear();
        m_object.Show(shape, name.c_str(), nullptr);
    }
    SetFocus(m_object.Centre(), m_object.Radius());
    m_kind = texture_kind(name.c_str());
    Msg("* material editor: texture %s (%s)", name.c_str(), texture_kind_name(m_kind));
    return true;
}

bool CMaterialEditor::SetValue(LPCSTR key, LPCSTR value) {
    if (!m_has_material)
        return false;
    SMaterial material = m_material;
    if (!set_value(material, key, value))
        return false;
    SetMaterial(material);
    return true;
}

void CMaterialEditor::SetMaterial(const SMaterial& material) {
    if (!m_has_material)
        return;
    // What a compiled shader holds: the scalars and the tint are constants and need no new one
    const bool rebuild = material.normal != m_material.normal || material.surface != m_material.surface ||
                         material.alpha_test != m_material.alpha_test;
    const bool had_surface = m_material.surface.size() != 0, has_surface = material.surface.size() != 0;
    const bool scales_kept = fsimilar(material.roughness_scale, m_material.roughness_scale) &&
                             fsimilar(material.metallic_scale, m_material.metallic_scale);
    m_material = material;
    // With a surface texture the two scales multiply it; without one they are the roughness and the metallic.
    // When the texture comes or goes they start from the default of their new meaning, unless the same
    // change set them.
    if (had_surface != has_surface && scales_kept) {
        m_material.roughness_scale = has_surface ? 1.f : 0.6f;
        m_material.metallic_scale = has_surface ? 1.f : 0.f;
    }
    Apply(rebuild);
}

bool CMaterialEditor::CreateMaterial() {
    if (!m_texture.size() || m_has_material)
        return false;
    m_has_material = true;
    m_material.Reset();
    Apply(true);
    Msg("* material editor: a new material for %s, not saved yet", m_texture.c_str());
    return true;
}

bool CMaterialEditor::Save() {
    if (!m_texture.size() || !m_has_material)
        return false;
    string_path written;
    if (!save_material(m_texture.c_str(), m_material, written)) {
        Msg("! material editor: cannot write %s", written);
        return false;
    }
    m_saved = m_material;
    m_saved_has_material = true;
    m_kind = tkMaterialV2;
    SetTextureKind(m_texture.c_str(), tkMaterialV2);
    Msg("* material editor: saved %s", written);
    return true;
}

void CMaterialEditor::Revert() {
    if (!m_texture.size())
        return;
    m_saved_has_material = load_material(m_texture.c_str(), m_saved);
    m_has_material = m_saved_has_material;
    m_material = m_saved;
    m_kind = texture_kind(m_texture.c_str());
    Apply(true);
    Msg("* material editor: %s is as its file has it", m_texture.c_str());
}

bool CMaterialEditor::SetShape(CPreviewObject::EShape shape, LPCSTR model) {
    if (shape == CPreviewObject::sModel) {
        const shared_str name = texture_name(model);
        xr_vector<shared_str> textures;
        if (!model_textures(name.c_str(), textures))
            return false;
        if (!m_object.Show(shape, nullptr, name.c_str()))
            return false;
        m_model_textures = textures;
        if (m_model_textures.end() == std::find(m_model_textures.begin(), m_model_textures.end(), m_texture))
            SelectTexture(m_model_textures.front().c_str());
        else
            SetFocus(m_object.Centre(), m_object.Radius());
        return true;
    }
    m_model_textures.clear();
    const bool shown = m_object.Show(shape, m_texture.c_str(), nullptr);
    SetFocus(m_object.Centre(), m_object.Radius());
    return shown;
}

void CMaterialEditor::EnsureTextures() {
    if (m_textures_listed)
        return;
    m_textures_listed = true;
    list_textures(m_textures);
    m_filter_changed = true;
    Msg("* material editor: %u textures", u32(m_textures.size()));
}

void CMaterialEditor::SetTextureKind(LPCSTR texture, ETextureKind kind) {
    for (STextureEntry& entry : m_textures)
        if (0 == xr_strcmp(entry.name, texture)) {
            entry.kind = kind;
            m_filter_changed = true;
            return;
        }
}

// --- presets, lights, views

bool CMaterialEditor::ApplyPreset(LPCSTR id) {
    for (u32 i = 0; i < m_presets.size(); ++i)
        if (0 == stricmp(m_presets[i].id.c_str(), id))
            return ApplyPreset(i);
    const int number = atoi(id);
    return number >= 1 && ApplyPreset(u32(number - 1));
}

bool CMaterialEditor::ApplyPreset(u32 index) {
    if (index >= m_presets.size())
        return false;
    const SPreset& preset = m_presets[index];
    const bool was_elsewhere = m_preset >= 0 && (m_presets[m_preset].has_stage || m_presets[m_preset].has_camera);
    m_preset = int(index);

    // The second day of the level's time, so that the time is never zero. No life simulator runs in the
    // editor's level and with it no surge manager: a jump in time starts no emission here.
    const u64 time = u64(24 * 60 + preset.minutes) * 60 * 1000;
    Level().SetEnvironmentGameTimeFactor(time, kTimeFactor);
    CEnvironment& environment = g_pGamePersistent->Environment();
    environment.SetGameTime(float(preset.minutes * 60), kTimeFactor);
    environment.SetWeather(preset.weather.c_str(), true);
    environment.wetness_factor = preset.wetness;
    environment.wetness_game_time = -1.f; // the jump in time is not time it rained or dried for

    PlaceStage(preset.has_stage ? preset.stage : m_stage);
    if (preset.has_camera)
        m_camera.SetPose(preset.camera_position, preset.camera_yaw, preset.camera_pitch, kStageDistance);
    else if (preset.has_stage)
        FrameFocus();
    else if (was_elsewhere) // back from a preset with its own place
        m_camera.SetPose(m_start_position, m_start_yaw, m_start_pitch, kStageDistance);

    DropLights();
    m_lights = preset.lights;
    for (SLight& light : m_lights) {
        light.light = ::Render->light_create();
        light.light->set_type(light.spot ? IRender_Light::SPOT : IRender_Light::POINT);
        light.light->set_shadow(light.shadow);
        light.light->set_range(light.range);
        light.light->set_color(light.color.x, light.color.y, light.color.z);
        if (light.spot)
            light.light->set_cone(light.cone);
    }
    UpdateLights();
    for (SLight& light : m_lights)
        light.light->set_active(true);

    Msg("* material editor: preset %s (%s, %02u:%02u)", preset.id.c_str(), preset.weather.c_str(), preset.minutes / 60,
        preset.minutes % 60);
    return true;
}

void CMaterialEditor::UpdateLights() {
    if (m_lights.empty())
        return;
    Fvector forward = m_camera.Direction(), right, up;
    const Fvector world_up = { 0.f, 1.f, 0.f };
    right.crossproduct(world_up, forward);
    if (right.square_magnitude() < EPS)
        right.set(1.f, 0.f, 0.f);
    right.normalize();
    up.crossproduct(forward, right);

    for (SLight& light : m_lights) {
        Fvector position, direction;
        if (light.at_camera) {
            position = m_camera.Position();
            position.mad(right, light.offset.x).mad(up, light.offset.y).mad(forward, light.offset.z);
            direction = forward;
        } else {
            position.add(m_object.Position(), light.offset);
            direction = light.direction;
        }
        light.light->set_position(position);
        if (light.spot) {
            Fvector side;
            side.crossproduct(world_up, direction);
            if (side.square_magnitude() < EPS)
                side.set(1.f, 0.f, 0.f);
            side.normalize();
            light.light->set_rotation(direction, side);
        }
    }
}

void CMaterialEditor::DropLights() {
    for (SLight& light : m_lights)
        if (light.light) {
            light.light->set_active(false);
            light.light.destroy();
        }
    m_lights.clear();
}

bool CMaterialEditor::SetView(LPCSTR view) {
    for (int i = 0; i < int(sizeof(kViews) / sizeof(kViews[0])); ++i)
        if (0 == stricmp(kViews[i], view)) {
            string128 command;
            xr_sprintf(command, "r4_pbr_debug_view %s", kViews[i]);
            Console->Execute(command);
            return true;
        }
    return false;
}

int CMaterialEditor::CurrentView() const {
    LPCSTR view = Console->GetToken("r4_pbr_debug_view");
    for (int i = 0; view && i < int(sizeof(kViews) / sizeof(kViews[0])); ++i)
        if (0 == stricmp(kViews[i], view))
            return i;
    return 0;
}

void CMaterialEditor::ReloadShaders() {
    // The compiled shaders on the disk do not notice an edited source: from now on they are not read. A shader
    // in use is not compiled again, so everything that holds one lets go of it: the device restart makes the
    // renderer's own shaders anew, and the level is started again for those of its geometry and of the models.
    // The editor comes back as it is now, without what was not saved.
    if (m_texture.size() && Modified())
        Msg("* material editor: the changes of %s were not saved and are dropped", m_texture.c_str());
    g_session.valid = true;
    g_session.texture = m_texture;
    g_session.shape = m_object.Shape();
    g_session.model = m_object.Model();
    g_session.preset = (m_preset < 0 ? 0 : m_preset);
    g_session.view = CurrentView();
    g_session.camera_position = m_camera.Position();
    g_session.camera_yaw = m_camera.Yaw();
    g_session.camera_pitch = m_camera.Pitch();
    g_session.camera_distance = m_camera.Distance();

    // Models wait in the renderer's pool between levels with their shaders: those go too
    m_object.Clear();
    ::Render->models_Clear(TRUE);

    ::Render->ShaderCacheBypass(true);
    Msg("* material editor: reloading the shaders from their sources");
    string256 command;
    xr_sprintf(command, "start server(%s/single) client(localhost)", StartLevel().c_str());
    Console->Execute(command);
    Console->Execute("vid_restart");
}
