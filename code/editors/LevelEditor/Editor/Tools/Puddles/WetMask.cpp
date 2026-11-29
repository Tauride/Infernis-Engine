#include "stdafx.h"
#include "WetMask.h"

namespace
{
const char* const PreviewTextureName = "$user$wet_mask_preview";
const char* const MaskFileName = "wet_mask.tga";
const char* const MaskSection = "wet_mask";
const u32 PreviewMaxSide = 4096;
const u32 MaskMaxSide = 16384;
const u32 StreamVersion = 1;

#pragma pack(push, 1)
struct TgaHeader
{
    u8 id_length;
    u8 map_type;
    u8 image_type;
    u8 map_spec[5];
    u16 x_origin;
    u16 y_origin;
    u16 width;
    u16 height;
    u8 depth;
    u8 descriptor;
};
#pragma pack(pop)

xr_string FolderOf(const char* file_name)
{
    xr_string path = file_name ? file_name : "";
    const size_t slash = path.find_last_of("\\/");
    return slash == xr_string::npos ? xr_string() : path.substr(0, slash + 1);
}

// Uncompressed 24-bit, first row on top. Red, green and blue are the mask's three channels.
bool WriteTga(const char* file_name, const xr_vector<u8>& pixels, u32 width, u32 height)
{
    IWriter* F = FS.w_open(file_name);
    if (!F)
        return false;

    TgaHeader header = {};
    header.image_type = 2;
    header.width = u16(width);
    header.height = u16(height);
    header.depth = 24;
    header.descriptor = 0x20;
    F->w(&header, sizeof(header));

    xr_vector<u8> row(width * 3);
    for (u32 y = 0; y < height; y++)
    {
        const u8* src = pixels.data() + size_t(y) * width * 3;
        for (u32 x = 0; x < width; x++)
        {
            row[x * 3 + 0] = src[x * 3 + 2];
            row[x * 3 + 1] = src[x * 3 + 1];
            row[x * 3 + 2] = src[x * 3 + 0];
        }
        F->w(row.data(), row.size());
    }
    FS.w_close(F);
    return true;
}

// 24 or 32 bits a pixel, plain or run-length packed.
bool ReadTga(const char* file_name, xr_vector<u8>& pixels, u32& width, u32& height, xr_string& error)
{
    IReader* F = FS.r_open(file_name);
    if (!F)
    {
        error = "the file cannot be opened";
        return false;
    }

    bool result = false;
    do
    {
        if (F->length() < int(sizeof(TgaHeader)))
        {
            error = "not a TGA file";
            break;
        }
        TgaHeader header;
        F->r(&header, sizeof(header));
        const bool packed = header.image_type == 10;
        if ((header.image_type != 2 && !packed) || (header.depth != 24 && header.depth != 32) || header.map_type != 0)
        {
            error = "only 24 and 32 bit true-colour TGA files are read";
            break;
        }
        if (!header.width || !header.height || header.width > MaskMaxSide || header.height > MaskMaxSide)
        {
            error = "the image size is not supported";
            break;
        }
        F->advance(header.id_length);

        const u32 bytes = header.depth / 8;
        const size_t count = size_t(header.width) * header.height;
        xr_vector<u8> image(count * 3);
        size_t done = 0;
        bool truncated = false;
        u8 texel[4] = {};

        auto put = [&](const u8* source) {
            image[done * 3 + 0] = source[2];
            image[done * 3 + 1] = source[1];
            image[done * 3 + 2] = source[0];
            done++;
        };

        if (!packed)
        {
            // a row at a time: a level's mask is tens of millions of pixels
            xr_vector<u8> row(size_t(header.width) * bytes);
            for (u32 y = 0; y < header.height && !truncated; y++)
            {
                if (F->elapsed() < int(row.size()))
                {
                    truncated = true;
                    break;
                }
                F->r(row.data(), row.size());
                for (u32 x = 0; x < header.width; x++)
                    put(row.data() + size_t(x) * bytes);
            }
        }
        while (packed && done < count && !truncated)
        {
            if (F->elapsed() < 1)
            {
                truncated = true;
                break;
            }
            const u8 packet = F->r_u8();
            const u32 run = (packet & 0x7f) + 1;
            if (packet & 0x80)
            {
                if (F->elapsed() < int(bytes))
                {
                    truncated = true;
                    break;
                }
                F->r(texel, bytes);
                for (u32 i = 0; i < run && done < count; i++)
                    put(texel);
            }
            else
            {
                for (u32 i = 0; i < run && done < count; i++)
                {
                    if (F->elapsed() < int(bytes))
                    {
                        truncated = true;
                        break;
                    }
                    F->r(texel, bytes);
                    put(texel);
                }
            }
        }
        if (truncated)
        {
            error = "the file is cut short";
            break;
        }

        width = header.width;
        height = header.height;
        const size_t row_size = size_t(width) * 3;
        if (header.descriptor & 0x20)
            pixels.swap(image);
        else
        {
            // the first row in the file is the bottom one
            pixels.resize(image.size());
            for (u32 y = 0; y < height; y++)
                CopyMemory(pixels.data() + size_t(y) * row_size, image.data() + size_t(height - 1 - y) * row_size,
                           row_size);
        }
        if (header.descriptor & 0x10)
        {
            for (u32 y = 0; y < height; y++)
            {
                u8* row = pixels.data() + size_t(y) * row_size;
                for (u32 x = 0; x < width / 2; x++)
                    for (u32 c = 0; c < 3; c++)
                        std::swap(row[x * 3 + c], row[(width - 1 - x) * 3 + c]);
            }
        }
        result = true;
    } while (false);

    FS.r_close(F);
    return result;
}
} // namespace

