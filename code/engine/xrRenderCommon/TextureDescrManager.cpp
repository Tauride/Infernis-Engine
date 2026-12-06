#include "stdafx.h"
#pragma hdrstop
#include "TextureDescrManager.h"
#include "ETextureParams.h"

float r__dtex_range = 50.f;

class cl_dt_scaler : public R_constant_setup {
public:
    float scale;

    cl_dt_scaler(float s) : scale(s) {}
    void setup(R_constant* C) override { 
        RCache.set_c(C, scale, scale, scale, 1.f / r__dtex_range); 
    }
};

// One float4 of a version 2 material, set when the pass is applied. No shader is recompiled for a new value.
class cl_material_vector : public R_constant_setup {
public:
    Fvector4 value;

    cl_material_vector() { value.set(1.f, 1.f, 1.f, 1.f); }
    void setup(R_constant* C) override { RCache.set_c(C, value.x, value.y, value.z, value.w); }
};

namespace {
constexpr LPCSTR texture_ltx_section = "texture";
constexpr LPCSTR material_ltx_section = "material";
constexpr u32 material_ltx_version = 2;
constexpr LPCSTR texture_ltx_legacy_section = "texture_material";

void fix_texture_description_name(LPSTR fn) {
    LPSTR _ext = strext(fn);
    if (_ext &&
        (0 == stricmp(_ext, ".tga") || 0 == stricmp(_ext, ".thm") ||
         0 == stricmp(_ext, ".ltx") || 0 == stricmp(_ext, ".dds") ||
         0 == stricmp(_ext, ".bmp") || 0 == stricmp(_ext, ".ogm")))
        *_ext = 0;
}

LPCSTR find_texture_ltx_section(const CInifile& ini) {
    if (ini.section_exist(texture_ltx_section))
        return texture_ltx_section;
    if (ini.section_exist(texture_ltx_legacy_section))
        return texture_ltx_legacy_section;
    return nullptr;
}

bool read_texture_type(LPCSTR value, STextureParams::ETType& result) {
    if (0 == stricmp(value, "image"))
        result = STextureParams::ttImage;
    else if (0 == stricmp(value, "cube_map") || 0 == stricmp(value, "cubemap"))
        result = STextureParams::ttCubeMap;
    else if (0 == stricmp(value, "bump_map") || 0 == stricmp(value, "bump"))
        result = STextureParams::ttBumpMap;
    else if (0 == stricmp(value, "normal_map") || 0 == stricmp(value, "normal"))
        result = STextureParams::ttNormalMap;
    else if (0 == stricmp(value, "terrain"))
        result = STextureParams::ttTerrain;
    else
        return false;
    return true;
}

bool read_texture_material(LPCSTR value, STextureParams::ETMaterial& result) {
    if (0 == stricmp(value, "oren_nayar_blin") || 0 == stricmp(value, "oren_nayar_blinn"))
        result = STextureParams::tmOrenNayar_Blin;
    else if (0 == stricmp(value, "blin_phong") || 0 == stricmp(value, "blinn_phong"))
        result = STextureParams::tmBlin_Phong;
    else if (0 == stricmp(value, "phong_metal"))
        result = STextureParams::tmPhong_Metal;
    else if (0 == stricmp(value, "metal_oren_nayar"))
        result = STextureParams::tmMetal_OrenNayar;
    else if (0 == stricmp(value, "pbr"))
        result = STextureParams::tmPBR_Material;
    else
        return false;
    return true;
}

bool read_bump_mode(LPCSTR value, STextureParams::ETBumpMode& result) {
    if (0 == stricmp(value, "none"))
        result = STextureParams::tbmNone;
    else if (0 == stricmp(value, "use") || 0 == stricmp(value, "bump"))
        result = STextureParams::tbmUse;
    else if (0 == stricmp(value, "parallax") || 0 == stricmp(value, "use_parallax"))
        result = STextureParams::tbmUseParallax;
    else
        return false;
    return true;
}
} // namespace

