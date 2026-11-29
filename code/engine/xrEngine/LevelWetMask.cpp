#include "stdafx.h"
#include "LevelWetMask.h"

void CLevelWetMask::Clear()
{
	Header = {};
	Pixels.clear();
	Pixels.shrink_to_fit();
	Heights.clear();
	Heights.shrink_to_fit();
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
		if (!File->find_chunk(WETMASK_CHUNK_HEADER) || File->elapsed() < int(sizeof(Read)))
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
