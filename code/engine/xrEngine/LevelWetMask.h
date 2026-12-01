#pragma once
#include "WetMaskFormat.h"

struct SGameMtlPair;

// The wet mask of a level (level.wetmask, written by the Level Editor): which ground turns into a thin reflective
// film of water as the level gets wet, and how. Loaded by the renderer that draws it.
class ENGINE_API CLevelWetMask
{
public:
	void Load();
	void Clear();
	// The channels are large and only the renderer's texture needs them: it gives them up once it has that,
	// and calls Load again if it has to make the texture anew.
	void ReleasePixels();

	bool Valid() const { return Header.width > 0 && Header.height > 0; }
	const SWetMaskHeader& GetHeader() const { return Header; }
	// width * height * 3 bytes: reflectivity, rate, muddiness. Empty after ReleasePixels.
	const xr_vector<u8>& GetPixels() const { return Pixels; }
	// height_width * height_height cells, WETMASK_HEIGHT_NONE where there is no painted ground.
	const xr_vector<u16>& GetHeights() const { return Heights; }

	// How wet the painted ground is at a place, 0..1, at the wetness of the level; 0 where the ground is not
	// painted, or the place is further than Tolerance above or below it. From a coarse copy of the rate channel
	// (a cell of the heights each), by the same curve the renderer draws with.
	float WetnessAt(const Fvector& Position, float Wetness, float Tolerance) const;
	// The step sounds of a walker of this material in shallow water (the walker's own pair with water, or a
	// human's); null if the materials have none.
	SGameMtlPair* GetStepPair(u16 Material) const;

private:
	SWetMaskHeader Header = {};
	xr_vector<u8> Pixels;
	xr_vector<u16> Heights;
	xr_vector<u8> Rates; // the strongest rate under each height cell; stays when the pixels are released
	u16 WaterMaterial = u16(-1);
	u16 HumanMaterial = u16(-1);
};
