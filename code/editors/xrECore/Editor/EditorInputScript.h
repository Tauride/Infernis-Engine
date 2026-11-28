#pragma once
// Infernis: scripted mouse and keyboard input for the editors' unattended checks ("-input <file>", see EditorCommandLine.h).
// The script is played a command at a time, across frames; the mouse it moves is Dear ImGui's, not the system's:
// the real pointer stays where it is and is ignored by the editor while a script plays, so a run does not disturb
// (and is not disturbed by) someone using the computer.
//
// A script is a text file, one command per line ('#' starts a comment):
//   wait <frames>
//   move <target>
//   click <target>            left button; rclick, dclick: right button, double click
//   drag <target> to <target> [frames <n>]     left button, the way across in n frames (12)
//   type <text>               characters, into the text field that has the focus (click it first)
//   key <key>                 a key press: enter, escape, tab, backspace, delete, home, end, left, right, up, down,
//                             or a letter or digit, with ctrl+, shift+ or alt+ before it (key ctrl+a)
//   shot <file>               a screenshot of the next frame (.png or .bmp)
//   log <text>                a line in the editor's log
// A target is a UI item by its label, or a point in pixels:
//   "label"                   the item with that label, in any window
//   "window" "label"          the item in that window (the name, or the start of it)
//   <x> <y>                   a point of the editor's window
// followed by an optional "@<fx>,<fy>": where in the item's rectangle, as fractions (the default is the middle,
// "@0.5,0.5"). Labels are the ones the code gives its widgets ("Refresh", "canvas" for a viewport); a menu has to
// be opened by a click before its items exist. An item that is not on screen is waited for (60 frames), then the
// command is skipped and counted as failed. The log gets "* -input: ..." lines, and a summary at the end.
//
// The viewport follows the scripted pointer for picking and drops. The keys go to Dear ImGui's widgets (text fields,
// popups), like the mouse: the real keyboard is ignored while a script plays. Not covered: the editors' own
// shortcuts, and the viewport's camera navigation (the engine's DirectInput device, not ImGui).
class ECORE_API CEditorInputScript
{
public:
	bool Load(const char* FileName);
	bool Loaded() const { return !m_Commands.empty(); }
	// Once per frame, before the frame is drawn. Returns false when the script is over.
	bool Update();
	u32 Failed() const { return m_Failed; }

private:
	struct STarget
	{
		bool IsPoint = false;
		float X = 0.f, Y = 0.f;	 // a point
		xr_string Window, Label; // an item
		float FX = 0.5f, FY = 0.5f;
	};
	enum class EType { Wait, Move, Click, RClick, DClick, Drag, Shot, Log, Type, Key };
	struct SCommand
	{
		EType Type = EType::Wait;
		int Line = 0;
		int Frames = 0;
		STarget A, B;
		xr_string Text;
		int Key = 0, Mods = 0; // ImGuiKey, ImGuiMod_ flags
	};

	bool ParseTarget(const xr_vector<xr_string>& Tokens, size_t& Index, STarget& Target) const;
	bool Resolve(const STarget& Target, float& X, float& Y) const;
	xr_string Describe(const STarget& Target) const;
	void Next();
	void Fail(const SCommand& Command, const STarget& Target);

	xr_vector<SCommand> m_Commands;
	size_t m_Current = 0;
	int m_Step = 0;	  // frames spent in the current command, once its targets are found
	int m_Waited = 0; // frames spent waiting for its targets
	u32 m_Failed = 0;
	bool m_Started = false, m_Finished = false;
	float m_X = -1.f, m_Y = -1.f;
	bool m_Left = false, m_Right = false;
	float m_FromX = 0.f, m_FromY = 0.f, m_ToX = 0.f, m_ToY = 0.f;
};
