#pragma once

// Infernis: level.wetmask, the wet mask of a level as the game reads it. Written by the Level Editor
// (CWetMask::Export) on Build and Make Game.
//
// A chunked file (IWriter::w_chunk / IReader::open_chunk):
//   WETMASK_CHUNK_HEADER   SWetMaskHeader
//   WETMASK_CHUNK_PIXELS   width * height * 3 bytes, compressed. A pixel is reflectivity, rate, muddiness. Rate is
//                          the base channel: a pixel whose rate is zero never gets wet. Row 0 is the far edge
//                          (max Z), column 0 the min X edge.
//   WETMASK_CHUNK_HEIGHTS  height_width * height_height u16, compressed, same orientation. The height of the
//                          ground the mask was painted on: y = height_min + value / 65534 * (height_max -
//                          height_min). WETMASK_HEIGHT_NONE where nothing is painted or there is no ground; the
//                          game wets a surface only near this height.
//
// How wet a spot is at the level's wetness: CWetMask::LocalWetness in the editor
// (code/editors/LevelEditor/Editor/Tools/Puddles/WetMask.h); the game's shader uses the same curve.

constexpr u32 WETMASK_VERSION = 1;
constexpr u32 WETMASK_CHUNK_HEADER = 1;
constexpr u32 WETMASK_CHUNK_PIXELS = 2;
constexpr u32 WETMASK_CHUNK_HEIGHTS = 3;
constexpr u16 WETMASK_HEIGHT_NONE = 0xffff;

#pragma pack(push, 4)
struct SWetMaskHeader
{
    u32 version;
    u32 width;         // mask pixels
    u32 height;
    float min_x;       // the box the mask covers, in X and Z
    float min_z;
    float max_x;
    float max_z;
    u32 height_width;  // height cells
    u32 height_height;
    float height_min;  // what the u16 heights span
    float height_max;
    u32 mud_color;     // color_rgba: the level's mud
};
#pragma pack(pop)
