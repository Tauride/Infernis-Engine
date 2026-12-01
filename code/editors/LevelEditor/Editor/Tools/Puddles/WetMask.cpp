#include "stdafx.h"
#include "WetMask.h"
#include "xrEngine/WetMaskFormat.h"

namespace
{
const char* const PreviewTextureName = "$user$wet_mask_preview";
const char* const MaskFileName = "wet_mask.tga";
const char* const MaskSection = "wet_mask";
const u32 PreviewMaxSide = 4096;
const u32 MaskMaxSide = 16384;
const u32 StreamVersion = 3;
u32 NextMaskId = 0; // the identity of a mask: see CWetMask::m_MaskId
const float HeightCell = 1.f;       // metres to a baked height cell
const float SteepSlope = 0.484f;    // rise over run: the game wets ground whose normal has y above 0.9
const u32 StrokeUndoLimit = 64;               // strokes kept for undo
const size_t StrokeUndoPixels = 16 * 1024 * 1024; // and their pixels in all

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
    m_HeightWidth = 0;
    m_HeightHeight = 0;
    m_HeightMin = 0.f;
    m_HeightMax = 0.f;
    m_BakePainted = 0;
    m_BakeGrounded = 0;
    m_PreviewFactor = 1;
    m_StrokeActive = false;
    m_StrokeChannel = 0;
    m_StrokeSerial = 0;
    m_MaskId = 0;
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
    // the strokes belong to the pixels that are gone; whatever mask comes next is another one
    m_UndoStrokes.clear();
    m_RedoStrokes.clear();
    m_StrokeSerial = 0;
    m_MaskId = ++NextMaskId;
}