CWetMask::CWetMask()
{
    m_PreviewSurface = nullptr;
    m_StashWidth = 0;
    m_StashHeight = 0;
    m_StashFileDirty = false;
    Reset();
}

CWetMask::~CWetMask()
{
    DestroyPreview();
}

void CWetMask::Reset()
{
    Unload();
    m_Stash.clear();
    m_Stash.shrink_to_fit();
    m_StashWidth = 0;
    m_StashHeight = 0;
}

void CWetMask::Unload()
{
    if (HasMask())
    {
        m_Stash.swap(m_Pixels);
        m_StashWidth = m_Width;
        m_StashHeight = m_Height;
        m_StashFileDirty = m_FileDirty;
    }
    m_Pixels.clear();
    m_Pixels.shrink_to_fit();
    m_Width = 0;
    m_Height = 0;
    m_Box.invalidate();
    m_ObjectNames.clear();

    m_Flags.assign(flDraw | flBlended);
    m_Show = shResult;
    m_PreviewWetness = 1.f;
    m_PixelSize = 0.25f;
    m_MudColor = color_rgba(96, 72, 48, 255);

    m_PreviewDirty = true;
    m_MeshDirty = true;
    m_FileDirty = false;

    DestroyPreview();
    CCustom2DProjector::Clear();
}

CWetMask::SSettings CWetMask::Settings() const
{
    return {m_Flags, m_Show, m_PreviewWetness, m_MudColor};
}

void CWetMask::Settings(const SSettings& settings)
{
    m_Flags = settings.flags;
    m_Show = settings.show;
    m_PreviewWetness = settings.preview_wetness;
    m_MudColor = settings.mud_color;
}

void CWetMask::TakeStash()
{
    m_Pixels.swap(m_Stash);
    m_Width = m_StashWidth;
    m_Height = m_StashHeight;
    m_FileDirty = m_StashFileDirty; // the pixels are the ones set aside, saved or not as they were
    m_Stash.clear();
    m_Stash.shrink_to_fit();
    m_StashWidth = 0;
    m_StashHeight = 0;
}

