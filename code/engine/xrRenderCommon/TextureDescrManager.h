#ifndef _TextureDescrManager_included_
#define _TextureDescrManager_included_
#pragma once

#include "ETextureParams.h"

class cl_dt_scaler;
class cl_material_vector;

class CTextureDescrMngr {
    struct texture_assoc {
        shared_str detail_name;
        u8 usage{ 0 };
    };

    struct texture_spec {
        shared_str m_bump_name;
        float m_material{ 1.0f };
        bool m_use_steep_parallax{ false };
        bool m_use_pbr{ false };
    };

    // МАКСИМАЛЬНА ОПТИМІЗАЦІЯ: Inline-зберігання даних замість вказівників.
    // Це економить тисячі викликів xr_new / xr_delete при завантаженні рівнів!
    struct texture_desc {
        texture_assoc assoc;
        texture_spec spec;
        bool bHasAssoc{ false };
        bool bHasSpec{ false };
    };

    using map_TD = xr_map<shared_str, texture_desc>;
    using map_CS = xr_map<shared_str, cl_dt_scaler*>;
    using map_TP = xr_map<shared_str, STextureParams>;

    map_TD m_texture_details;
    map_CS m_detail_scalers;

public:
    // A [material] section with version = 2 in the sidecar LTX of a base texture (wiki/PBR_MATERIALS.md).
    // The scalars reach the G-buffer shader as two constants, bound per texture like the detail scale.
    struct material_desc {
        shared_str m_normal;       // "" = a flat normal
        shared_str m_surface;      // "" = no surface texture, the scalars are the values
        bool m_alpha_test{ false };
        R_constant_setup* m_tint{ nullptr };   // ie_material_tint: base colour tint, normal strength
        R_constant_setup* m_scales{ nullptr }; // ie_material_scales: roughness, metallic, specular, AO strength
    };

private:
    struct material_constants {
        cl_material_vector* tint{ nullptr };
        cl_material_vector* scales{ nullptr };
    };
    using map_MD = xr_map<shared_str, material_desc>;
    using map_MC = xr_map<shared_str, material_constants>;

    map_MD m_materials;
    map_MC m_material_constants; // kept until the manager goes: compiled passes hold the pointers

    void LoadMaterial(const CInifile& ini, LPCSTR texture_name, STextureParams* legacy_fallback);

    void LoadTHM(LPCSTR initial, map_TP& texture_params);
    void LoadLTX(LPCSTR initial, map_TP& texture_params);
    void ApplyTextureParams(const map_TP& texture_params);

public:
    CTextureDescrMngr() = default;
    ~CTextureDescrMngr();
    
    void Load();
    void UnLoad();

public:
    [[nodiscard]] shared_str GetBumpName(const shared_str& tex_name) const;
    [[nodiscard]] float GetMaterial(const shared_str& tex_name) const;
    [[nodiscard]] BOOL UseSteepParallax(const shared_str& tex_name) const;
    [[nodiscard]] BOOL UsePBRTextures(const shared_str& tex_name) const;
    
    void GetTextureUsage(const shared_str& tex_name, BOOL& bDiffuse, BOOL& bBump) const;
    BOOL GetDetailTexture(const shared_str& tex_name, LPCSTR& res, R_constant_setup*& CS) const;
    // nullptr = the texture has no version 2 material
    [[nodiscard]] const material_desc* GetMaterialV2(const shared_str& tex_name) const;

    // The material editor: a version 2 material from values, as LoadMaterial makes one from a sidecar.
    // tint = base colour tint and normal strength; scales = roughness, metallic, specular, AO strength.
    void SetMaterialV2(LPCSTR texture_name, LPCSTR normal, LPCSTR surface, bool alpha_test, const Fvector4& tint,
                       const Fvector4& scales);
    void RemoveMaterialV2(LPCSTR texture_name);
};

#endif // _TextureDescrManager_included_
