#include "stdafx.h"
#include "MaterialEditor.h"
#include "../Level.h"
#include "../../xrEngine/material_editor_mode.h"
#include "../../xrEngine/xr_input.h"
#include "../../xrEngine/xr_ioconsole.h"
#include "../../xrEngine/xr_ioc_cmd.h"

extern bool g_bDisableAllInput;

namespace {
const char* const kSettingsFile = "infernis_engine\\material_editor_presets.ltx";
const char* const kSection = "editor";

// Defaults: an open place near the Zaton start, the one the PBR reference scenario uses.
const char* const kDefaultLevel = "zaton";
const Fvector kDefaultPosition = { 256.24f, 21.4f, 550.82f };
const float kDefaultYaw = 3.1416f;
const float kDefaultPitch = -0.25f;

const float kOrbitRadiansPerPixel = 0.005f;
const float kFlyRadiansPerPixel = 0.003f;
const float kPanPerPixel = 1.f / 720.f; // one picture height for 720 pixels of mouse travel
const float kFastFactor = 4.f;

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

// me_camera                       prints the pose
// me_camera <x> <y> <z> <yaw> <pitch>   sets it (radians); commas between the numbers are fine too
class CCC_EditorCamera : public IConsole_Command {
public:
    CCC_EditorCamera(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = TRUE; }

    virtual void Execute(LPCSTR args) {
        CMaterialEditor* editor = MaterialEditor();
        if (!editor) {
            Msg("! %s works in the material editor only (-material_editor)", cName);
            return;
        }
        CEditorCamera& camera = editor->Camera();
        if (!args || !*args) {
            const Fvector& p = camera.Position();
            Msg("- %s %.2f %.2f %.2f %.4f %.4f", cName, p.x, p.y, p.z, camera.Yaw(), camera.Pitch());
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
            Msg("! %s <x> <y> <z> <yaw> <pitch>", cName);
            return;
        }
        camera.SetPose(p, yaw, pitch);
    }
    virtual void Save(IWriter*) {} // the editor's state is not a game setting
    virtual void Info(TInfo& I) { xr_strcpy(I, "material editor: camera pose, <x> <y> <z> <yaw> <pitch>"); }
};
} // namespace

CMaterialEditor* MaterialEditor() { return g_pGameLevel ? Level().MaterialEditor() : nullptr; }

shared_str CMaterialEditor::StartLevel() {
    shared_str level = kDefaultLevel;
    if (CInifile* ini = open_settings()) {
        if (ini->line_exist(kSection, "level"))
            level = ini->r_string(kSection, "level");
        xr_delete(ini);
    }
    return level;
}

void CMaterialEditor::RegisterConsoleCommands() { CMD1(CCC_EditorCamera, "me_camera"); }

CMaterialEditor::CMaterialEditor() : m_focus_radius(1.f), m_fly_speed(5.f) {
    m_focus_centre.set(0.f, 0.f, 0.f);
    LoadSettings();
}

CMaterialEditor::~CMaterialEditor() {}

void CMaterialEditor::LoadSettings() {
    Fvector position = kDefaultPosition;
    float yaw = kDefaultYaw, pitch = kDefaultPitch;

    if (CInifile* ini = open_settings()) {
        if (ini->section_exist(kSection)) {
            if (ini->line_exist(kSection, "camera_position"))
                position = ini->r_fvector3(kSection, "camera_position");
            yaw = READ_IF_EXISTS(ini, r_float, kSection, "camera_yaw", yaw);
            pitch = READ_IF_EXISTS(ini, r_float, kSection, "camera_pitch", pitch);
            m_camera.SetFov(READ_IF_EXISTS(ini, r_float, kSection, "camera_fov", m_camera.Fov()));
            m_fly_speed = READ_IF_EXISTS(ini, r_float, kSection, "fly_speed", m_fly_speed);
        }
        xr_delete(ini);
    }
    if (!valid_pose(position, yaw, pitch)) {
        Msg("! material editor: the camera pose in %s is not a pose, the default is used", kSettingsFile);
        position = kDefaultPosition;
        yaw = kDefaultYaw;
        pitch = kDefaultPitch;
    }
    m_camera.SetPose(position, yaw, pitch);
    SetFocus(m_camera.Target(), 1.f);
}

void CMaterialEditor::SetFocus(const Fvector& centre, float radius) {
    m_focus_centre = centre;
    m_focus_radius = radius;
}

void CMaterialEditor::OnFrame() {
    if (!Level().bReady)
        return;

    // Fly: the right mouse button held, and the movement keys
    if (pInput && pInput->iGetAsyncBtnState(1) && !Console->bVisible && !g_bDisableAllInput) {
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
}

void CMaterialEditor::OnMouseMove(int dx, int dy) {
    if (!pInput)
        return;
    // A growing yaw turns the view to the left (Fvector::setHP), a growing pitch turns it up
    if (pInput->iGetAsyncBtnState(1)) // right: look around, the view follows the mouse
        m_camera.FlyRotate(-float(dx) * kFlyRadiansPerPixel, -float(dy) * kFlyRadiansPerPixel);
    else if (pInput->iGetAsyncBtnState(0)) // left: around the target, the scene follows the mouse
        m_camera.OrbitRotate(-float(dx) * kOrbitRadiansPerPixel, -float(dy) * kOrbitRadiansPerPixel);
    else if (pInput->iGetAsyncBtnState(2)) // middle: the target follows the hand
        m_camera.OrbitPan(-float(dx) * kPanPerPixel, float(dy) * kPanPerPixel);
}

void CMaterialEditor::OnMouseWheel(int direction) { m_camera.OrbitZoom(direction > 0 ? 1.f : -1.f); }

void CMaterialEditor::OnKeyboardPress(int dik) {
    if (dik == DIK_F && pInput && !pInput->iGetAsyncBtnState(1))
        FrameFocus();
}