bool CWetMask::CollectObjects(ObjectList& objects, Fbox& box)
{
    objects.clear();
    Scene->GetQueryObjects(objects, OBJCLASS_SCENEOBJECT, 1, 1, -1);
    if (objects.empty())
    {
        ESceneToolBase* details = Scene->GetTool(OBJCLASS_DO);
        ObjectList* snap = details ? details->GetSnapList() : nullptr;
        if (snap)
            objects = *snap;
    }
    if (objects.empty())
    {
        ELog.DlgMsg(mtError, "Wet mask: select the terrain object first (or give the Detail Objects tool a snap list).");
        return false;
    }

    box.invalidate();
    for (CCustomObject* object : objects)
    {
        Fbox object_box;
        if (object->GetBox(object_box))
            box.merge(object_box);
    }
    if (!box.is_valid() || box.max.x - box.min.x < EPS_L || box.max.z - box.min.z < EPS_L)
    {
        ELog.DlgMsg(mtError, "Wet mask: the chosen objects have no size.");
        return false;
    }
    return true;
}

void CWetMask::ResolveObjects(ObjectList& objects)
{
    objects.clear();
    for (const shared_str& name : m_ObjectNames)
    {
        CCustomObject* object = Scene->FindObjectByName(name.c_str(), OBJCLASS_SCENEOBJECT);
        if (!object)
            ELog.Msg(mtError, "Wet mask: can't find object '%s'.", name.c_str());
        else if (!((CSceneObject*)object)->GetReference())
            // the projector reads the faces of the object's model
            ELog.Msg(mtError, "Wet mask: object '%s' has no model, the preview skips it.", name.c_str());
        else
            objects.push_back(object);
    }
}

bool CWetMask::Create(float pixel_size)
{
    ObjectList objects;
    Fbox box;
    if (!CollectObjects(objects, box))
        return false;

    clamp(pixel_size, 0.05f, 4.f);
    const u32 width = u32(iCeil((box.max.x - box.min.x) / pixel_size));
    const u32 height = u32(iCeil((box.max.z - box.min.z) / pixel_size));
    if (width > MaskMaxSide || height > MaskMaxSide)
    {
        ELog.DlgMsg(mtError, "Wet mask: %u x %u pixels is too large. Use a larger pixel size.", width, height);
        return false;
    }

    const SSettings settings = Settings();
    Reset();
    Settings(settings);
    m_PixelSize = pixel_size;
    m_Box = box;
    m_Width = width;
    m_Height = height;
    m_Pixels.assign(size_t(width) * height * 3, 0);
    for (CCustomObject* object : objects)
        m_ObjectNames.push_back(object->GetName());
    m_FileDirty = true;

    ELog.Msg(mtInformation, "Wet mask: %u x %u pixels created over %d object(s), %.0f MB.", width, height,
             int(objects.size()), float(m_Pixels.size()) / (1024.f * 1024.f));
    return true;
}

bool CWetMask::Import(const char* file_name)
{
    xr_vector<u8> pixels;
    u32 width = 0, height = 0;
    xr_string error;
    if (!ReadTga(file_name, pixels, width, height, error))
    {
        ELog.DlgMsg(mtError, "Wet mask: can't import '%s': %s.", file_name, error.c_str());
        return false;
    }

    if (!HasMask())
    {
        // no mask yet: the image is stretched over the chosen objects
        ObjectList objects;
        Fbox box;
        if (!CollectObjects(objects, box))
            return false;
        const SSettings settings = Settings();
        Reset();
        Settings(settings);
        m_Box = box;
        for (CCustomObject* object : objects)
            m_ObjectNames.push_back(object->GetName());
    }

    m_Pixels.swap(pixels);
    m_Width = width;
    m_Height = height;
    m_PixelSize = (m_Box.max.x - m_Box.min.x) / float(width);
    m_FileDirty = true;
    m_PreviewDirty = true;
    m_MeshDirty = true;

    ELog.Msg(mtInformation, "Wet mask: %u x %u pixels imported, %.2f m a pixel.", width, height, m_PixelSize);
    return true;
}

// The pixels are set aside, so the undo step before the removal brings the mask back.
void CWetMask::Remove()
{
    Unload();
}

void CWetMask::Refresh()
{
    m_PreviewDirty = true;
    m_MeshDirty = true;
}

