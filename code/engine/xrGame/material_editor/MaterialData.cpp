#include "stdafx.h"
#include "MaterialData.h"
#include "../../xrEngine/Fmesh.h"

namespace material_editor {
namespace {
const char* const kMaterialSection = "material";

void texture_path(string_path& result, LPCSTR texture, LPCSTR extension) {
    string_path file;
    strconcat(sizeof(file), file, texture, extension);
    FS.update_path(result, "$game_textures$", file);
}

std::string trimmed(const std::string& text) {
    const size_t begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos)
        return std::string();
    const size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

std::string lower(std::string text) {
    for (char& c : text)
        c = char(tolower(u8(c)));
    return text;
}

// "0.5", "1": four decimals at most, without the zeros at the end
std::string number(float value) {
    string64 text;
    xr_sprintf(text, "%.4f", value);
    std::string result = text;
    result.erase(result.find_last_not_of('0') + 1);
    if (!result.empty() && result.back() == '.')
        result.pop_back();
    return result;
}

// A key's text; "" for a key that is absent or left empty ("version ="), for which the reader gives null
LPCSTR text_of(const CInifile& ini, LPCSTR section, LPCSTR key) {
    LPCSTR value = ini.section_exist(section) && ini.line_exist(section, key) ? ini.r_string(section, key) : nullptr;
    return value ? value : "";
}

ETextureKind kind_of(const CInifile& ini) {
    if (2 == atoi(text_of(ini, kMaterialSection, "version")))
        return tkMaterialV2;
    LPCSTR section = ini.section_exist("texture") ? "texture" : ini.section_exist("texture_material") ? "texture_material" : nullptr;
    if (section && 0 == _strnicmp(text_of(ini, section, "material"), "pbr", 3))
        return tkPbrLayout1;
    return tkLegacy;
}

struct SKey {
    LPCSTR name;
    float low, high; // of a number
};
// In the order a new section is written
const SKey kNumbers[] = { { "normal_strength", 0.f, 8.f },
                          { "roughness_scale", 0.f, 4.f },
                          { "metallic_scale", 0.f, 4.f },
                          { "specular", 0.f, 1.f },
                          { "ao_strength", 0.f, 1.f } };

float* number_of(SMaterial& material, LPCSTR key) {
    if (0 == xr_strcmp(key, "normal_strength"))
        return &material.normal_strength;
    if (0 == xr_strcmp(key, "roughness_scale"))
        return &material.roughness_scale;
    if (0 == xr_strcmp(key, "metallic_scale"))
        return &material.metallic_scale;
    if (0 == xr_strcmp(key, "specular"))
        return &material.specular;
    if (0 == xr_strcmp(key, "ao_strength"))
        return &material.ao_strength;
    return nullptr;
}

bool parse_float(LPCSTR text, float& value) {
    char* end = nullptr;
    const double parsed = strtod(text, &end);
    if (end == text || !std::isfinite(parsed))
        return false;
    while (*end == ' ' || *end == '\t')
        ++end;
    if (*end)
        return false;
    value = float(parsed);
    return true;
}

// A texture name as shaders have it: lower case, back slashes, no extension
shared_str texture_name(LPCSTR value) {
    string_path name;
    xr_strcpy(name, value ? value : "");
    xr_strlwr(name);
    for (char* c = name; *c; ++c)
        if (*c == '/')
            *c = '\\';
    if (LPSTR extension = strext(name))
        if (0 == xr_strcmp(extension, ".dds") || 0 == xr_strcmp(extension, ".ltx") || 0 == xr_strcmp(extension, ".tga"))
            *extension = 0;
    return shared_str(trimmed(name).c_str());
}
} // namespace

LPCSTR const material_keys[] = { "alpha_mode",      "normal",          "surface",        "base_color_tint",
                                 "normal_strength", "roughness_scale", "metallic_scale", "specular",
                                 "ao_strength",     nullptr };

LPCSTR texture_kind_name(ETextureKind kind) {
    switch (kind) {
    case tkNoSidecar:
        return "no sidecar";
    case tkLegacy:
        return "legacy";
    case tkPbrLayout1:
        return "PBR layout 1";
    case tkMaterialV2:
        return "version 2 material";
    default:
        return "?";
    }
}

void SMaterial::Reset() {
    alpha_test = false;
    normal = "";
    surface = "";
    tint.set(1.f, 1.f, 1.f);
    normal_strength = 1.f;
    roughness_scale = 0.6f;
    metallic_scale = 0.f;
    specular = 0.5f;
    ao_strength = 1.f;
}

bool SMaterial::Equal(const SMaterial& other) const {
    return alpha_test == other.alpha_test && normal == other.normal && surface == other.surface &&
           tint.similar(other.tint, EPS_S) && fsimilar(normal_strength, other.normal_strength, EPS_S) &&
           fsimilar(roughness_scale, other.roughness_scale, EPS_S) &&
           fsimilar(metallic_scale, other.metallic_scale, EPS_S) && fsimilar(specular, other.specular, EPS_S) &&
           fsimilar(ao_strength, other.ao_strength, EPS_S);
}

void list_textures(xr_vector<STextureEntry>& result) {
    result.clear();

    xr_map<shared_str, ETextureKind> kinds;
    {
        FS_FileSet files;
        FS.file_list(files, "$game_textures$", FS_ListFiles, "*.ltx");
        string_path path;
        for (const auto& file : files) {
            FS.update_path(path, "$game_textures$", file.name.c_str());
            CInifile ini(path, TRUE, TRUE, FALSE);
            kinds[texture_name(file.name.c_str())] = kind_of(ini);
        }
    }

    FS_FileSet files;
    FS.file_list(files, "$game_textures$", FS_ListFiles, "*.dds");
    result.reserve(files.size());
    for (const auto& file : files) {
        STextureEntry entry;
        entry.name = texture_name(file.name.c_str());
        const auto kind = kinds.find(entry.name);
        entry.kind = kind == kinds.end() ? tkNoSidecar : kind->second;
        result.push_back(entry);
    }
    std::sort(result.begin(), result.end(), [](const STextureEntry& a, const STextureEntry& b) {
        return xr_strcmp(a.name, b.name) < 0;
    });
}

bool texture_exists(LPCSTR texture) {
    string_path path;
    texture_path(path, texture, ".dds");
    return !!FS.exist(path);
}

ETextureKind texture_kind(LPCSTR texture) {
    string_path path;
    texture_path(path, texture, ".ltx");
    if (!FS.exist(path))
        return tkNoSidecar;
    CInifile ini(path, TRUE, TRUE, FALSE);
    return kind_of(ini);
}

bool load_material(LPCSTR texture, SMaterial& material) {
    material.Reset();

    string_path path;
    texture_path(path, texture, ".ltx");
    if (!FS.exist(path))
        return false;
    CInifile ini(path, TRUE, TRUE, FALSE);
    if (tkMaterialV2 != kind_of(ini))
        return false;

    auto text = [&](LPCSTR key) -> LPCSTR {
        LPCSTR value = ini.line_exist(kMaterialSection, key) ? ini.r_string(kMaterialSection, key) : nullptr;
        return value && value[0] ? value : nullptr;
    };
    if (LPCSTR value = text("alpha_mode"))
        material.alpha_test = 0 == stricmp(value, "test");
    if (LPCSTR value = text("normal"))
        material.normal = texture_name(value);
    if (LPCSTR value = text("surface"))
        material.surface = texture_name(value);
    if (text("base_color_tint")) {
        material.tint = ini.r_fvector3(kMaterialSection, "base_color_tint");
        material.tint.max(Fvector().set(0.f, 0.f, 0.f));
    }
    // With a surface texture the scalars multiply it, and their default is 1
    if (material.surface.size()) {
        material.roughness_scale = 1.f;
        material.metallic_scale = 1.f;
    }
    for (const SKey& key : kNumbers)
        if (text(key.name))
            *number_of(material, key.name) = clampr(ini.r_float(kMaterialSection, key.name), key.low, key.high);
    return true;
}

bool set_value(SMaterial& material, LPCSTR key, LPCSTR value) {
    const std::string text = trimmed(value ? value : "");
    if (0 == xr_strcmp(key, "alpha_mode")) {
        if (0 == stricmp(text.c_str(), "test"))
            material.alpha_test = true;
        else if (0 == stricmp(text.c_str(), "opaque"))
            material.alpha_test = false;
        else
            return false;
        return true;
    }
    if (0 == xr_strcmp(key, "normal") || 0 == xr_strcmp(key, "surface")) {
        const shared_str name = texture_name(text.c_str());
        if (name.size() && !texture_exists(name.c_str()))
            return false;
        (0 == xr_strcmp(key, "normal") ? material.normal : material.surface) = name;
        return true;
    }
    if (0 == xr_strcmp(key, "base_color_tint")) {
        string256 buffer;
        xr_strcpy(buffer, text.c_str());
        for (char* c = buffer; *c; ++c)
            if (*c == ',')
                *c = ' ';
        Fvector tint;
        if (3 != sscanf(buffer, "%f %f %f", &tint.x, &tint.y, &tint.z) || !std::isfinite(tint.x) ||
            !std::isfinite(tint.y) || !std::isfinite(tint.z))
            return false;
        material.tint.set(std::max(tint.x, 0.f), std::max(tint.y, 0.f), std::max(tint.z, 0.f));
        return true;
    }
    for (const SKey& number : kNumbers)
        if (0 == xr_strcmp(key, number.name)) {
            float parsed;
            if (!parse_float(text.c_str(), parsed))
                return false;
            *number_of(material, key) = clampr(parsed, number.low, number.high);
            return true;
        }
    return false;
}

bool get_value(const SMaterial& material, LPCSTR key, string256& value) {
    if (0 == xr_strcmp(key, "alpha_mode"))
        xr_strcpy(value, material.alpha_test ? "test" : "opaque");
    else if (0 == xr_strcmp(key, "normal"))
        xr_strcpy(value, material.normal.c_str());
    else if (0 == xr_strcmp(key, "surface"))
        xr_strcpy(value, material.surface.c_str());
    else if (0 == xr_strcmp(key, "base_color_tint"))
        xr_sprintf(value, "%s, %s, %s", number(material.tint.x).c_str(), number(material.tint.y).c_str(),
                   number(material.tint.z).c_str());
    else if (const float* scalar = number_of(const_cast<SMaterial&>(material), key))
        xr_strcpy(value, number(*scalar).c_str());
    else
        return false;
    return true;
}

bool save_material(LPCSTR texture, const SMaterial& material, string_path& written) {
    string_path game_file, texture_file, texture_disk;
    texture_path(game_file, texture, ".ltx");
    texture_path(texture_file, texture, ".dds");

    // The file the game reads, or will read. A new one goes next to the texture; an existing loose one stays
    // where it is, or a second sidecar in the texture's pack would hide it.
    if (!FS.addon_disk_file(game_file, written)) {
        if (!FS.exist(game_file) && FS.addon_disk_file(texture_file, texture_disk)) {
            xr_strcpy(written, texture_disk);
            if (LPSTR extension = strext(written))
                *extension = 0;
            xr_strcat(written, ".ltx");
        } else
            xr_strcpy(written, game_file);
    }

    // The file as it is, in lines
    std::string source;
    if (FS.exist(game_file)) {
        IReader* reader = FS.r_open(game_file);
        if (reader) {
            source.assign((const char*)reader->pointer(), reader->length());
            FS.r_close(reader);
        }
    }
    const char* const eol = (source.empty() || source.find("\r\n") != std::string::npos) ? "\r\n" : "\n";
    xr_vector<std::string> lines;
    for (size_t at = 0; at < source.size();) {
        size_t end = source.find('\n', at);
        if (end == std::string::npos)
            end = source.size();
        std::string line = source.substr(at, end - at);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        lines.push_back(line);
        at = end + 1;
    }

    auto is_header = [](const std::string& line) { return !trimmed(line).empty() && trimmed(line)[0] == '['; };
    size_t begin = lines.size();
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string head = lower(trimmed(lines[i]));
        if (0 == head.compare(0, 10, "[material]")) {
            begin = i;
            break;
        }
    }
    if (begin == lines.size()) {
        if (!lines.empty() && !trimmed(lines.back()).empty())
            lines.push_back("");
        lines.push_back("[material]");
        begin = lines.size() - 1;
    }
    size_t end = begin + 1;
    while (end < lines.size() && !is_header(lines[end]))
        ++end;

