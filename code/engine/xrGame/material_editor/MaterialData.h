#pragma once

// What the material editor knows about textures and their sidecar files: the list of base textures with what
// describes each, and the [material] section of a sidecar LTX (version 2, wiki/PBR_MATERIALS.md) read into values
// and written back. The renderer reads the same section by itself (CTextureDescrMngr::LoadMaterial); the keys,
// defaults and ranges here follow it.
namespace material_editor {

// What describes a texture, as the texture browser filters by it
enum ETextureKind {
    tkNoSidecar = 0, // no LTX next to the texture
    tkLegacy,        // an LTX without a PBR material
    tkPbrLayout1,    // [texture] material = pbr: the stage 0 texture layout
    tkMaterialV2,    // [material] version = 2
    tkCount
};
LPCSTR texture_kind_name(ETextureKind kind);

struct STextureEntry {
    shared_str name; // as shaders name it: "prop\prop_barrel1", lower case, no extension
    ETextureKind kind;
};

// The values of a [material] section. Every key is kept as a value: a key the file leaves out has its default.
struct SMaterial {
    bool alpha_test;
    shared_str normal;  // "" = a flat normal
    shared_str surface; // "" = no surface texture, the scalars are the values
    Fvector tint;
    float normal_strength;
    float roughness_scale;
    float metallic_scale;
    float specular;
    float ao_strength;

    SMaterial() { Reset(); }
    // A new material: no textures but the base, a rough dielectric
    void Reset();
    bool Equal(const SMaterial& other) const;
};

// Every .dds under $game_textures$ with its kind, sorted by name. Reads every sidecar: call it once.
void list_textures(xr_vector<STextureEntry>& result);
// The kind of one texture, from its sidecar as it is on the disk now
ETextureKind texture_kind(LPCSTR texture);
bool texture_exists(LPCSTR texture);

// Reads the sidecar's [material]. False: the texture has no version 2 material (material is then a new one).
bool load_material(LPCSTR texture, SMaterial& material);
// Writes [material] into the sidecar, leaving every other line of the file as it is; makes the file when there
// is none. The file is the one the game reads: in the addon pack that has the sidecar, or next to the texture
// when there is no sidecar yet (so a texture of an addon pack gets it in that pack), otherwise under
// gamedata\textures. written = the file's path on the disk. False: the file could not be written.
bool save_material(LPCSTR texture, const SMaterial& material, string_path& written);

// A value by its key in the sidecar, for the console commands. Texts are as the sidecar has them:
// "0.5", "1, 0.9, 0.8", "test". False: no such key, or not a value for it.
bool set_value(SMaterial& material, LPCSTR key, LPCSTR value);
bool get_value(const SMaterial& material, LPCSTR key, string256& value);
// The keys set_value takes, null after the last
extern LPCSTR const material_keys[];

// The textures of a model, in the order of its parts ($game_meshes$, with or without ".ogf"). False: no such
// model, or not one the editor can read.
bool model_textures(LPCSTR model, xr_vector<shared_str>& textures);

} // namespace material_editor
