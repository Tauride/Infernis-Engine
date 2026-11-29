#pragma once
#include "WetMaskFormat.h"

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

private:
	SWetMaskHeader Header = {};
	xr_vector<u8> Pixels;
	xr_vector<u16> Heights;
};