    // The values, in the order a new section has them
    xr_vector<std::pair<std::string, std::string>> values;
    values.push_back({ "version", "2" });
    for (LPCSTR const* key = material_keys; *key; ++key) {
        string256 value;
        get_value(material, *key, value);
        values.push_back({ *key, value });
    }
    xr_vector<bool> done(values.size(), false);

    // A key the section has gets its value where it stands, with the comment after it; lines the editor does
    // not know stay as they are
    size_t last_used = begin;
    for (size_t i = begin + 1; i < end; ++i) {
        const std::string& line = lines[i];
        if (!trimmed(line).empty())
            last_used = i;
        const size_t comment = line.find(';');
        const std::string body = line.substr(0, comment);
        const size_t equals = body.find('=');
        const std::string key = lower(trimmed(body.substr(0, equals)));
        if (key.empty())
            continue;
        for (size_t v = 0; v < values.size(); ++v)
            if (!done[v] && key == values[v].first) {
                std::string replaced = values[v].first + " = " + values[v].second;
                if (comment != std::string::npos)
                    replaced += " " + line.substr(comment);
                lines[i] = replaced;
                done[v] = true;
                break;
            }
    }
    size_t insert_at = last_used + 1;
    for (size_t v = 0; v < values.size(); ++v)
        if (!done[v])
            lines.insert(lines.begin() + insert_at++, values[v].first + " = " + values[v].second);