void CTextureDescrMngr::LoadTHM(LPCSTR initial, map_TP& texture_params) {
    FS_FileSet flist;
    FS.file_list(flist, initial, FS_ListFiles, "*.thm");
    
#ifdef DEBUG
    Msg("count of .thm files=%d", flist.size());
#endif

    STextureParams tp;
    string_path fn;

    // C++11 Range-based for loop
    for (const auto& file : flist) {
        FS.update_path(fn, initial, file.name.c_str());
        
        IReader* F = FS.r_open(fn);
        if (!F) continue; // Захист від відсутніх файлів

        xr_strcpy(fn, file.name.c_str());
        fix_texture_description_name(fn);

        // МАКСИМАЛЬНА БЕЗПЕКА: Замість вильоту гри (R_ASSERT), просто пропускаємо битий файл
        if (!F->find_chunk(THM_CHUNK_TYPE)) {
            FS.r_close(F);
            continue;
        }

        F->r_u32();
        tp.Clear();
        tp.Load(*F);
        FS.r_close(F);

        texture_params[fn] = tp;
    }
}

void CTextureDescrMngr::LoadLTX(LPCSTR initial, map_TP& texture_params) {
    FS_FileSet flist;
    FS.file_list(flist, initial, FS_ListFiles, "*.ltx");

#ifdef DEBUG
    Msg("count of texture .ltx files=%d", flist.size());
#endif

    string_path full_path;
    string_path texture_name;

    for (const auto& file : flist) {
        FS.update_path(full_path, initial, file.name.c_str());
        CInifile ini(full_path, TRUE, TRUE, FALSE);
        LPCSTR section = find_texture_ltx_section(ini);
        const bool has_material = ini.section_exist(material_ltx_section);
        if (!section && !has_material)
            continue;

        xr_strcpy(texture_name, file.name.c_str());
        fix_texture_description_name(texture_name);

        if (has_material) {
            // A texture nothing else describes gets its legacy material from the scalars; a .thm or a
            // [texture] section keeps the say.
            const bool undescribed = !section && texture_params.find(texture_name) == texture_params.end();
            LoadMaterial(ini, texture_name, undescribed ? &texture_params[texture_name] : nullptr);
        }
        if (!section)
            continue;

        STextureParams& tp = texture_params[texture_name];

        if (ini.line_exist(section, "type")) {
            LPCSTR value = ini.r_string(section, "type");
            if (!read_texture_type(value, tp.type))
                Msg("! Texture LTX [%s]: unknown type [%s]", texture_name, value);
        }

        if (ini.line_exist(section, "material")) {
            LPCSTR value = ini.r_string(section, "material");
            if (!read_texture_material(value, tp.material))
                Msg("! Texture LTX [%s]: unknown material [%s]", texture_name, value);
        }
        if (ini.line_exist(section, "material_weight"))
            tp.material_weight = clampr(ini.r_float(section, "material_weight"), 0.f, 1.f);

        if (ini.line_exist(section, "detail_texture"))
            tp.detail_name = ini.r_string(section, "detail_texture");
        if (ini.line_exist(section, "detail_scale"))
            tp.detail_scale = std::max(ini.r_float(section, "detail_scale"), EPS_S);
        if (ini.line_exist(section, "detail_diffuse"))
            tp.flags.set(STextureParams::flDiffuseDetail,
                         ini.r_bool(section, "detail_diffuse"));
        if (ini.line_exist(section, "detail_bump"))
            tp.flags.set(STextureParams::flBumpDetail,
                         ini.r_bool(section, "detail_bump"));

        if (ini.line_exist(section, "bump_mode")) {
            LPCSTR value = ini.r_string(section, "bump_mode");
            if (!read_bump_mode(value, tp.bump_mode))
                Msg("! Texture LTX [%s]: unknown bump mode [%s]", texture_name, value);
        }
        if (ini.line_exist(section, "bump_texture"))
            tp.bump_name = ini.r_string(section, "bump_texture");
    }
}

