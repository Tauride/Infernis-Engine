#include "stdafx.h"
#include "MaterialEditor.h"
#include "../../xrEngine/IGame_Persistent.h"
#include "../../xrEngine/Environment.h"
#include "../../xrEngine/xr_ioconsole.h"
#include "../../xrRenderCommon/infernis_pbr_settings.h"

// xrCore marks memset/memmove/strcmp deprecated (C4995); imgui.h uses them.
#pragma warning(push)
#pragma warning(disable : 4995)
#include <imgui.h>
#include <imgui_internal.h>
#pragma warning(pop)

// The windows of the material editor. The picture is the game's own frame, drawn over the whole window as in a
// game; the windows are docked around a hole in the middle through which it is seen (a dock space with a
// see-through centre). The other way, the scene drawn into a texture and shown as an image in a window, would
// give a picture of exactly the window's size and aspect, and needs the renderer to draw to another target of
// another size than the screen: every render target and the HUD/UI path know one size today.
// What this way costs: the frame is drawn at full size though the windows cover its edges, and the middle of
// the picture is the middle of the game window, not of the hole.
//
// This DLL has its own copy of the ImGui code (a static library): the engine made the context and hands it over
// with every call (xr_imgui::SetGameDraw).

using namespace material_editor;

namespace {
const char* const kWindowPreview = "Preview";
const char* const kWindowDetails = "Material";
const char* const kWindowTextures = "Textures";
const char* const kWindowLog = "Log";

const char* const kViewNames[] = { "lit",     "base_color", "normal",   "roughness", "metallic",
                                   "ao",      "diffuse",    "specular", "material",  "specular_level" };
const char* const kViewLabels[] = { "Lit",       "Base colour",  "Normal",          "Roughness",      "Metallic",
                                    "AO",        "Diffuse light", "Specular light", "Shading model", "Specular level" };

bool pbr_rendering_on() {
    return infernis_pbr_rendering_enabled();
}

void tooltip(LPCSTR text) {
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", text);
}

// The first layout; after that the windows are where the user leaves them, until the game closes
void build_layout(ImGuiID dock, const ImGuiViewport* viewport) {
    ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace | ImGuiDockNodeFlags_PassthruCentralNode);
    ImGui::DockBuilderSetNodeSize(dock, viewport->WorkSize);
    ImGuiID centre = dock;
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Down, 0.27f, nullptr, &centre);
    const ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.21f, nullptr, &centre);
    const ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.30f, nullptr, &centre);
    ImGui::DockBuilderDockWindow(kWindowPreview, left);
    ImGui::DockBuilderDockWindow(kWindowDetails, right);
    ImGui::DockBuilderDockWindow(kWindowTextures, bottom);
    ImGui::DockBuilderDockWindow(kWindowLog, bottom);
    ImGui::DockBuilderFinish(dock);
}
} // namespace

void CMaterialEditor::DrawCallback(void* imgui_context) {
    if (CMaterialEditor* editor = MaterialEditor())
        editor->Draw(imgui_context);
}

bool CMaterialEditor::MouseOverWindows() const {
    if (!m_imgui_context)
        return false;
    ImGui::SetCurrentContext((ImGuiContext*)m_imgui_context);
    return ImGui::GetIO().WantCaptureMouse;
}

bool CMaterialEditor::KeyboardInWindows() const {
    if (!m_imgui_context)
        return false;
    ImGui::SetCurrentContext((ImGuiContext*)m_imgui_context);
    return ImGui::GetIO().WantTextInput;
}