void CWetMask::Unload()
{
    if (HasMask())
    {
        m_Stash.swap(m_Pixels);
        m_StashWidth = m_Width;
        m_StashHeight = m_Height;
        m_StashFileDirty = m_FileDirty;
        m_StashSettings = Settings();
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
    m_StrokeActive = false;
    m_StrokePixels.clear();
    m_PendingX0 = m_PendingY0 = u32(-1);
    m_PendingX1 = m_PendingY1 = 0;
    ClearBake();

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
    Settings(m_StashSettings);
    m_Stash.clear();
    m_Stash.shrink_to_fit();
    m_StashWidth = 0;
    m_StashHeight = 0;
}

bool CWetMask::CollectObjects(ObjectList& objects, Fbox& box)
{
    // The terrain is what the Detail Objects tool's snap list holds, on a level that has details. The selection
    // is only the fallback: whatever happens to be selected is rarely the terrain.
    objects.clear();
    ESceneToolBase* details = Scene->GetTool(OBJCLASS_DO);
    ObjectList* snap = details ? details->GetSnapList() : nullptr;
    if (snap)
        objects = *snap;
    if (objects.empty())
        Scene->GetQueryObjects(objects, OBJCLASS_SCENEOBJECT, 1, 1, -1);
    if (objects.empty())
    {
        ELog.DlgMsg(mtError, "Wet mask: the Detail Objects tool has no snap list. Select the terrain object and try again.");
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

    ELog.Msg(mtInformation, "Wet mask: %u x %u pixels created over %d object(s), the first '%s', %.0f MB.", width,
             height, int(objects.size()), objects.front()->GetName(), float(m_Pixels.size()) / (1024.f * 1024.f));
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
    ClearBake(); // its red marks were for the terrain as it was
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
        m_PendingX0 = m_PendingY0 = u32(-1); // the whole preview covers what was pending
        m_PendingX1 = m_PendingY1 = 0;
        RebuildPreview();
    }
    else
        FlushPreview();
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

// The preview's pixels [px0, px1) x [py0, py1) from the mask.
void CWetMask::BuildPreviewPixels(u32 px0, u32 py0, u32 px1, u32 py1)
{
    const u32 factor = m_PreviewFactor;
    const u32 mud_r = color_get_R(m_MudColor), mud_g = color_get_G(m_MudColor), mud_b = color_get_B(m_MudColor);
    const bool blended = !!m_Flags.is(flBlended);

    // wetness of a spot by its rate channel, at the previewed wetness
    float local[256];
    for (u32 i = 0; i < 256; i++)
        local[i] = LocalWetness(m_PreviewWetness, float(i) / 255.f);

    for (u32 py = py0; py < py1; py++)
    {
        const u32 y0 = py * factor, y1 = std::min(y0 + factor, m_Height);
        for (u32 px = px0; px < px1; px++)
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
            // rate is the base: reflectivity and muddiness are shown only where the spot can get wet
            case shReflectivity: r = 40; g = 110; b = 255; a = rate ? reflect : 0; break;
            case shRate: r = 60; g = 220; b = 90; a = rate; break;
            case shMuddiness: r = mud_r; g = mud_g; b = mud_b; a = rate ? mud : 0; break;
            default:
                r = (40 * (255 - mud) + mud_r * mud) / 255;
                g = (110 * (255 - mud) + mud_g * mud) / 255;
                b = (255 * (255 - mud) + mud_b * mud) / 255;
                a = u32(float(reflect) * local[rate] + 0.5f);
                break;
            }
            // after a bake: painted ground the game will leave dry (too steep, or nothing under it)
            if (rate && DryAt(x0 + (x1 - x0) / 2, y0 + (y1 - y0) / 2))
            {
                r = 255;
                g = 40;
                b = 40;
                a = std::max<u32>(a, 200);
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
}

// A part of the mask changed (a brush dab, an undone stroke). The parts add up to one rectangle, which
// FlushPreview makes again once a frame: a fast drag lays many dabs between two frames.
void CWetMask::UpdatePreview(u32 x0, u32 y0, u32 x1, u32 y1)
{
    m_PendingX0 = std::min(m_PendingX0, x0);
    m_PendingY0 = std::min(m_PendingY0, y0);
    m_PendingX1 = std::max(m_PendingX1, x1);
    m_PendingY1 = std::max(m_PendingY1, y1);
}

void CWetMask::FlushPreview()
{
    if (m_PendingX0 >= m_PendingX1 || m_PendingY0 >= m_PendingY1)
        return;
    const u32 x0 = m_PendingX0, y0 = m_PendingY0, x1 = m_PendingX1, y1 = m_PendingY1;
    m_PendingX0 = m_PendingY0 = u32(-1);
    m_PendingX1 = m_PendingY1 = 0;

    if (!Valid() || !m_PreviewSurface || m_PreviewDirty)
    {
        m_PreviewDirty = true; // no preview yet, or a whole one is due anyway
        return;
    }
    const u32 px0 = x0 / m_PreviewFactor, py0 = y0 / m_PreviewFactor;
    const u32 px1 = std::min(w, (x1 + m_PreviewFactor - 1) / m_PreviewFactor);
    const u32 py1 = std::min(h, (y1 + m_PreviewFactor - 1) / m_PreviewFactor);
    if (px0 >= px1 || py0 >= py1)
        return;
    BuildPreviewPixels(px0, py0, px1, py1);

    RECT area = {LONG(px0), LONG(py0), LONG(px1), LONG(py1)};
    D3DLOCKED_RECT rect;
    if (SUCCEEDED(m_PreviewSurface->LockRect(0, &rect, &area, 0)))
    {
        for (u32 y = py0; y < py1; y++)
            CopyMemory((u8*)rect.pBits + size_t(y - py0) * rect.Pitch, data.data() + size_t(y) * w + px0,
                       size_t(px1 - px0) * 4);
        m_PreviewSurface->UnlockRect(0);
        m_PreviewSurface->GenerateMipSubLevels();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The brush

// Where a ray meets the mask's objects (the terrain).
bool CWetMask::PickGround(const Fvector& start, const Fvector& direction, Fvector& point)
{
    if (!HasMask())
        return false;
    // By name every time: a pointer kept between frames could outlive its object when the scene reloads (undo).
    float distance = flt_max;
    bool hit = false;
    for (const shared_str& name : m_ObjectNames)
    {
        CCustomObject* object = Scene->FindObjectByName(name.c_str(), OBJCLASS_SCENEOBJECT);
        if (!object || !((CSceneObject*)object)->GetReference())
            continue;
        float object_distance = distance;
        if (object->RayPick(object_distance, start, direction) && object_distance < distance)
        {
            distance = object_distance;
            hit = true;
        }
    }
    if (hit)
        point.mad(start, direction, distance);
    return hit;
}

void CWetMask::StrokeBegin(u32 channel)
{
    m_StrokeActive = HasMask() && channel < 3;
    m_StrokeChannel = channel;
    m_StrokePixels.clear();
}

// One dab of the brush at a point of the level. Within a stroke a pixel moves from the value it had before the
// stroke towards 'value', by the strongest brush weight that has touched it: dabs that overlap along a stroke
// do not pile up, and a soft edge stays soft however slowly the brush is dragged.
void CWetMask::StrokeStamp(const Fvector& point, float radius, float hardness, float value)
{
    if (!m_StrokeActive || radius <= 0.f)
        return;
    clamp(hardness, 0.f, 0.99f);
    clamp(value, 0.f, 1.f);
    const float target = value * 255.f;

    const float size_x = m_Box.max.x - m_Box.min.x, size_z = m_Box.max.z - m_Box.min.z;
    const float center_x = (point.x - m_Box.min.x) / size_x * float(m_Width);
    const float center_y = (1.f - (point.z - m_Box.min.z) / size_z) * float(m_Height);
    const float radius_x = radius / size_x * float(m_Width), radius_y = radius / size_z * float(m_Height);

    const int x0 = std::max(0, iFloor(center_x - radius_x)), x1 = std::min(int(m_Width), iCeil(center_x + radius_x) + 1);
    const int y0 = std::max(0, iFloor(center_y - radius_y)), y1 = std::min(int(m_Height), iCeil(center_y + radius_y) + 1);
    if (x0 >= x1 || y0 >= y1)
        return;

    for (int y = y0; y < y1; y++)
    {
        const float dy = (float(y) + 0.5f - center_y) / radius_y;
        for (int x = x0; x < x1; x++)
        {
            const float dx = (float(x) + 0.5f - center_x) / radius_x;
            // the pixel the centre is in counts as the centre: a brush smaller than a pixel still paints it
            const bool center = x == iFloor(center_x) && y == iFloor(center_y);
            const float distance = center ? 0.f : std::sqrt(dx * dx + dy * dy);
            if (distance >= 1.f)
                continue;
            float weight = distance <= hardness ? 1.f : (1.f - distance) / (1.f - hardness);
            weight = weight * weight * (3.f - 2.f * weight); // smooth shoulder
            const u8 strength = u8(iFloor(weight * 255.f + 0.5f));
            if (!strength)
                continue;

            const u32 index = u32(y) * m_Width + u32(x);
            u8& pixel = m_Pixels[size_t(index) * 3 + m_StrokeChannel];
            auto it = m_StrokePixels.find(index);
            if (it == m_StrokePixels.end())
                it = m_StrokePixels.emplace(index, SStrokePixel{pixel, 0}).first;
            if (strength <= it->second.strength)
                continue;
            it->second.strength = strength;
            const float before = float(it->second.before);
            pixel = u8(iFloor(before + (target - before) * (float(strength) / 255.f) + 0.5f));
        }
    }
    UpdatePreview(u32(x0), u32(y0), u32(x1), u32(y1));
}

// The stroke is over. True if it changed the mask: it is then the newest step of the mask's own undo list, and
// the caller records a scene undo step, whose stream carries the stroke's number.
bool CWetMask::StrokeEnd()
{
    if (!m_StrokeActive)
        return false;
    m_StrokeActive = false;

    SStroke stroke;
    stroke.channel = m_StrokeChannel;
    for (const auto& [index, touched] : m_StrokePixels)
    {
        const u8 after = m_Pixels[size_t(index) * 3 + m_StrokeChannel];
        if (after != touched.before)
            stroke.pixels.push_back({index, touched.before, after});
    }
    m_StrokePixels.clear();
    if (stroke.pixels.empty())
        return false;

    m_RedoStrokes.clear();
    m_UndoStrokes.push_back(std::move(stroke));
    m_StrokeSerial++;
    m_FileDirty = true;
    if (!m_Steep.empty())
    {
        // the red marks were made for the mask as it was: they go until the next bake
        ClearBake();
        m_PreviewDirty = true;
    }

    // the oldest strokes go once the list is long or heavy; the scene's own undo depth is far below the limit
    size_t pixels = 0;
    for (const SStroke& kept : m_UndoStrokes)
        pixels += kept.pixels.size();
    while (m_UndoStrokes.size() > 1 && (m_UndoStrokes.size() > StrokeUndoLimit || pixels > StrokeUndoPixels))
    {
        pixels -= m_UndoStrokes.front().pixels.size();
        m_UndoStrokes.pop_front();
    }
    return true;
}

void CWetMask::ApplyStroke(const SStroke& stroke, bool forward)
{
    u32 x0 = m_Width, y0 = m_Height, x1 = 0, y1 = 0;
    for (const SStrokeChange& change : stroke.pixels)
    {
        m_Pixels[size_t(change.index) * 3 + stroke.channel] = forward ? change.after : change.before;
        const u32 x = change.index % m_Width, y = change.index / m_Width;
        x0 = std::min(x0, x);
        y0 = std::min(y0, y);
        x1 = std::max(x1, x + 1);
        y1 = std::max(y1, y + 1);
    }
    m_FileDirty = true;
    if (x0 < x1 && y0 < y1)
        UpdatePreview(x0, y0, x1, y1);
}

// The scene went to another undo step, whose stream says how many strokes the mask had then: strokes are
// taken back or put again until the mask is at that number.
void CWetMask::SyncStrokes(u32 serial)
{
    while (m_StrokeSerial > serial && !m_UndoStrokes.empty())
    {
        ApplyStroke(m_UndoStrokes.back(), false);
        m_RedoStrokes.push_back(std::move(m_UndoStrokes.back()));
        m_UndoStrokes.pop_back();
        m_StrokeSerial--;
    }
    while (m_StrokeSerial < serial && !m_RedoStrokes.empty())
    {
        ApplyStroke(m_RedoStrokes.back(), true);
        m_UndoStrokes.push_back(std::move(m_RedoStrokes.back()));
        m_RedoStrokes.pop_back();
        m_StrokeSerial++;
    }
    if (m_StrokeSerial != serial)
    {
        ELog.Msg(mtError, "Wet mask: this undo step is %d stroke(s) away from what is kept; the mask stays as it is.",
                 int(serial) - int(m_StrokeSerial));
        // count from here: later steps are told apart by their distance from this one
        m_StrokeSerial = serial;
        m_UndoStrokes.clear();
        m_RedoStrokes.clear();
    }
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

    m_PreviewFactor = factor;
    BuildPreviewPixels(0, 0, w, h);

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

// ---------------------------------------------------------------------------------------------------------------------
// The bake and the game's file

void CWetMask::ClearBake()
{
    m_Heights.clear();
    m_Steep.clear();
    m_HeightWidth = 0;
    m_HeightHeight = 0;
    m_HeightMin = 0.f;
    m_HeightMax = 0.f;
    m_BakePainted = 0;
    m_BakeGrounded = 0;
}

// Painted ground the game will leave dry: too steep, or with no ground under it.
bool CWetMask::DryAt(u32 x, u32 y) const
{
    if (m_Steep.empty())
        return false;
    const u32 cell_x = std::min(m_HeightWidth - 1, u32(u64(x) * m_HeightWidth / m_Width));
    const u32 cell_y = std::min(m_HeightHeight - 1, u32(u64(y) * m_HeightHeight / m_Height));
    return !!m_Steep[size_t(cell_y) * m_HeightWidth + cell_x];
}

u32 CWetMask::BakeHeights()
{
    ClearBake();
    if (!HasMask())
        return 0;

    CTimer timer;
    timer.Start();

    const float size_x = m_Box.max.x - m_Box.min.x, size_z = m_Box.max.z - m_Box.min.z;
    m_HeightWidth = std::max(1u, u32(iCeil(size_x / HeightCell)));
    m_HeightHeight = std::max(1u, u32(iCeil(size_z / HeightCell)));
    m_HeightMin = m_Box.min.y - 1.f;
    m_HeightMax = m_Box.max.y + 1.f;
    const size_t cells = size_t(m_HeightWidth) * m_HeightHeight;
    m_Heights.assign(cells, WETMASK_HEIGHT_NONE);
    m_Steep.assign(cells, 0);

    // Only the cells under painted pixels are traced, and their neighbours (the game blends between cells): a
    // level's mask is mostly empty, and a ray for every cell of it would take minutes.
    xr_vector<u8> wanted(cells, 0);
    for (u32 y = 0; y < m_Height; y++)
    {
        const u8* row = m_Pixels.data() + size_t(y) * m_Width * 3;
        const u32 cell_y = std::min(m_HeightHeight - 1, u32(u64(y) * m_HeightHeight / m_Height));
        for (u32 x = 0; x < m_Width; x++)
            if (row[x * 3 + 1]) // rate, the base channel
                wanted[size_t(cell_y) * m_HeightWidth + std::min(m_HeightWidth - 1, u32(u64(x) * m_HeightWidth / m_Width))] = 1;
    }
    xr_vector<u8> traced(cells, 0);
    for (u32 y = 0; y < m_HeightHeight; y++)
        for (u32 x = 0; x < m_HeightWidth; x++)
        {
            if (!wanted[size_t(y) * m_HeightWidth + x])
                continue;
            for (u32 ny = y ? y - 1 : 0; ny <= std::min(m_HeightHeight - 1, y + 1); ny++)
                for (u32 nx = x ? x - 1 : 0; nx <= std::min(m_HeightWidth - 1, x + 1); nx++)
                    traced[size_t(ny) * m_HeightWidth + nx] = 1;
        }

    ObjectList objects;
    ResolveObjects(objects);
    const float cell_x_size = size_x / float(m_HeightWidth), cell_z_size = size_z / float(m_HeightHeight);
    Fvector down;
    down.set(0.f, -1.f, 0.f);
    u32 traced_count = 0;
    for (u32 y = 0; y < m_HeightHeight; y++)
        for (u32 x = 0; x < m_HeightWidth; x++)
        {
            const size_t cell = size_t(y) * m_HeightWidth + x;
            if (!traced[cell])
                continue;
            traced_count++;
            Fvector start;
            start.set(m_Box.min.x + (float(x) + 0.5f) * cell_x_size, m_HeightMax, m_Box.max.z - (float(y) + 0.5f) * cell_z_size);
            float distance = flt_max;
            bool hit = false;
            for (CCustomObject* object : objects)
            {
                float object_distance = distance;
                if (object->RayPick(object_distance, start, down) && object_distance < distance)
                {
                    distance = object_distance;
                    hit = true;
                }
            }
            if (!hit)
                continue;
            float t = (m_HeightMax - distance - m_HeightMin) / (m_HeightMax - m_HeightMin);
            clamp(t, 0.f, 1.f);
            m_Heights[cell] = u16(iFloor(t * 65534.f + 0.5f));
        }

    // steep: the rise between a cell and its neighbours, against the run between their centres
    const float height_scale = (m_HeightMax - m_HeightMin) / 65534.f;
    u32 steep = 0, no_ground = 0;
    for (u32 y = 0; y < m_HeightHeight; y++)
        for (u32 x = 0; x < m_HeightWidth; x++)
        {
            const size_t cell = size_t(y) * m_HeightWidth + x;
            if (!wanted[cell])
                continue;
            m_BakePainted++;
            if (m_Heights[cell] == WETMASK_HEIGHT_NONE)
            {
                m_Steep[cell] = 2; // painted, with nothing under it
                no_ground++;
                continue;
            }
            // The slope along one axis: across both neighbours, or from the cell to the one neighbour that has a
            // height (the edge of the terrain, or of the traced cells).
            auto slope = [&](int step_x, int step_y, float cell_size) {
                const int ax = int(x) - step_x, ay = int(y) - step_y, bx = int(x) + step_x, by = int(y) + step_y;
                auto height_at = [&](int cx, int cy, u16& value) {
                    if (cx < 0 || cy < 0 || cx >= int(m_HeightWidth) || cy >= int(m_HeightHeight))
                        return false;
                    value = m_Heights[size_t(cy) * m_HeightWidth + cx];
                    return value != WETMASK_HEIGHT_NONE;
                };
                u16 before = 0, after = 0;
                const bool has_before = height_at(ax, ay, before), has_after = height_at(bx, by, after);
                const float here = float(m_Heights[cell]);
                if (has_before && has_after)
                    return (float(after) - float(before)) * height_scale / (2.f * cell_size);
                if (has_after)
                    return (float(after) - here) * height_scale / cell_size;
                if (has_before)
                    return (here - float(before)) * height_scale / cell_size;
                return 0.f;
            };
            const float slope_x = slope(1, 0, cell_x_size), slope_z = slope(0, 1, cell_z_size);
            if (slope_x * slope_x + slope_z * slope_z > SteepSlope * SteepSlope)
            {
                m_Steep[cell] = 1;
                steep++;
            }
        }

    m_PreviewDirty = true;
    m_BakeGrounded = m_BakePainted - no_ground;
    ELog.Msg(mtInformation, "Wet mask: heights baked for %u cell(s) of %u x %u in %.1f s. Of %u painted cell(s), %u have no ground under them and %u are too steep for the game.",
             traced_count, m_HeightWidth, m_HeightHeight, timer.GetElapsed_sec(), m_BakePainted, no_ground, steep);
    return steep + no_ground;
}

bool CWetMask::Export(const char* file_name)
{
    if (!HasMask())
        return false;
    BakeHeights();
    if (m_BakePainted && !m_BakeGrounded)
    {
        // every height would be 'none' and the game would wet nothing: the mask's objects are gone or renamed
        xr_string names;
        for (const shared_str& name : m_ObjectNames)
            names.append(names.empty() ? "" : ", ").append(name.c_str());
        ELog.DlgMsg(mtError, "Wet mask: no ground was found under the painted pixels. The mask lies on '%s': check that the object is in the scene under that name.",
                    names.c_str());
        return false;
    }

    SWetMaskHeader header = {};
    header.version = WETMASK_VERSION;
    header.width = m_Width;
    header.height = m_Height;
    header.min_x = m_Box.min.x;
    header.min_z = m_Box.min.z;
    header.max_x = m_Box.max.x;
    header.max_z = m_Box.max.z;
    header.height_width = m_HeightWidth;
    header.height_height = m_HeightHeight;
    header.height_min = m_HeightMin;
    header.height_max = m_HeightMax;
    header.mud_color = m_MudColor;

    IWriter* F = FS.w_open(file_name);
    if (!F)
        return false;
    F->w_chunk(WETMASK_CHUNK_HEADER, &header, sizeof(header));
    F->w_chunk(WETMASK_CHUNK_PIXELS | CFS_CompressMark, m_Pixels.data(), m_Pixels.size());
    F->w_chunk(WETMASK_CHUNK_HEIGHTS | CFS_CompressMark, m_Heights.data(), m_Heights.size() * sizeof(u16));
    const size_t written = F->tell();
    FS.w_close(F);

    ELog.Msg(mtInformation, "Wet mask: %u x %u written to level.wetmask, %.1f MB.", m_Width, m_Height,
             float(written) / (1024.f * 1024.f));
    return true;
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
    F.w_u32(m_MaskId);
    F.w_u32(m_StrokeSerial);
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
    // How the mask is shown is not part of an undo step: the view stays as the user has it now (TakeStash).
    F.r_u32();
    F.r_u32();
    F.r_float();
    const u32 mask_id = F.r_u32();
    const u32 serial = F.r_u32();
    const u32 count = F.r_u32();
    for (u32 i = 0; i < count; i++)
    {
        shared_str object_name;
        F.r_stringZ(object_name);
        m_ObjectNames.push_back(object_name);
    }
    clamp(m_Show, u32(shReflectivity), u32(shResult));
    clamp(m_PreviewWetness, 0.f, 1.f);
    // A step recorded with a mask that was since replaced (Create, Import) says nothing about this one's strokes.
    if (mask_id == m_MaskId)
        SyncStrokes(serial);
}
