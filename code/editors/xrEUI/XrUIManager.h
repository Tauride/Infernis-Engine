#pragma once
#include <d3d9.h>

enum TShiftState_
{
	ssNone = 0,
	ssShift = 1,
	ssLeft = 2,
	ssRight = 4,
	ssCtrl = 8,
	ssAlt = 16,
};
using TShiftState = int;
inline int UIToolBarSize = 28;

class XREUI_API XrUIManager
{
public:
	XrUIManager();
	void PushBegin(IEditorWnd*ui,bool need_deleted =true);
	void Push(IEditorWnd*ui,bool need_deleted =true);
	void Remove(IEditorWnd*ui);
	void Draw();
		
	virtual ~XrUIManager();

	void Initialize(HWND hWnd, IDirect3DDevice9* device,const char*ini_path);
	void Destroy();

	bool ProcessEvent(void* Event);

	void BeginFrame();
	void EndFrame();
	void MDIUpdate();

	void ResetBegin();
	void ResetEnd(void* NewDevice);
	virtual bool 	ApplyShortCut(DWORD Key, TShiftState Shift)=0;

	inline float GetMenuBarHeight()const { return m_MenuBarHeight; }

	inline float GetMenuBarButtonHeight()const { return m_MenuBarButtonHeight; }


	inline TShiftState GetShiftState()const { return m_ShiftState; };
	virtual bool IsPlayInEditor() { return false; }
	void ApplyShortCutInput(DWORD Key);

	// Infernis: a mouse played by a script (xrECore's EditorInputScript). While it is active, Dear ImGui gets this
	// position and these buttons every frame and the real mouse is ignored.
	void SetScriptedMouse(bool Active, float X, float Y, bool Left, bool Right);
	bool IsScriptedMouse() const { return m_ScriptedMouse; }

	float GetScaleDpi() const { return m_ScaleDpi; }
	float ScaleByDpi(float value) const { return value * m_ScaleDpi; }

protected:
	virtual void OnDrawUI();
	// Infernis: called once, before the main dock space is first drawn, when the saved layout (the editor's
	// *_imgui.ini) has no docked windows, i.e. on a first run. An editor docks its windows into DockSpaceId here.
	// IX-Ray has no default layout: every window opens small and undocked.
	virtual void BuildDefaultLayout(unsigned int DockSpaceId) {}

private:
	bool m_DefaultLayoutChecked = false;
	bool m_ScriptedMouse = false, m_ScriptedLeft = false, m_ScriptedRight = false;
	float m_ScriptedX = 0.f, m_ScriptedY = 0.f;
	float m_MenuBarHeight;
	float m_MenuBarButtonHeight;
	TShiftState m_ShiftState;
	xr_vector<IEditorWnd*> m_UIArray;
	string_path m_name_ini;
	float m_ScaleDpi;

public: 
	template<typename T> 
	IC bool HasWindow() const
	{
		return std::any_of
		(
			m_UIArray.begin(), m_UIArray.end(),
			[](IEditorWnd* Form)
			{
				return dynamic_cast<T*>(Form); // Infernis: no xrCore smart_cast here
			}
		);
	}

	bool IsEnableInput = true;
	EDragDropType DnDType = EDragDropType::None;
	virtual void* LoadTexture(const char*) const { return nullptr; };
	void* SearchIcon = nullptr;
};

extern XREUI_API XrUIManager* GUIManager;