void CMaterialEditor::Draw(void* imgui_context) {
    m_imgui_context = imgui_context;
    ImGui::SetCurrentContext((ImGuiContext*)imgui_context);
    if (!m_started)
        return; // the level is still loading
    if (m_screenshot)
        return; // this frame is the picture

    DrawToolbar();

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImGuiID dock = ImGui::GetID("material_editor_dock");
    const bool first_layout = !ImGui::DockBuilderGetNode(dock);
    if (first_layout)
        build_layout(dock, viewport);
    ImGui::DockSpaceOverViewport(dock, viewport, ImGuiDockNodeFlags_PassthruCentralNode);

    DrawPreviewPanel();
    DrawDetailsPanel();
    DrawLogPanel();
    DrawTexturesPanel();
    if (first_layout)
        ImGui::SetWindowFocus(kWindowTextures); // of the two tabs at the bottom
}

void CMaterialEditor::DrawToolbar() {
    if (!ImGui::BeginMainMenuBar())
        return;
    const bool can_save = m_texture.size() && m_has_material && Modified();

    ImGui::BeginDisabled(!can_save);
    if (ImGui::Button("Save"))
        Defer([](CMaterialEditor& editor) { editor.Save(); });
    ImGui::EndDisabled();
    tooltip("Writes [material] into the texture's sidecar LTX");

    ImGui::BeginDisabled(!m_texture.size() || !Modified());
    if (ImGui::Button("Revert"))
        Defer([](CMaterialEditor& editor) { editor.Revert(); });
    ImGui::EndDisabled();
    tooltip("Back to what the sidecar LTX has");

    ImGui::Separator();
    if (ImGui::Button("Reload shaders"))
        Defer([](CMaterialEditor& editor) { editor.ReloadShaders(); });
    tooltip("Compiles the shaders again from their sources (edited shaders)");
    if (ImGui::Button("Screenshot"))
        Screenshot();
    tooltip("The picture without the windows, into the screenshots folder");

    ImGui::Separator();
    ImGui::BeginDisabled(true);
    ImGui::Button("Bake textures");
    ImGui::EndDisabled();
    tooltip("Not in this version: the texture pipeline comes with the next stage");
    ImGui::BeginDisabled(true);
    ImGui::Button("Compare with legacy");
    ImGui::EndDisabled();
    tooltip("Not in this version");

    ImGui::Separator();
    if (m_texture.size())
        ImGui::Text("%s%s", m_texture.c_str(), Modified() ? "  (not saved)" : "");
    else
        ImGui::TextDisabled("no texture selected");

    // Exit sits at the right end of the bar; unsaved edits are asked about first.
    const char* exit_label = "Exit";
    const float exit_width = ImGui::CalcTextSize(exit_label).x + ImGui::GetStyle().FramePadding.x * 2.f;
    const float exit_x = ImGui::GetWindowWidth() - exit_width - ImGui::GetStyle().ItemSpacing.x;
    if (exit_x > ImGui::GetCursorPosX())
        ImGui::SetCursorPosX(exit_x);
    bool ask_exit = false;
    if (ImGui::Button(exit_label)) {
        if (m_texture.size() && Modified())
            ask_exit = true;
        else
            Defer([](CMaterialEditor&) { Console->Execute("quit"); });
    }
    tooltip("Closes the editor and the game");
    ImGui::EndMainMenuBar();

    const char* exit_popup = "Exit the material editor";
    if (ask_exit)
        ImGui::OpenPopup(exit_popup);
    if (ImGui::BeginPopupModal(exit_popup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("%s has changes that are not saved.", m_texture.c_str());
        if (m_has_material && ImGui::Button("Save and exit")) {
            Defer([](CMaterialEditor& editor) {
                editor.Save();
                Console->Execute("quit");
            });
            ImGui::CloseCurrentPopup();
        }
        if (m_has_material)
            ImGui::SameLine();
        if (ImGui::Button("Exit without saving")) {
            Defer([](CMaterialEditor&) { Console->Execute("quit"); });
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void CMaterialEditor::DrawPreviewPanel() {
    if (ImGui::Begin(kWindowPreview)) {
        ImGui::SeparatorText("Shown on");
        const CPreviewObject::EShape shape = m_object.Shape();
        for (int i = 0; i < CPreviewObject::sModel; ++i) {
            if (ImGui::RadioButton(i == 0 ? "Sphere" : i == 1 ? "Cube" : "Plane", shape == i)) {
                const CPreviewObject::EShape picked = CPreviewObject::EShape(i);
                Defer([picked](CMaterialEditor& editor) { editor.SetShape(picked); });
            }
        }
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 4.f);
        const bool entered =
            ImGui::InputTextWithHint("##model", "game model, e.g. dynamics\\balon\\bochka_close_1", m_model_name,
                                     sizeof(m_model_name), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if ((ImGui::Button("Show") || entered) && m_model_name[0]) {
            const shared_str model = m_model_name;
            Defer([model](CMaterialEditor& editor) {
                if (!editor.SetShape(CPreviewObject::sModel, model.c_str()))
                    Msg("! material editor: no model [%s] under meshes", model.c_str());
            });
        }
        if (shape == CPreviewObject::sModel) {
            ImGui::TextWrapped("%s", m_object.Model().c_str());
            ImGui::TextDisabled("its textures:");
            for (const shared_str& texture : m_model_textures)
                if (ImGui::Selectable(texture.c_str(), texture == m_texture)) {
                    const shared_str picked = texture;
                    Defer([picked](CMaterialEditor& editor) { editor.SelectTexture(picked.c_str()); });
                }
        }

        ImGui::SeparatorText("Lighting");
        LPCSTR current = m_preset >= 0 ? m_presets[m_preset].name.c_str() : "";
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        if (ImGui::BeginCombo("##preset", current)) {
            for (u32 i = 0; i < m_presets.size(); ++i)
                if (ImGui::Selectable(m_presets[i].name.c_str(), int(i) == m_preset))
                    Defer([i](CMaterialEditor& editor) { editor.ApplyPreset(i); });
            ImGui::EndCombo();
        }
        float wetness = g_pGamePersistent->Environment().wetness_factor;
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
        if (ImGui::SliderFloat("Wetness", &wetness, 0.f, 1.f, "%.2f"))
            g_pGamePersistent->Environment().wetness_factor = wetness;

        ImGui::SeparatorText("View");
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        const int view = CurrentView();
        if (ImGui::BeginCombo("##view", kViewLabels[view])) {
            for (int i = 0; i < int(sizeof(kViewNames) / sizeof(kViewNames[0])); ++i)
                if (ImGui::Selectable(kViewLabels[i], i == view))
                    Defer([i](CMaterialEditor& editor) { editor.SetView(kViewNames[i]); });
            ImGui::EndCombo();
        }

        ImGui::SeparatorText("Camera");
        if (ImGui::Button("Frame (F)"))
            FrameFocus();
        float fov = m_camera.Fov();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
        if (ImGui::SliderFloat("Field", &fov, 20.f, 100.f, "%.0f deg"))
            m_camera.SetFov(fov);
        ImGui::TextDisabled("left drag: orbit, wheel: zoom\nmiddle drag: pan\nright drag + WASD QE: fly");
    }
    ImGui::End();
}

void CMaterialEditor::DrawDetailsPanel() {
    if (ImGui::Begin(kWindowDetails)) {
        if (!pbr_rendering_on())
            ImGui::TextColored(ImVec4(1.f, 0.6f, 0.3f, 1.f),
                               "PBR rendering is off ([shader_extensions]\nenable_pbr_rendering): materials are not drawn.");
        if (!m_texture.size()) {
            ImGui::TextWrapped("Pick a base texture in the Textures window.");
        } else if (!m_has_material) {
            ImGui::TextWrapped("%s", m_texture.c_str());
            ImGui::TextDisabled("%s", texture_kind_name(m_kind));
            ImGui::Spacing();
            ImGui::TextWrapped("This texture has no version 2 material.");
            if (ImGui::Button("Create material"))
                Defer([](CMaterialEditor& editor) { editor.CreateMaterial(); });
        } else {
            SMaterial material = m_material;
            bool changed = false;
            const float label_width = ImGui::GetContentRegionAvail().x * 0.5f; // of the value; its name follows

            ImGui::TextWrapped("%s", m_texture.c_str());
            ImGui::TextDisabled(Modified() ? "version 2 material, not saved" : "version 2 material");

            ImGui::SeparatorText("Model");
            ImGui::BeginDisabled(true);
            int shading_model = 0;
            ImGui::SetNextItemWidth(label_width);
            ImGui::Combo("Shading model", &shading_model, "default\0");
            ImGui::EndDisabled();
            tooltip("The other shading models come with a later stage");
            int alpha_mode = material.alpha_test ? 1 : 0;
            ImGui::SetNextItemWidth(label_width);
            if (ImGui::Combo("Alpha mode", &alpha_mode, "opaque\0test\0")) {
                material.alpha_test = alpha_mode == 1;
                changed = true;
            }

            ImGui::SeparatorText("Textures");
            for (int slot = 1; slot <= 2; ++slot) {
                shared_str& name = slot == 1 ? material.normal : material.surface;
                ImGui::PushID(slot);
                ImGui::TextUnformatted(slot == 1 ? "Normal" : "Surface");
                ImGui::SameLine(ImGui::GetFontSize() * 4.5f);
                if (m_pick_slot == slot) {
                    if (ImGui::Button("Cancel"))
                        m_pick_slot = 0;
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(1.f, 0.85f, 0.2f, 1.f), "click a texture in the list");
                } else {
                    if (ImGui::Button("Pick"))
                        m_pick_slot = slot;
                    tooltip("Then click a texture in the Textures window");
                    ImGui::SameLine();
                    ImGui::BeginDisabled(!name.size());
                    if (ImGui::Button("Clear")) {
                        name = "";
                        changed = true;
                    }
                    ImGui::EndDisabled();
                }
                if (name.size())
                    ImGui::TextWrapped("%s", name.c_str());
                else
                    ImGui::TextDisabled(slot == 1 ? "none: a flat normal" : "none: the scalars are the values");
                ImGui::PopID();
            }

            ImGui::SeparatorText("Values");
            ImGui::SetNextItemWidth(label_width);
            changed |= ImGui::ColorEdit3("Base colour tint", &material.tint.x, ImGuiColorEditFlags_Float);
            ImGui::SetNextItemWidth(label_width);
            changed |= ImGui::SliderFloat("Normal strength", &material.normal_strength, 0.f, 8.f, "%.2f",
                                          ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetNextItemWidth(label_width);
            changed |= ImGui::SliderFloat("Roughness scale", &material.roughness_scale, 0.f, material.surface.size() ? 4.f : 1.f,
                                          "%.3f", ImGuiSliderFlags_AlwaysClamp);
            tooltip(material.surface.size() ? "Multiplies the surface texture's roughness" : "The roughness: there is no surface texture");
            ImGui::SetNextItemWidth(label_width);
            changed |= ImGui::SliderFloat("Metallic scale", &material.metallic_scale, 0.f, material.surface.size() ? 4.f : 1.f,
                                          "%.3f", ImGuiSliderFlags_AlwaysClamp);
            tooltip(material.surface.size() ? "Multiplies the surface texture's metallic" : "The metallic: there is no surface texture");
            ImGui::SetNextItemWidth(label_width);
            changed |= ImGui::SliderFloat("Specular", &material.specular, 0.f, 1.f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            tooltip("Reflectance of a dielectric: 0.5 is 4%");
            ImGui::SetNextItemWidth(label_width);
            changed |= ImGui::SliderFloat("AO strength", &material.ao_strength, 0.f, 1.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

            if (changed)
                Defer([material](CMaterialEditor& editor) { editor.SetMaterial(material); });

            ImGui::Spacing();
            ImGui::BeginDisabled(!Modified());
            if (ImGui::Button("Save"))
                Defer([](CMaterialEditor& editor) { editor.Save(); });
            ImGui::SameLine();
            if (ImGui::Button("Revert"))
                Defer([](CMaterialEditor& editor) { editor.Revert(); });
            ImGui::EndDisabled();
        }
    }
    ImGui::End();
}

void CMaterialEditor::DrawTexturesPanel() {
    if (ImGui::Begin(kWindowTextures)) {
        EnsureTextures();

        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.f);
        if (ImGui::InputTextWithHint("##search", "search", m_search, sizeof(m_search)))
            m_filter_changed = true;
        for (int kind = tkCount - 1; kind >= 0; --kind) {
            ImGui::SameLine();
            if (ImGui::Checkbox(texture_kind_name(ETextureKind(kind)), &m_filter[kind]))
                m_filter_changed = true;
        }

        if (m_filter_changed) {
            m_filter_changed = false;
            string256 needle;
            xr_strcpy(needle, m_search);
            xr_strlwr(needle);
            m_filtered.clear();
            for (u32 i = 0; i < m_textures.size(); ++i)
                if (m_filter[m_textures[i].kind] && (!needle[0] || strstr(m_textures[i].name.c_str(), needle)))
                    m_filtered.push_back(i);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%u of %u", u32(m_filtered.size()), u32(m_textures.size()));
        if (m_pick_slot) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.f, 0.85f, 0.2f, 1.f), "picking the %s texture", m_pick_slot == 1 ? "normal" : "surface");
        }

        if (ImGui::BeginChild("##list", ImVec2(0.f, 0.f), ImGuiChildFlags_Borders)) {
            const float kind_column = ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 9.f;
            ImGuiListClipper clipper;
            clipper.Begin(int(m_filtered.size()));
            while (clipper.Step())
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    const STextureEntry& entry = m_textures[m_filtered[row]];
                    ImGui::PushID(row);
                    if (ImGui::Selectable(entry.name.c_str(), entry.name == m_texture)) {
                        const shared_str name = entry.name;
                        const int slot = m_pick_slot;
                        m_pick_slot = 0;
                        if (slot)
                            Defer([name, slot](CMaterialEditor& editor) {
                                if (!editor.HasMaterial())
                                    return;
                                SMaterial material = editor.Material();
                                (slot == 1 ? material.normal : material.surface) = name;
                                editor.SetMaterial(material);
                            });
                        else
                            Defer([name](CMaterialEditor& editor) { editor.SelectTexture(name.c_str()); });
                    }
                    ImGui::SameLine(kind_column);
                    ImGui::TextDisabled("%s", texture_kind_name(entry.kind));
                    ImGui::PopID();
                }
        }
        ImGui::EndChild();
    }
    ImGui::End();
}

void CMaterialEditor::DrawLogPanel() {
    // copied under the log's lock: other threads write the log
    const u32 before = u32(m_log.size());
    m_log_seen = LogLines(m_log_seen, m_log);
    if (ImGui::Begin(kWindowLog)) {
        ImGuiListClipper clipper;
        clipper.Begin(int(m_log.size()));
        while (clipper.Step())
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const std::string& line = m_log[row];
                const char mark = line.empty() ? ' ' : line[0];
                if (mark == '!')
                    ImGui::TextColored(ImVec4(1.f, 0.45f, 0.4f, 1.f), "%s", line.c_str());
                else if (mark == '~')
                    ImGui::TextColored(ImVec4(1.f, 0.85f, 0.3f, 1.f), "%s", line.c_str());
                else
                    ImGui::TextUnformatted(line.c_str());
            }
        // stays at the end while it is there
        if (before != m_log.size() && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - ImGui::GetFontSize() * 2.f)
            ImGui::SetScrollHereY(1.f);
    }
    ImGui::End();
}
