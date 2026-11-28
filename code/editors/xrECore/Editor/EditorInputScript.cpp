#include "stdafx.h"

#include "EditorInputScript.h"
#include "imgui_editor_items.h"

namespace
{
constexpr int TargetWaitFrames = 60;
constexpr int DefaultDragFrames = 12;
constexpr char QuoteMark = '"'; // a quoted token keeps its opening quote, to tell a label from a word

// Words, numbers and "quoted strings" of a line; '#' outside quotes starts a comment.
void Tokenize(const xr_string& Line, xr_vector<xr_string>& Tokens)
{
	size_t i = 0;
	while (i < Line.size())
	{
		const char c = Line[i];
		if (c == ' ' || c == '\t' || c == '\r')
		{
			++i;
			continue;
		}
		if (c == '#')
			break;
		xr_string Token;
		if (c == '"')
		{
			Token += QuoteMark;
			for (++i; i < Line.size() && Line[i] != '"'; ++i)
				Token += Line[i];
			++i; // the closing quote
		}
		else
		{
			for (; i < Line.size() && Line[i] != ' ' && Line[i] != '\t' && Line[i] != '\r'; ++i)
				Token += Line[i];
		}
		Tokens.push_back(Token);
	}
}

bool IsQuoted(const xr_string& Token)
{
	return !Token.empty() && Token[0] == QuoteMark;
}

bool IsNumber(const xr_string& Token)
{
	if (Token.empty() || IsQuoted(Token))
		return false;
	char* End = nullptr;
	strtod(Token.c_str(), &End);
	return End && *End == 0;
}
// "ctrl+a", "enter": the key and its modifiers; false for a name that is not known.
bool ParseKey(const xr_string& Text, int& Key, int& Mods)
{
	Key = ImGuiKey_None;
	Mods = 0;
	size_t Start = 0;
	while (Start <= Text.size())
	{
		size_t Plus = Text.find('+', Start);
		if (Plus == xr_string::npos)
			Plus = Text.size();
		const xr_string Part = Text.substr(Start, Plus - Start);
		Start = Plus + 1;
		if (Part == "ctrl")
			Mods |= ImGuiMod_Ctrl;
		else if (Part == "shift")
			Mods |= ImGuiMod_Shift;
		else if (Part == "alt")
			Mods |= ImGuiMod_Alt;
		else if (Part.size() == 1 && Part[0] >= 'a' && Part[0] <= 'z')
			Key = ImGuiKey_A + (Part[0] - 'a');
		else if (Part.size() == 1 && Part[0] >= '0' && Part[0] <= '9')
			Key = ImGuiKey_0 + (Part[0] - '0');
		else
		{
			static const struct { const char* Name; ImGuiKey Key; } Names[] = {
				{ "enter", ImGuiKey_Enter }, { "escape", ImGuiKey_Escape }, { "tab", ImGuiKey_Tab },
				{ "backspace", ImGuiKey_Backspace }, { "delete", ImGuiKey_Delete }, { "home", ImGuiKey_Home },
				{ "end", ImGuiKey_End }, { "left", ImGuiKey_LeftArrow }, { "right", ImGuiKey_RightArrow },
				{ "up", ImGuiKey_UpArrow }, { "down", ImGuiKey_DownArrow }, { "space", ImGuiKey_Space } };
			bool Found = false;
			for (const auto& Name : Names)
				if (Part == Name.Name)
				{
					Key = Name.Key;
					Found = true;
				}
			if (!Found)
				return false;
		}
	}
	return Key != ImGuiKey_None;
}
} // namespace

bool CEditorInputScript::ParseTarget(const xr_vector<xr_string>& Tokens, size_t& Index, STarget& Target) const
{
	if (Index >= Tokens.size())
		return false;
	if (IsQuoted(Tokens[Index]))
	{
		Target.Label = Tokens[Index++].substr(1);
		if (Index < Tokens.size() && IsQuoted(Tokens[Index]))
		{
			Target.Window = Target.Label;
			Target.Label = Tokens[Index++].substr(1);
		}
	}
	else if (Index + 1 < Tokens.size() && IsNumber(Tokens[Index]) && IsNumber(Tokens[Index + 1]))
	{
		Target.IsPoint = true;
		Target.X = float(atof(Tokens[Index++].c_str()));
		Target.Y = float(atof(Tokens[Index++].c_str()));
	}
	else
		return false;
	if (Index < Tokens.size() && Tokens[Index][0] == '@')
	{
		if (2 != sscanf(Tokens[Index].c_str(), "@%f,%f", &Target.FX, &Target.FY))
			return false;
		++Index;
	}
	return true;
}