void CWetMask::OnObjectRemove(CCustomObject* object)
{
    if (!HasMask() || !object || !object->GetName())
        return;
    // the mesh holds the object's faces; the name stays, so an undo step finds the object again
    for (const shared_str& name : m_ObjectNames)
        if (0 == xr_strcmp(name.c_str(), object->GetName()))
            m_MeshDirty = true;
}

void CWetMask::OnDeviceCreate()
{
    m_PreviewDirty = true;
    m_MeshDirty = true;
}

void CWetMask::OnDeviceDestroy()
{
    DestroyPreview();
}

void CWetMask::DestroyPreview()
{
    if (m_PreviewTexture)
    {
        m_PreviewTexture->surface_set(nullptr);
        m_PreviewTexture.destroy();
    }
    _RELEASE(m_PreviewSurface);
    DestroyShader();
}

void CWetMask::OnFrame()
{
    if (!HasMask() || !m_Flags.is(flDraw))
        return;

    if (m_PreviewDirty)
    {
        m_PreviewDirty = false;
        RebuildPreview();
    }
    if (m_MeshDirty && Valid())
    {
        m_MeshDirty = false;
        ObjectList objects;
        ResolveObjects(objects);
        CreateRMFromObjects(m_Box, objects);
    }
}

void CWetMask::RenderPreview()
{
    if (!HasMask() || !m_Flags.is(flDraw) || !Valid() || !m_PreviewSurface || mesh.empty())
        return;
    Render(m_Flags.is(flBlended));
}

// The mask as a tint, at most PreviewMaxSide pixels a side. A preview pixel takes the strongest mask pixel
// under it, so a thin stroke is not lost on a large level.
void CWetMask::RebuildPreview()
{
    const u32 factor = std::max(1u, (std::max(m_Width, m_Height) + PreviewMaxSide - 1) / PreviewMaxSide);
    const u32 preview_w = (m_Width + factor - 1) / factor;
    const u32 preview_h = (m_Height + factor - 1) / factor;

    const bool resized = preview_w != w || preview_h != h || !m_PreviewSurface;
    w = preview_w;
    h = preview_h;
    data.resize(size_t(w) * h);

    const u32 mud_r = color_get_R(m_MudColor), mud_g = color_get_G(m_MudColor), mud_b = color_get_B(m_MudColor);
    const bool blended = !!m_Flags.is(flBlended);

    // wetness of a spot by its rate channel, at the previewed wetness
    float local[256];
    for (u32 i = 0; i < 256; i++)
        local[i] = LocalWetness(m_PreviewWetness, float(i) / 255.f);

    for (u32 py = 0; py < h; py++)
    {
        const u32 y0 = py * factor, y1 = std::min(y0 + factor, m_Height);
        for (u32 px = 0; px < w; px++)
        {
            const u32 x0 = px * factor, x1 = std::min(x0 + factor, m_Width);
            u32 reflect = 0, rate = 0, mud = 0;
            for (u32 y = y0; y < y1; y++)
            {
                const u8* p = m_Pixels.data() + (size_t(y) * m_Width + x0) * 3;
                for (u32 x = x0; x < x1; x++, p += 3)
                {
                    reflect = std::max<u32>(reflect, p[0]);
                    rate = std::max<u32>(rate, p[1]);
                    mud = std::max<u32>(mud, p[2]);
                }
            }

            u32 r, g, b, a;
            switch (m_Show)
            {
            case shReflectivity: r = 40; g = 110; b = 255; a = reflect; break;
            case shRate: r = 60; g = 220; b = 90; a = rate; break;
            case shMuddiness: r = mud_r; g = mud_g; b = mud_b; a = mud; break;
            default:
                r = (40 * (255 - mud) + mud_r * mud) / 255;
                g = (110 * (255 - mud) + mud_g * mud) / 255;
                b = (255 * (255 - mud) + mud_b * mud) / 255;
                a = u32(float(reflect) * local[rate] + 0.5f);
                break;
            }
            if (blended)
                a = a * 4 / 5; // the ground stays visible under a full-strength spot
            else
            {
                // the opaque view ignores alpha: strength as brightness on black
                r = r * a / 255;
                g = g * a / 255;
                b = b * a / 255;
                a = 255;
            }
            data[size_t(py) * w + px] = color_rgba(r, g, b, a);
        }
    }

    if (resized)
    {
        DestroyPreview();
        HRESULT hr = GRHI->GetDevice()->CreateTexture(w, h, 0, D3DUSAGE_AUTOGENMIPMAP, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED,
                                                      &m_PreviewSurface, nullptr);
        if (FAILED(hr) || !m_PreviewSurface)
        {
            ELog.Msg(mtError, "Wet mask: can't create the %u x %u preview texture, the preview is off.", w, h);
            m_PreviewSurface = nullptr;
            // not Valid(): the next change of a setting, or Refresh, tries again
            w = 0;
            h = 0;
            data.clear();
            return;
        }
        name = PreviewTextureName;
        CreateShader();
        m_PreviewTexture.create(PreviewTextureName);
        m_PreviewTexture->surface_set(m_PreviewSurface);
        m_MeshDirty = true;
    }

    D3DLOCKED_RECT rect;
    if (SUCCEEDED(m_PreviewSurface->LockRect(0, &rect, nullptr, 0)))
    {
        for (u32 y = 0; y < h; y++)
            CopyMemory((u8*)rect.pBits + size_t(y) * rect.Pitch, data.data() + size_t(y) * w, size_t(w) * 4);
        m_PreviewSurface->UnlockRect(0);
        m_PreviewSurface->GenerateMipSubLevels();
    }
}

