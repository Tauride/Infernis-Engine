#pragma once
#include "../../Utils/Custom2DProjector.h"
#include <deque>
#include <unordered_map>

// Infernis: the wet mask of a level. One image stretched over the terrain from above, three channels per pixel:
//   green - rate, the base channel: whether the spot gets wet at all (0 = never), and how early in the rain
//           (and how late it dries). The other two channels count only where the rate is above zero.
//   red   - reflectivity: how mirror-like the spot is when fully wet
//   blue  - muddiness: clear film over the ground (0) or opaque mud (255)
// The mask is kept with the scene as wet_mask.tga next to puddles.part; puddles.part holds its box and settings.
// The preview is the mask as a tint, projected onto the mask's objects the way the details tool shows its base
// texture.
class CWetMask : public CCustom2DProjector
{
public:
    enum EShow : u32
    {
        shReflectivity = 0,
        shRate,
        shMuddiness,
        shResult,
    };
    enum
    {
        flDraw = (1 << 0),
        flBlended = (1 << 1),
    };

    // How wet a spot is (0..1) at the level's wetness, by its rate channel (0..1). The game's shader is to use
    // the same curve. A spot starts to get wet once the level's wetness passes 1 - rate, and is fully wet a
    // quarter of the scale later: rate 1 is wet from the first rain, rate 0.5 from half way, rate 0 never.
    // Rates under a quarter do not reach full wetness.
    static float LocalWetness(float wetness, float rate)
    {
        if (rate <= 0.f)
            return 0.f;
        const float value = (wetness - (1.f - rate)) / 0.25f;
        return value < 0.f ? 0.f : (value > 1.f ? 1.f : value);
    }

    CWetMask();
    ~CWetMask();

    bool HasMask() const { return m_Width > 0 && m_Height > 0 && !m_Pixels.empty(); }
    u32 Width() const { return m_Width; }
    u32 Height() const { return m_Height; }
    const Fbox& Box() const { return m_Box; }
    // the objects the mask lies on, for display
    xr_string ObjectsText() const
    {
        xr_string text;
        for (const shared_str& name : m_ObjectNames)
            text.append(text.empty() ? "" : ", ").append(name.c_str());
        return text;
    }

    // Everything, the stash included: a new or another scene.
    void Reset();
    // The scene is being unloaded. The pixels are set aside: an undo step reloads the tool from a stream that
    // carries the settings only, and takes them back. They stay set aside until a mask is created, imported or
    // loaded from a scene file, so that undo and redo across the mask's creation or removal find them.
    void Unload();

    bool Create(float pixel_size);
    bool Import(const char* file_name);
    void Remove();
    // The terrain was moved or edited: the preview is built again.
    void Refresh();

    void OnFrame();
    void RenderPreview();
    void OnDeviceCreate();
    void OnDeviceDestroy();
    void OnObjectRemove(CCustomObject* object);
    void InvalidatePreview() { m_PreviewDirty = true; }

    // The brush. A stroke is StrokeBegin, a StrokeStamp for every place the brush passes, StrokeEnd.
    bool PickGround(const Fvector& start, const Fvector& direction, Fvector& point);
    void StrokeBegin(u32 channel);
    void StrokeStamp(const Fvector& point, float radius, float hardness, float value);
    bool StrokeEnd();

    // The game's copy: level.wetmask (the layout is in xrEngine/WetMaskFormat.h). Bakes the ground heights first.
    bool Export(const char* file_name);
    // The height of the ground under the painted pixels, a metre a cell, and which painted cells the game will
    // leave dry: too steep, or with no ground under them. Made by Export, and by hand for the preview's red
    // marks, which last until the mask is painted on or refreshed. Returns the number of dry cells.
    u32 BakeHeights();

    // puddles.part, text form. The pixels are read from and written to wet_mask.tga in the same folder.
    void LoadLTX(CInifile& ini);
    void SaveLTX(CInifile& ini);
    // The settings alone: undo steps and the scene's binary form.
    void LoadStream(IReader& F);
    void SaveStream(IWriter& F);

    Flags32 m_Flags;
    u32 m_Show;
    float m_PreviewWetness;
    float m_PixelSize;
    u32 m_MudColor;

private:
    // what the user set, kept when the mask is replaced
    struct SSettings
    {
        Flags32 flags;
        u32 show;
        float preview_wetness;
        u32 mud_color;
    };
    SSettings Settings() const;
    void Settings(const SSettings& settings);

    bool CollectObjects(ObjectList& objects, Fbox& box);
    void ResolveObjects(ObjectList& objects);
    void RebuildPreview();
    void BuildPreviewPixels(u32 px0, u32 py0, u32 px1, u32 py1);
    void UpdatePreview(u32 x0, u32 y0, u32 x1, u32 y1);
    void FlushPreview();

    struct SStrokePixel
    {
        u8 before;   // the value when the stroke began
        u8 strength; // the strongest brush weight that touched it, 0..255
    };
    struct SStrokeChange
    {
        u32 index;
        u8 before;
        u8 after;
    };
    struct SStroke
    {
        u32 channel;
        xr_vector<SStrokeChange> pixels;
    };
    void ApplyStroke(const SStroke& stroke, bool forward);
    void SyncStrokes(u32 serial);
    void DestroyPreview();
    void TakeStash();

    xr_vector<u8> m_Pixels; // 3 bytes a pixel: reflectivity, rate, muddiness. Row 0 is the far (max Z) edge.
    u32 m_Width;
    u32 m_Height;
    Fbox m_Box;
    xr_vector<shared_str> m_ObjectNames;

    xr_vector<u8> m_Stash;
    u32 m_StashWidth;
    u32 m_StashHeight;
    bool m_StashFileDirty;
    SSettings m_StashSettings;

    ref_texture m_PreviewTexture;
    IDirect3DTexture9* m_PreviewSurface;
    bool m_PreviewDirty;
    bool m_MeshDirty;
    bool m_FileDirty;
    u32 m_PreviewFactor; // mask pixels to a preview pixel, each way

    // the bake: a cell is HeightNone where nothing is painted or the ray found no ground
    xr_vector<u16> m_Heights;
    xr_vector<u8> m_Steep; // by cell: 0 fine, 1 too steep, 2 painted with no ground
    u32 m_HeightWidth, m_HeightHeight;
    float m_HeightMin, m_HeightMax;
    u32 m_BakePainted, m_BakeGrounded; // painted cells, and those of them that have a height
    void ClearBake();
    bool DryAt(u32 x, u32 y) const; // by mask pixel

    // the part of the mask whose preview is to be made again (UpdatePreview, FlushPreview); empty when x0 >= x1
    u32 m_PendingX0, m_PendingY0, m_PendingX1, m_PendingY1;

    bool m_StrokeActive;
    u32 m_StrokeChannel;
    std::unordered_map<u32, SStrokePixel> m_StrokePixels;
    // The mask's own undo list. The scene's undo steps do not hold the pixels; each holds the number of strokes
    // the mask had (m_StrokeSerial), and going to a step replays this list to that number.
    std::deque<SStroke> m_UndoStrokes;
    std::deque<SStroke> m_RedoStrokes;
    u32 m_StrokeSerial;
    // Which mask this is: a new number for every mask created, imported or loaded. Undo steps carry it, so a
    // step recorded with an earlier mask is not taken for a number of strokes of this one.
    u32 m_MaskId;
};