bool CEditorInputScript::Load(const char* FileName)
{
	m_Commands.clear();
	// (plain C file reading: the script is anywhere on disk, not under one of the file system's folders)
	FILE* File = fopen(FileName, "rt");
	if (!File)
	{
		Msg("! -input: cannot open '%s'", FileName);
		return false;
	}
	bool Ok = true;
	int LineNumber = 0;
	string1024 Buffer;
	while (fgets(Buffer, sizeof(Buffer), File))
	{
		++LineNumber;
		if (size_t Length = strlen(Buffer); Length && Buffer[Length - 1] == char(10)) // the line feed
			Buffer[Length - 1] = 0;
		xr_vector<xr_string> Tokens;
		Tokenize(Buffer, Tokens);
		if (Tokens.empty())
			continue;

		SCommand Command;
		Command.Line = LineNumber;
		const xr_string& Word = Tokens[0];
		size_t Index = 1;
		bool Parsed = true;
		if (Word == "wait")
		{
			Command.Type = EType::Wait;
			Parsed = Tokens.size() == 2 && IsNumber(Tokens[1]);
			Command.Frames = Parsed ? atoi(Tokens[1].c_str()) : 0;
			Index = 2;
		}
		else if (Word == "move" || Word == "click" || Word == "rclick" || Word == "dclick")
		{
			Command.Type = Word == "move" ? EType::Move : Word == "click" ? EType::Click : Word == "rclick" ? EType::RClick : EType::DClick;
			Parsed = ParseTarget(Tokens, Index, Command.A);
		}
		else if (Word == "drag")
		{
			Command.Type = EType::Drag;
			Command.Frames = DefaultDragFrames;
			Parsed = ParseTarget(Tokens, Index, Command.A) && Index < Tokens.size() && Tokens[Index] == "to";
			++Index;
			Parsed = Parsed && ParseTarget(Tokens, Index, Command.B);
			if (Parsed && Index + 1 < Tokens.size() && Tokens[Index] == "frames" && IsNumber(Tokens[Index + 1]))
			{
				Command.Frames = std::max(2, atoi(Tokens[Index + 1].c_str()));
				Index += 2;
			}
		}
		else if (Word == "key")
		{
			Command.Type = EType::Key;
			Parsed = Tokens.size() == 2 && ParseKey(Tokens[1], Command.Key, Command.Mods);
			Command.Text = Parsed ? Tokens[1] : "";
			Index = 2;
		}
		else if (Word == "shot" || Word == "log" || Word == "type")
		{
			Command.Type = Word == "shot" ? EType::Shot : Word == "log" ? EType::Log : EType::Type;
			// the rest of the line, quoted or not
			for (; Index < Tokens.size(); ++Index)
			{
				if (!Command.Text.empty())
					Command.Text += " ";
				Command.Text += IsQuoted(Tokens[Index]) ? Tokens[Index].substr(1) : Tokens[Index];
			}
			Parsed = !Command.Text.empty();
		}
		else
			Parsed = false;

		if (!Parsed || Index != Tokens.size())
		{
			Msg("! -input: %s, line %d: cannot read '%s'", FileName, LineNumber, Buffer);
			Ok = false;
			continue;
		}
		m_Commands.push_back(Command);
	}
	fclose(File);
	Msg("* -input: %s, %u commands%s", FileName, u32(m_Commands.size()), Ok ? "" : " (some lines were not read)");
	m_Current = 0;
	m_Step = m_Waited = 0;
	m_Failed = Ok ? 0 : 1;
	m_Started = m_Finished = false;
	return !m_Commands.empty();
}

xr_string CEditorInputScript::Describe(const STarget& Target) const
{
	string512 Text;
	if (Target.IsPoint)
		xr_sprintf(Text, "%.0f %.0f", Target.X, Target.Y);
	else if (Target.Window.empty())
		xr_sprintf(Text, "\"%s\"", Target.Label.c_str());
	else
		xr_sprintf(Text, "\"%s\" \"%s\"", Target.Window.c_str(), Target.Label.c_str());
	return Text;
}

bool CEditorInputScript::Resolve(const STarget& Target, float& X, float& Y) const
{
	if (Target.IsPoint)
	{
		// (with ImGui's multiple viewports the mouse is in desktop coordinates; the main viewport's corner is 0,0
		// otherwise)
		const ImVec2 Origin = ImGui::GetMainViewport()->Pos;
		X = Origin.x + Target.X;
		Y = Origin.y + Target.Y;
		return true;
	}
	float Rect[4];
	if (!ImGuiEditorItems_Find(Target.Window.c_str(), Target.Label.c_str(), Rect))
		return false;
	X = Rect[0] + (Rect[2] - Rect[0]) * Target.FX;
	Y = Rect[1] + (Rect[3] - Rect[1]) * Target.FY;
	return true;
}

void CEditorInputScript::Next()
{
	++m_Current;
	m_Step = m_Waited = 0;
}

void CEditorInputScript::Fail(const SCommand& Command, const STarget& Target)
{
	Msg("! -input: line %d: %s is not on screen, command skipped", Command.Line, Describe(Target).c_str());
	++m_Failed;
	m_Left = m_Right = false;
	Next();
}