void CWetMask::LoadLTX(CInifile& ini)
{
    Reset();
    if (!ini.section_exist(MaskSection))
        return;

    // Lines may be missing (a hand-made section, another version): the settings fall back to their defaults.
    auto has = [&](const char* key) { return !!ini.line_exist(MaskSection, key); };
    if (!has("bbox_min") || !has("bbox_max"))
    {
        ELog.Msg(mtError, "Wet mask: the scene's [%s] section has no box, the mask is not loaded.", MaskSection);
        return;
    }
    m_Box.min = ini.r_fvector3(MaskSection, "bbox_min");
    m_Box.max = ini.r_fvector3(MaskSection, "bbox_max");
    const u32 width = has("width") ? ini.r_u32(MaskSection, "width") : 0;
    const u32 height = has("height") ? ini.r_u32(MaskSection, "height") : 0;
    if (has("pixel_size"))
        m_PixelSize = ini.r_float(MaskSection, "pixel_size");
    if (has("mud_color"))
    {
        // three numbers: CInifile reads a u32 as a signed int, which an opaque colour overflows
        const Ivector3 mud = ini.r_ivector3(MaskSection, "mud_color");
        m_MudColor = color_rgba(u32(mud.x) & 255, u32(mud.y) & 255, u32(mud.z) & 255, 255);
    }
    if (has("flags"))
        m_Flags.assign(ini.r_u32(MaskSection, "flags"));
    if (has("show"))
        m_Show = ini.r_u32(MaskSection, "show");
    if (has("preview_wetness"))
        m_PreviewWetness = ini.r_float(MaskSection, "preview_wetness");
    const u32 count = has("objects_count") ? ini.r_u32(MaskSection, "objects_count") : 0;
    for (u32 i = 0; i < count; i++)
    {
        string64 key;
        sprintf(key, "object_%u", i);
        if (has(key))
            m_ObjectNames.push_back(ini.r_string(MaskSection, key));
    }

    const xr_string file_name = FolderOf(ini.fname()) + MaskFileName;
    xr_string error;
    u32 file_width = 0, file_height = 0;
    if (!ReadTga(file_name.c_str(), m_Pixels, file_width, file_height, error))
    {
        ELog.Msg(mtError, "Wet mask: can't read '%s': %s.", file_name.c_str(), error.c_str());
        Reset();
        return;
    }
    if (width && height && (file_width != width || file_height != height))
        ELog.Msg(mtInformation, "Wet mask: '%s' is %u x %u, the scene recorded %u x %u. The file's size is used.",
                 MaskFileName, file_width, file_height, width, height);
    m_Width = file_width;
    m_Height = file_height;
    clamp(m_Show, u32(shReflectivity), u32(shResult));
    clamp(m_PreviewWetness, 0.f, 1.f);
}