void CTextureDescrMngr::LoadMaterial(const CInifile& ini, LPCSTR texture_name,
                                     STextureParams* legacy_fallback) {
    LPCSTR section = material_ltx_section;
    LPCSTR version_value = ini.line_exist(section, "version") ? ini.r_string(section, "version") : nullptr;
    const u32 version = version_value ? u32(atoi(version_value)) : 0;
    if (version != material_ltx_version) {
        Msg("! Texture LTX [%s]: [material] needs version = %d, the section is ignored", texture_name,
            material_ltx_version);
        return;
    }

    // nullptr for a key that is absent or left empty ("normal =")
    auto read_string = [&](LPCSTR key) -> LPCSTR {
        LPCSTR value = ini.line_exist(section, key) ? ini.r_string(section, key) : nullptr;
        return value && value[0] ? value : nullptr;
    };
    auto read_float = [&](LPCSTR key, float fallback, float low, float high) {
        return read_string(key) ? clampr(ini.r_float(section, key), low, high) : fallback;
    };
    auto read_texture = [&](LPCSTR key) {
        string_path name = "";
        if (LPCSTR value = read_string(key)) {
            xr_strcpy(name, value);
            fix_texture_description_name(name);
            strlwr(name);
        }
        return shared_str(name);
    };

    material_desc desc;

    // The other shading models and blending come with later stages: say so and draw the default.
    if (LPCSTR value = read_string("shading_model"))
        if (0 != stricmp(value, "default"))
            Msg("! Texture LTX [%s]: shading_model [%s] is not supported yet, using default", texture_name,
                value);
    if (LPCSTR value = read_string("alpha_mode")) {
        if (0 == stricmp(value, "test"))
            desc.m_alpha_test = true;
        else if (0 != stricmp(value, "opaque"))
            Msg("! Texture LTX [%s]: alpha_mode [%s] is not supported yet, using opaque", texture_name,
                value);
    }

    desc.m_normal = read_texture("normal");
    desc.m_surface = read_texture("surface");

    // A surface texture is multiplied by the scalars. Without one the texture reads as white, so the
    // scalars are the values: their defaults are then the defaults of the parameters.
    const bool has_surface = desc.m_surface.size() != 0;
    Fvector3 tint = { 1.f, 1.f, 1.f };
    if (read_string("base_color_tint"))
        tint = ini.r_fvector3(section, "base_color_tint");
    const float normal_strength = read_float("normal_strength", 1.f, 0.f, 8.f);
    const float roughness = read_float("roughness_scale", has_surface ? 1.f : 0.6f, 0.f, 4.f);
    const float metallic = read_float("metallic_scale", has_surface ? 1.f : 0.f, 0.f, 4.f);
    const float specular = read_float("specular", 0.5f, 0.f, 1.f);
    const float ao_strength = read_float("ao_strength", 1.f, 0.f, 1.f);

    material_constants& constants = m_material_constants[texture_name];
    if (!constants.tint) {
        constants.tint = xr_new<cl_material_vector>();
        constants.scales = xr_new<cl_material_vector>();
    }
    constants.tint->value.set(std::max(tint.x, 0.f), std::max(tint.y, 0.f), std::max(tint.z, 0.f),
                              normal_strength);
    constants.scales->value.set(roughness, metallic, specular, ao_strength);
    desc.m_tint = constants.tint;
    desc.m_scales = constants.scales;

    m_materials[texture_name] = desc;

    if (legacy_fallback && !has_surface) {
        // Renderers without the PBR path light the texture with a legacy material from the scalars:
        // metal for a metallic one, otherwise the shinier the smoother (Oren-Nayar .. Blinn .. Phong).
        // With a surface texture the scalars are only multipliers and the default material stays.
        const float legacy = metallic >= 0.5f ? 2.5f : 2.f * (1.f - clampr(roughness, 0.f, 1.f));
        legacy_fallback->material = STextureParams::ETMaterial(iFloor(legacy));
        legacy_fallback->material_weight = legacy - floorf(legacy);
    }
}