bool CEditorInputScript::Update()
{
	if (m_Finished)
		return false;
	if (!m_Started)
	{
		m_Started = true;
		ImGuiEditorItems_Enable(true);
	}
	if (m_Current >= m_Commands.size())
	{
		m_Finished = true;
		m_Left = m_Right = false;
		GUIManager->SetScriptedMouse(false, m_X, m_Y, false, false);
		ImGuiEditorItems_Enable(false);
		Msg("%s -input: done, %u command(s) failed", m_Failed ? "!" : "*", m_Failed);
		return false;
	}

	const SCommand& Command = m_Commands[m_Current];
	switch (Command.Type)
	{
	case EType::Wait:
		if (++m_Step > Command.Frames)
			Next();
		break;
	case EType::Log:
		Msg("* -input: %s", Command.Text.c_str());
		Next();
		break;
	case EType::Type:
		// the characters at once, then two frames for the field to take them
		if (m_Step++ == 0)
		{
			ImGui::GetIO().AddInputCharactersUTF8(Command.Text.c_str());
			Msg("* -input: line %d: type \"%s\"", Command.Line, Command.Text.c_str());
		}
		else if (m_Step > 2)
			Next();
		break;
	case EType::Key:
	{
		// modifiers and key down for two frames, up, a frame of rest
		ImGuiIO& IO = ImGui::GetIO();
		const int Step = m_Step++;
		if (Step == 0 || Step == 2)
		{
			const bool Down = Step == 0;
			if (Command.Mods & ImGuiMod_Ctrl)
				IO.AddKeyEvent(ImGuiMod_Ctrl, Down);
			if (Command.Mods & ImGuiMod_Shift)
				IO.AddKeyEvent(ImGuiMod_Shift, Down);
			if (Command.Mods & ImGuiMod_Alt)
				IO.AddKeyEvent(ImGuiMod_Alt, Down);
			IO.AddKeyEvent(ImGuiKey(Command.Key), Down);
			if (Down)
				Msg("* -input: line %d: key %s", Command.Line, Command.Text.c_str());
		}
		else if (Step >= 3)
			Next();
		break;
	}
	case EType::Shot:
		if (m_Step++ == 0)
			EDevice->RequestScreenshot(Command.Text.c_str());
		else
			Next(); // (the frame after: the shot is of the frame that was requested for)
		break;
	case EType::Move:
	case EType::Click:
	case EType::RClick:
	case EType::DClick:
	{
		if (m_Step == 0)
		{
			if (!Resolve(Command.A, m_X, m_Y))
			{
				if (++m_Waited > TargetWaitFrames)
					Fail(Command, Command.A);
				break;
			}
			if (Command.Type != EType::Move)
				Msg("* -input: line %d: %s %s at %.0f, %.0f", Command.Line,
					Command.Type == EType::Click ? "click" : Command.Type == EType::RClick ? "rclick" : "dclick",
					Describe(Command.A).c_str(), m_X, m_Y);
		}
		bool& Button = Command.Type == EType::RClick ? m_Right : m_Left;
		const int Step = m_Step++;
		if (Command.Type == EType::Move)
		{
			if (Step >= 2)
				Next();
			break;
		}
		// hover two frames, hold two, release; a double click presses again right after
		if (Step == 2)
			Button = true;
		else if (Step == 4)
			Button = false;
		else if (Command.Type == EType::DClick && Step == 5)
			Button = true;
		else if (Command.Type == EType::DClick && Step == 7)
			Button = false;
		else if (Step >= (Command.Type == EType::DClick ? 9 : 6))
			Next();
		break;
	}
	case EType::Drag:
	{
		if (m_Step == 0)
		{
			const bool HaveA = Resolve(Command.A, m_FromX, m_FromY), HaveB = Resolve(Command.B, m_ToX, m_ToY);
			if (!HaveA || !HaveB)
			{
				if (++m_Waited > TargetWaitFrames)
					Fail(Command, HaveA ? Command.B : Command.A);
				break;
			}
			m_X = m_FromX;
			m_Y = m_FromY;
			Msg("* -input: line %d: drag %s at %.0f, %.0f to %s at %.0f, %.0f", Command.Line, Describe(Command.A).c_str(),
				m_FromX, m_FromY, Describe(Command.B).c_str(), m_ToX, m_ToY);
		}
		// hover two frames, press, two frames on, move across, rest three frames over the target, release
		const int Step = m_Step++;
		const int MoveStart = 4, MoveEnd = MoveStart + Command.Frames, Release = MoveEnd + 3;
		if (Step == 2)
			m_Left = true;
		if (Step >= MoveStart)
		{
			const float T = std::min(1.f, float(Step - MoveStart + 1) / float(Command.Frames));
			m_X = m_FromX + (m_ToX - m_FromX) * T;
			m_Y = m_FromY + (m_ToY - m_FromY) * T;
		}
		if (Step == Release)
			m_Left = false;
		if (Step >= Release + 2)
			Next();
		break;
	}
	}

	GUIManager->SetScriptedMouse(true, m_X, m_Y, m_Left, m_Right);
	// The viewport's pick ray (what a click selects, where a drop lands) is refreshed when the engine's input device
	// reports a mouse move, which a scripted mouse never causes: tell the editor it moved (by nothing, so the camera
	// stays), and it takes the ray from the viewport's pointer position, which comes from ImGui.
	if (UI)
		UI->IR_OnMouseMove(0, 0);
	return true;
}