void CWetMask::SaveLTX(CInifile& ini)
{
    if (!HasMask())
        return;

    ini.w_u32(MaskSection, "width", m_Width);
    ini.w_u32(MaskSection, "height", m_Height);
    ini.w_fvector3(MaskSection, "bbox_min", m_Box.min);
    ini.w_fvector3(MaskSection, "bbox_max", m_Box.max);
    ini.w_float(MaskSection, "pixel_size", m_PixelSize);
    Ivector3 mud;
    mud.set(color_get_R(m_MudColor), color_get_G(m_MudColor), color_get_B(m_MudColor));
    ini.w_ivector3(MaskSection, "mud_color", mud);
    ini.w_u32(MaskSection, "flags", m_Flags.get());
    ini.w_u32(MaskSection, "show", m_Show);
    ini.w_float(MaskSection, "preview_wetness", m_PreviewWetness);
    ini.w_u32(MaskSection, "objects_count", u32(m_ObjectNames.size()));
    for (u32 i = 0; i < m_ObjectNames.size(); i++)
    {
        string64 key;
        sprintf(key, "object_%u", i);
        ini.w_string(MaskSection, key, m_ObjectNames[i].c_str());
    }

    // The image is large: it is written when it changed, or when this scene's folder has none (Save As).
    const xr_string file_name = FolderOf(ini.fname()) + MaskFileName;
    const bool exists = !!FS.exist(file_name.c_str());
    if (!m_FileDirty && exists)
        return;
    if (exists)
        EFS.MarkFile(file_name.c_str(), true);
    if (WriteTga(file_name.c_str(), m_Pixels, m_Width, m_Height))
        m_FileDirty = false;
    else
        ELog.DlgMsg(mtError, "Wet mask: can't write '%s'.", file_name.c_str());
}

void CWetMask::SaveStream(IWriter& F)
{
    F.w_u32(StreamVersion);
    F.w_u32(HasMask() ? 1 : 0);
    if (!HasMask())
        return;
    F.w_u32(m_Width);
    F.w_u32(m_Height);
    F.w_fvector3(m_Box.min);
    F.w_fvector3(m_Box.max);
    F.w_float(m_PixelSize);
    F.w_u32(m_MudColor);
    F.w_u32(m_Flags.get());
    F.w_u32(m_Show);
    F.w_float(m_PreviewWetness);
    F.w_u32(u32(m_ObjectNames.size()));
    for (const shared_str& object_name : m_ObjectNames)
        F.w_stringZ(object_name);
}

void CWetMask::LoadStream(IReader& F)
{
    if (F.r_u32() != StreamVersion || !F.r_u32())
        return;

    const u32 width = F.r_u32();
    const u32 height = F.r_u32();
    if (m_Stash.empty() || m_StashWidth != width || m_StashHeight != height)
    {
        // an undo step back to a mask that has since been removed or replaced: its pixels are gone
        ELog.Msg(mtError, "Wet mask: the mask of this undo step is no longer in memory.");
        return;
    }
    TakeStash();

    F.r_fvector3(m_Box.min);
    F.r_fvector3(m_Box.max);
    m_PixelSize = F.r_float();
    m_MudColor = F.r_u32();
    m_Flags.assign(F.r_u32());
    m_Show = F.r_u32();
    m_PreviewWetness = F.r_float();
    const u32 count = F.r_u32();
    for (u32 i = 0; i < count; i++)
    {
        shared_str object_name;
        F.r_stringZ(object_name);
        m_ObjectNames.push_back(object_name);
    }
    clamp(m_Show, u32(shReflectivity), u32(shResult));
    clamp(m_PreviewWetness, 0.f, 1.f);
}
