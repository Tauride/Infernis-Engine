#include "stdafx.h"

#include "Splash.h"
#include "SplashResources.h"
#include "EditorCommandLine.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <thread>

// The images are resources of this module (xrECore.rc), not of the editor's executable.
EXTERN_C IMAGE_DOS_HEADER __ImageBase;

namespace splash
{
namespace
{
std::thread Worker;
std::atomic<bool> Running{ false };
std::atomic<int> ProgressPercent{ 0 };
std::atomic<const char*> StatusText{ "" };
int BackgroundId = 0;

// The spinner: an atlas of frames
constexpr int SpinnerCols = 8;
constexpr int SpinnerRows = 2;
constexpr float SpinnerFrameTime = 0.05f;
// The font: an atlas of the characters from the space on
constexpr int FontCharsPerRow = 14;
constexpr int FontCharsPerCol = 7;

constexpr float ProgressBarHeight = 10.f;

// Infernis: the images are 32-bit BMP files with alpha, which SDL reads itself; IX-Ray's are PNG files decoded with
// stb_image, which Infernis does not have.
SDL_Surface* LoadImageResource(int Id)
{
	HMODULE Module = (HMODULE)&__ImageBase;
	HRSRC Resource = FindResourceA(Module, MAKEINTRESOURCEA(Id), "SPLASH");
	HGLOBAL Memory = Resource ? LoadResource(Module, Resource) : nullptr;
	const void* Data = Memory ? LockResource(Memory) : nullptr;
	const DWORD Size = Resource ? SizeofResource(Module, Resource) : 0;
	if (!Data || !Size)
		return nullptr;
	return SDL_LoadBMP_IO(SDL_IOFromConstMem(Data, Size), true);
}

SDL_Texture* MakeTexture(SDL_Renderer* Renderer, SDL_Surface*& Surface)
{
	SDL_Texture* Texture = Surface ? SDL_CreateTextureFromSurface(Renderer, Surface) : nullptr;
	if (Surface)
		SDL_DestroySurface(Surface);
	Surface = nullptr;
	return Texture;
}

void DrawText(SDL_Renderer* Renderer, SDL_Texture* Font, const char* Text, float X, float Y)
{
	if (!Font || !Text)
		return;
	float FontW = 0.f, FontH = 0.f;
	SDL_GetTextureSize(Font, &FontW, &FontH);
	const float CharW = float(int(FontW) / FontCharsPerRow), CharH = float(int(FontH) / FontCharsPerCol);
	for (size_t i = 0; Text[i]; ++i)
	{
		const int Index = int((unsigned char)Text[i]) - 32;
		if (Index < 0 || Index >= FontCharsPerRow * FontCharsPerCol)
			continue;
		const SDL_FRect Src = { float(Index % FontCharsPerRow) * CharW, float(Index / FontCharsPerRow) * CharH, CharW, CharH };
		const SDL_FRect Dst = { X + float(i) * CharW, Y, CharW, CharH };
		SDL_RenderTexture(Renderer, Font, &Src, &Dst);
	}
}

void Run()
{
	SDL_Surface* BackgroundSurface = LoadImageResource(BackgroundId);
	SDL_Surface* SpinnerSurface = LoadImageResource(IDB_LOAD_ICON);
	SDL_Surface* FontSurface = LoadImageResource(IDB_FONT);

	SDL_Window* Window = nullptr;
	SDL_Renderer* Renderer = nullptr;
	const int Width = BackgroundSurface ? BackgroundSurface->w : 0, Height = BackgroundSurface ? BackgroundSurface->h : 0;
	if (BackgroundSurface)
	{
		// Infernis: sized by the display's scale (the editors are DPI-aware; IX-Ray's stays at the image's size)
		float Scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
		if (Scale < 1.f)
			Scale = 1.f;
		SDL_WindowFlags Flags = SDL_WINDOW_BORDERLESS | SDL_WINDOW_NOT_FOCUSABLE | SDL_WINDOW_UTILITY;
		if (!IsDebuggerPresent())
			Flags |= SDL_WINDOW_ALWAYS_ON_TOP;
		if (!SDL_CreateWindowAndRenderer("Infernis Editor", int(float(Width) * Scale), int(float(Height) * Scale), Flags,
										 &Window, &Renderer))
			SDL_Log("Splash: no window (%s)", SDL_GetError()); // (not Msg: the core's log may not be up yet)
	}

	if (Window && Renderer)
	{
		SDL_SetRenderLogicalPresentation(Renderer, Width, Height, SDL_LOGICAL_PRESENTATION_LETTERBOX);
		SDL_Texture* Background = MakeTexture(Renderer, BackgroundSurface);
		SDL_Texture* Spinner = MakeTexture(Renderer, SpinnerSurface);
		SDL_Texture* Font = MakeTexture(Renderer, FontSurface);

		float SpinnerW = 0.f, SpinnerH = 0.f, FontW = 0.f, FontH = 0.f;
		if (Spinner)
			SDL_GetTextureSize(Spinner, &SpinnerW, &SpinnerH);
		if (Font)
			SDL_GetTextureSize(Font, &FontW, &FontH);
		const float FrameW = float(int(SpinnerW) / SpinnerCols), FrameH = float(int(SpinnerH) / SpinnerRows);
		const float CharH = float(int(FontH) / FontCharsPerCol);

		int CurrentFrame = 0;
		float Timer = 0.f;
		Uint64 PrevTicks = SDL_GetTicks();
		while (Running)
		{
			// Infernis: the window belongs to this thread, so its messages are taken here (the editor's main thread
			// is busy starting up, and a window that takes none is shown as not responding once it is clicked)
			MSG Message;
			while (PeekMessageW(&Message, nullptr, 0, 0, PM_REMOVE))
			{
				TranslateMessage(&Message);
				DispatchMessageW(&Message);
			}

			const Uint64 Now = SDL_GetTicks();
			Timer += float(Now - PrevTicks) / 1000.f;
			PrevTicks = Now;
			while (Timer >= SpinnerFrameTime)
			{
				Timer -= SpinnerFrameTime;
				CurrentFrame = (CurrentFrame + 1) % (SpinnerCols * SpinnerRows);
			}

			SDL_SetRenderDrawColor(Renderer, 0, 0, 0, 255);
			SDL_RenderClear(Renderer);
			if (Background)
				SDL_RenderTexture(Renderer, Background, nullptr, nullptr);

			if (Spinner)
			{
				const SDL_FRect Src = { float(CurrentFrame % SpinnerCols) * FrameW, float(CurrentFrame / SpinnerCols) * FrameH,
										FrameW, FrameH };
				const SDL_FRect Dst = { 1.f, float(Height) - ProgressBarHeight - FrameH, FrameW, FrameH };
				SDL_RenderTexture(Renderer, Spinner, &Src, &Dst);
			}

			const float Progress = float(std::clamp(ProgressPercent.load(), 0, 100));
			const SDL_FRect BarBack = { 0.f, float(Height) - ProgressBarHeight, float(Width), ProgressBarHeight };
			const SDL_FRect BarFill = { BarBack.x, BarBack.y, Progress * BarBack.w / 100.f, BarBack.h };
			SDL_SetRenderDrawColor(Renderer, 30, 30, 30, 255);
			SDL_RenderFillRect(Renderer, &BarBack);
			SDL_SetRenderDrawColor(Renderer, 255, 120, 0, 255); // Infernis: the editors' accent (IX-Ray: blue)
			SDL_RenderFillRect(Renderer, &BarFill);

			DrawText(Renderer, Font, StatusText.load(), 32.f, BarBack.y - CharH - CharH / 3.f);

			SDL_RenderPresent(Renderer);
			SDL_Delay(16);
		}

		if (Background)
			SDL_DestroyTexture(Background);
		if (Spinner)
			SDL_DestroyTexture(Spinner);
		if (Font)
			SDL_DestroyTexture(Font);
	}

	if (BackgroundSurface)
		SDL_DestroySurface(BackgroundSurface);
	if (SpinnerSurface)
		SDL_DestroySurface(SpinnerSurface);
	if (FontSurface)
		SDL_DestroySurface(FontSurface);
	if (Renderer)
		SDL_DestroyRenderer(Renderer);
	if (Window)
		SDL_DestroyWindow(Window);
}
} // namespace

void Start(EEditor Editor, const char* CmdLine)
{
	if (Worker.joinable())
		return;
	string_path Value = "";
	if (HasCommandLineOption(CmdLine, "-nosplash") || ReadCommandLineValue(CmdLine, "-frames ", Value) ||
		ReadCommandLineValue(CmdLine, "-input ", Value))
		return;
	// (on this thread, before the splash's: the editor initialises SDL's subsystems on the main thread too)
	if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
		return;

	switch (Editor)
	{
	case EEditor::Level: BackgroundId = IDB_LE; break;
	case EEditor::Shader: BackgroundId = IDB_SE; break;
	case EEditor::Actor: BackgroundId = IDB_AE; break;
	case EEditor::Particle: BackgroundId = IDB_PE; break;
	}
	ProgressPercent = 0;
	StatusText = "";
	Running = true;
	Worker = std::thread(Run);
}

void SetProgressStatus(int Percent, const char* Status)
{
	ProgressPercent = Percent;
	StatusText = Status ? Status : "";
}

void Close()
{
	Running = false;
	if (Worker.joinable())
		Worker.join();
}
} // namespace splash
