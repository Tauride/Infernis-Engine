#include "stdafx.h"
#include "LevelWetMask.h"
#include "GameMtlLib.h"

namespace
{
	u16 FindMaterial(const char* Name)
	{
		const auto Material = GMLib.GetMaterialIt(Name);
		return Material == GMLib.LastMaterial() ? GAMEMTL_NONE_IDX : u16(Material - GMLib.FirstMaterial());
	}
}

void CLevelWetMask::Clear()
{
	Header = {};
	Pixels.clear();
	Pixels.shrink_to_fit();
	Heights.clear();
	Heights.shrink_to_fit();
	Rates.clear();
	Rates.shrink_to_fit();
	WaterMaterial = GAMEMTL_NONE_IDX;
	HumanMaterial = GAMEMTL_NONE_IDX;
}

float CLevelWetMask::WetnessAt(const Fvector& Position, float Wetness, float Tolerance) const
{
	if (Rates.empty() || Wetness <= 0.f)
		return 0.f;
	const float U = (Position.x - Header.min_x) / (Header.max_x - Header.min_x);
	const float V = 1.f - (Position.z - Header.min_z) / (Header.max_z - Header.min_z);
	if (U < 0.f || V < 0.f || U >= 1.f || V >= 1.f)
		return 0.f;
	const size_t Cell = size_t(u32(V * float(Header.height_height))) * Header.height_width + u32(U * float(Header.height_width));

	const u16 Height = Heights[Cell];
	if (Height == WETMASK_HEIGHT_NONE)
		return 0.f;
	const float Ground = Header.height_min + float(Height) / 65534.f * (Header.height_max - Header.height_min);
	if (std::abs(Position.y - Ground) > Tolerance)
		return 0.f;

	// The rate, blended between the four cells around the place: a cell holds the strongest rate under it, and
	// taken whole it would reach a metre past the edge of a painted spot.
	const float X = U * float(Header.height_width) - 0.5f, Y = V * float(Header.height_height) - 0.5f;
	const int X0 = int(std::floor(X)), Y0 = int(std::floor(Y));
	const float FX = X - float(X0), FY = Y - float(Y0);
	float Rate = 0.f;
	for (int J = 0; J < 2; ++J)
		for (int I = 0; I < 2; ++I)
		{
			const int CX = std::clamp(X0 + I, 0, int(Header.height_width) - 1), CY = std::clamp(Y0 + J, 0, int(Header.height_height) - 1);
			Rate += float(Rates[size_t(CY) * Header.height_width + CX]) / 255.f * (I ? FX : 1.f - FX) * (J ? FY : 1.f - FY);
		}
	// (CWetMask::LocalWetness in the editor, local_wetness in water_puddles_mask.ps)
	if (Rate <= 0.f)
		return 0.f;
	return clampr((Wetness - (1.f - Rate)) / 0.25f, 0.f, 1.f);
}

SGameMtlPair* CLevelWetMask::GetStepPair(u16 Material) const
{
	if (WaterMaterial == GAMEMTL_NONE_IDX)
		return nullptr;
	SGameMtlPair* Own = Material != GAMEMTL_NONE_IDX ? GMLib.GetMaterialPair(Material, WaterMaterial) : nullptr;
	if (Own && !Own->StepSounds.empty())
		return Own;
	SGameMtlPair* Human = HumanMaterial != GAMEMTL_NONE_IDX ? GMLib.GetMaterialPair(HumanMaterial, WaterMaterial) : nullptr;
	return Human && !Human->StepSounds.empty() ? Human : nullptr;
}

void CLevelWetMask::ReleasePixels()
{
	Pixels.clear();
	Pixels.shrink_to_fit();
}

void CLevelWetMask::Load()
{
	Clear();
	string_path Path;
	if (!FS.exist(Path, "$level$", "level.wetmask"))
		return;

	IReader* File = FS.r_open(Path);
	if (!File)
		return;

	bool Loaded = false;
	do
	{
		SWetMaskHeader Read = {};
		if (File->find_chunk(WETMASK_CHUNK_HEADER) < sizeof(Read))
		{
			Msg("! level.wetmask: no header, the file is ignored");
			break;
		}
		File->r(&Read, sizeof(Read));
		if (Read.version != WETMASK_VERSION)
		{
			Msg("! level.wetmask: version %u, this engine reads %u; the file is ignored", Read.version, WETMASK_VERSION);
			break;
		}
		const bool Sizes = Read.width && Read.height && Read.height_width && Read.height_height &&
			Read.width <= 16384 && Read.height <= 16384 && Read.height_width <= 16384 && Read.height_height <= 16384;
		if (!Sizes || !(Read.max_x > Read.min_x) || !(Read.max_z > Read.min_z) || !(Read.height_max > Read.height_min))
		{
			Msg("! level.wetmask: bad sizes or box, the file is ignored");
			break;
		}

		// (open_chunk unpacks a compressed chunk)
		const size_t PixelBytes = size_t(Read.width) * Read.height * 3;
		IReader* Chunk = File->open_chunk(WETMASK_CHUNK_PIXELS);
		if (!Chunk || size_t(Chunk->length()) != PixelBytes)
		{
			Msg("! level.wetmask: the pixels are missing or of another size, the file is ignored");
			if (Chunk)
				Chunk->close();
			break;
		}
		Pixels.resize(PixelBytes);
		Chunk->r(Pixels.data(), PixelBytes);
		Chunk->close();

		const size_t Cells = size_t(Read.height_width) * Read.height_height;
		Chunk = File->open_chunk(WETMASK_CHUNK_HEIGHTS);
		if (!Chunk || size_t(Chunk->length()) != Cells * sizeof(u16))
		{
			Msg("! level.wetmask: the heights are missing or of another size, the file is ignored");
			if (Chunk)
				Chunk->close();
			break;
		}
		Heights.resize(Cells);
		Chunk->r(Heights.data(), Cells * sizeof(u16));
		Chunk->close();

		Header = Read;
		Loaded = true;

		// The rate under each height cell, for WetnessAt. (Made again on a reload for the renderer.)
		Rates.assign(Cells, 0);
		for (u32 Y = 0; Y < Read.height; ++Y)
		{
			const u8* Row = Pixels.data() + size_t(Y) * Read.width * 3;
			const size_t CellRow = size_t(std::min(Read.height_height - 1, u32(u64(Y) * Read.height_height / Read.height))) * Read.height_width;
			for (u32 X = 0; X < Read.width; ++X)
			{
				const u8 Rate = Row[X * 3 + 1];
				if (!Rate)
					continue;
				u8& Kept = Rates[CellRow + std::min(Read.height_width - 1, u32(u64(X) * Read.height_width / Read.width))];
				Kept = std::max(Kept, Rate);
			}
		}
		WaterMaterial = FindMaterial("materials\\water");
		HumanMaterial = FindMaterial("creatures\\human");
	} while (false);
	FS.r_close(File);

	if (!Loaded)
	{
		Clear();
		return;
	}
	Msg("* level.wetmask: %u x %u pixels over %.0f x %.0f m, heights %u x %u", Header.width, Header.height,
		Header.max_x - Header.min_x, Header.max_z - Header.min_z, Header.height_width, Header.height_height);
}