    std::string result;
    for (const std::string& line : lines) {
        result += line;
        result += eol;
    }

    createPath(written);
    FILE* file = fopen(written, "wb");
    if (!file)
        return false;
    const bool ok = result.size() == fwrite(result.data(), 1, result.size(), file);
    fclose(file);
    if (ok)
        FS.register_written_file(game_file, written);
    return ok;
}

bool model_textures(LPCSTR model, xr_vector<shared_str>& textures) {
    textures.clear();

    string_path name, path;
    xr_strcpy(name, model);
    if (!strext(name) || 0 != stricmp(strext(name), ".ogf"))
        xr_strcat(name, ".ogf");
    if (!FS.exist(path, "$game_meshes$", name))
        return false;
    IReader* file = FS.r_open(path);
    if (!file)
        return false;

    auto add = [&](IReader* visual) {
        if (!visual->find_chunk(OGF_TEXTURE))
            return;
        string256 texture;
        visual->r_stringZ(texture, sizeof(texture));
        const shared_str lowered = texture_name(texture);
        if (lowered.size() && textures.end() == std::find(textures.begin(), textures.end(), lowered))
            textures.push_back(lowered);
    };
    add(file);
    if (IReader* children = file->open_chunk(OGF_CHILDREN)) {
        u32 index = 0;
        while (IReader* child = children->open_chunk(index++)) {
            add(child);
            child->close();
        }
        children->close();
    }
    FS.r_close(file);
    return !textures.empty();
}

} // namespace material_editor