void CTextureDescrMngr::SetMaterialV2(LPCSTR texture_name, LPCSTR normal, LPCSTR surface, bool alpha_test,
                                      const Fvector4& tint, const Fvector4& scales) {
    auto texture = [](LPCSTR value) {
        string_path name = "";
        if (value && value[0]) {
            xr_strcpy(name, value);
            fix_texture_description_name(name);
            strlwr(name);
        }
        return shared_str(name);
    };
    material_desc desc;
    desc.m_normal = texture(normal);
    desc.m_surface = texture(surface);
    desc.m_alpha_test = alpha_test;

    material_constants& constants = m_material_constants[texture_name];
    if (!constants.tint) {
        constants.tint = xr_new<cl_material_vector>();
        constants.scales = xr_new<cl_material_vector>();
    }
    // the ranges LoadMaterial keeps the sidecar's values in
    constants.tint->value.set(std::max(tint.x, 0.f), std::max(tint.y, 0.f), std::max(tint.z, 0.f),
                              clampr(tint.w, 0.f, 8.f));
    constants.scales->value.set(clampr(scales.x, 0.f, 4.f), clampr(scales.y, 0.f, 4.f), clampr(scales.z, 0.f, 1.f),
                                clampr(scales.w, 0.f, 1.f));
    desc.m_tint = constants.tint;
    desc.m_scales = constants.scales;
    m_materials[texture_name] = desc;
}

// The constants stay: passes compiled with the material hold their pointers
void CTextureDescrMngr::RemoveMaterialV2(LPCSTR texture_name) { m_materials.erase(texture_name); }

void CTextureDescrMngr::ApplyTextureParams(const map_TP& texture_params) {
    m_texture_details.clear();

    for (const auto& [texture_name, tp] : texture_params) {
        if (STextureParams::ttImage != tp.type && STextureParams::ttTerrain != tp.type &&
            STextureParams::ttNormalMap != tp.type)
            continue;

        texture_desc& desc = m_texture_details[texture_name];

        if (tp.detail_name.size() &&
            tp.flags.is_any(STextureParams::flDiffuseDetail | STextureParams::flBumpDetail)) {
            desc.bHasAssoc = true;
            desc.assoc.detail_name = tp.detail_name;
            desc.assoc.usage = 0;

            if (tp.flags.is(STextureParams::flDiffuseDetail))
                desc.assoc.usage |= (1 << 0);
            if (tp.flags.is(STextureParams::flBumpDetail))
                desc.assoc.usage |= (1 << 1);

            cl_dt_scaler*& dts = m_detail_scalers[texture_name];
            if (dts) {
                dts->scale = tp.detail_scale;
            } else {
                dts = xr_new<cl_dt_scaler>(tp.detail_scale);
            }
        }

        desc.bHasSpec = true;
        const bool isPBR = tp.material == STextureParams::tmPBR_Material;

        // The legacy renderers address a four-slice material LUT. PBR is a
        // texture-layout marker, not a fifth LUT slice, so give R2/R3 a
        // defined Blinn fallback instead of letting material 4 wrap around.
        desc.spec.m_material = isPBR
            ? float(STextureParams::tmBlin_Phong)
            : tp.material + tp.material_weight;
        desc.spec.m_use_steep_parallax = false;
        desc.spec.m_use_pbr = isPBR;

        if (tp.bump_mode == STextureParams::tbmUse) {
            desc.spec.m_bump_name = tp.bump_name;
        } else if (tp.bump_mode == STextureParams::tbmUseParallax) {
            desc.spec.m_bump_name = tp.bump_name;
            desc.spec.m_use_steep_parallax = true;
        }
    }
}

