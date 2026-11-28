#pragma once
class ESceneGroupTool;
class UIGroupTool :public UIToolCustom
{
public:
	UIGroupTool();
	virtual ~UIGroupTool();
	virtual void Draw();
	virtual void OnDrawUI();
	ESceneGroupTool* ParentTools;
private:
	void MultiSelByRefObject(bool clear_prev);
	void SelByRefObject(bool flag);
	float m_selPercent;
	xr_string m_Current;
	bool m_ChooseGroup;
	// Infernis: the Save As Template dialog (a category, which is a folder under the groups folder, and a name)
	void DrawSaveTemplateDialog();
	bool m_OpenSaveTemplate = false;
	string256 m_TemplateCategory = "";
	string128 m_TemplateName = "";
};