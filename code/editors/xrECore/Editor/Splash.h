#pragma once
// The editors' start-up splash screen: a background image, a spinner, a progress bar and a status line, drawn by its
// own thread while the editor starts. From IX-Ray (src/xrPlay/Splash.cpp, which its launcher shares); here it is the
// editors' only, without the launcher's seasonal effects.
namespace splash
{
enum class EEditor
{
	Level,
	Shader,
	Actor,
	Particle
};

// Shows the splash. Not shown for unattended runs ("-frames <n>", "-input <file>") or with "-nosplash": it stays on top of other
// windows. The video subsystem of SDL is initialised here, on the calling (main) thread.
ECORE_API void Start(EEditor Editor, const char* CmdLine);
// Status has to stay valid until the splash is closed (a string literal).
ECORE_API void SetProgressStatus(int Percent, const char* Status);
// Closes the splash and waits for its thread. Safe to call when it was not shown.
ECORE_API void Close();
} // namespace splash