void CTextureDescrMngr::Load() {
#ifdef DEBUG
    CTimer TT;
    TT.Start();
#endif

    map_TP texture_params;

    // THM remains the compatibility baseline. Sidecar LTX files are applied
    // afterwards and therefore override only the keys explicitly present in
    // them. A texture can also be described entirely by LTX without a THM.
    LoadTHM("$game_textures$", texture_params);
    LoadTHM("$level$", texture_params);
    m_materials.clear();
    LoadLTX("$game_textures$", texture_params);
    LoadLTX("$level$", texture_params);
    ApplyTextureParams(texture_params);

#ifdef DEBUG
    Msg("load time=%d ms", TT.GetElapsed_ms());
#endif
}

void CTextureDescrMngr::UnLoad() {
    // Всі структури тепер живуть всередині map і знищуються автоматично!
    // Ми позбулися тисяч xr_delete, що радикально прискорює вивантаження рівня.
    m_texture_details.clear();
    m_materials.clear();
}

CTextureDescrMngr::~CTextureDescrMngr() {
    // C++17 Structured Bindings
    for (auto& [key, scaler] : m_detail_scalers) {
        xr_delete(scaler);
    }
    m_detail_scalers.clear();

    for (auto& [key, constants] : m_material_constants) {
        xr_delete(constants.tint);
        xr_delete(constants.scales);
    }
    m_material_constants.clear();
}

const CTextureDescrMngr::material_desc* CTextureDescrMngr::GetMaterialV2(const shared_str& tex_name) const {
    const auto it = m_materials.find(tex_name);
    return it != m_materials.end() ? &it->second : nullptr;
}

shared_str CTextureDescrMngr::GetBumpName(const shared_str& tex_name) const {
    const auto it = m_texture_details.find(tex_name);
    if (it != m_texture_details.end() && it->second.bHasSpec) {
        return it->second.spec.m_bump_name;
    }
    return "";
}

BOOL CTextureDescrMngr::UseSteepParallax(const shared_str& tex_name) const {
    const auto it = m_texture_details.find(tex_name);
    if (it != m_texture_details.end() && it->second.bHasSpec) {
        return it->second.spec.m_use_steep_parallax;
    }
    return FALSE;
}

BOOL CTextureDescrMngr::UsePBRTextures(const shared_str& tex_name) const {
    const auto it = m_texture_details.find(tex_name);
    if (it != m_texture_details.end() && it->second.bHasSpec) {
        return it->second.spec.m_use_pbr;
    }
    return FALSE;
}

float CTextureDescrMngr::GetMaterial(const shared_str& tex_name) const {
    const auto it = m_texture_details.find(tex_name);
    if (it != m_texture_details.end() && it->second.bHasSpec) {
        return it->second.spec.m_material;
    }
    return 1.0f;
}

void CTextureDescrMngr::GetTextureUsage(const shared_str& tex_name, BOOL& bDiffuse, BOOL& bBump) const {
    const auto it = m_texture_details.find(tex_name);
    if (it != m_texture_details.end() && it->second.bHasAssoc) {
        const u8 usage = it->second.assoc.usage;
        bDiffuse = !!(usage & (1 << 0));
        bBump = !!(usage & (1 << 1));
    }
}

BOOL CTextureDescrMngr::GetDetailTexture(const shared_str& tex_name, LPCSTR& res, R_constant_setup*& CS) const {
    const auto it = m_texture_details.find(tex_name);
    if (it != m_texture_details.end() && it->second.bHasAssoc) {
        res = it->second.assoc.detail_name.c_str();
        const auto it2 = m_detail_scalers.find(tex_name);
        CS = (it2 != m_detail_scalers.end()) ? it2->second : nullptr;
        return TRUE;
    }
    return FALSE;
}
