#pragma once

// Dear ImGui integration (code/3rd-party/imgui: Win32 backend here, D3D9 and D3D11
// backends in the renderers): in-game debug overlays drawn on top of the frame, after
// the HUD and UI. Ported from the X-Ray 1.0 (Shadow of Chornobyl) engine fork.
// Renderer backends: D3D9 (R1, R2), D3D10 (R3), D3D11 (R4).

// psDebugOverlay - which overlays are shown (console: rs_show_fps, off by default)
enum {
	dbgShowFPS						= (1ul<<0ul),
};
ENGINE_API extern	Flags32		psDebugOverlay;

namespace xr_imgui
{
	void	OnDeviceCreate		();		// after HW.CreateDevice
	void	OnDeviceDestroy		();		// before HW.DestroyDevice
	void	OnDeviceResetBegin	();		// before HW.Reset
	void	OnDeviceResetEnd	();		// after HW.Reset
	void	Render				();		// between BeginScene and EndScene

	// The window's messages, for the windows that take input (the material editor). True: the message is
	// ImGui's and the game must not handle it.
	bool	OnWindowMessage		(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT& result);

	// The game DLL draws its ImGui windows (the material editor) through this: called every frame after
	// NewFrame with the engine's context (an ImGuiContext*; the DLL has its own copy of the ImGui code and
	// must be pointed at it). Null takes it away.
	typedef void (*GameDraw)(void* imgui_context);
	ENGINE_API void	SetGameDraw	(GameDraw draw);
};
