#include "stdafx.h"
#include <random> // std::shuffle (IX-Ray: random_shuffle, gone in C++17)
#include "UIGroupTool.h"
#include "UI/UITemplatesPanel.h"

int CheckSmartCoverNodes(bool bSelect); // Editor/Tools/Group/SmartCoverCheck.cpp

#include <algorithm>

UIGroupTool::UIGroupTool()
{
	m_ChooseGroup = false;
	m_selPercent = true;
}

UIGroupTool::~UIGroupTool()
{
}
void UIGroupTool::Draw()
{
	m_Current = ParentTools->GetCurrentObject(); // Infernis: the Templates window sets it too
			float	ItemSpacingX	= ImGui::GetStyle().ItemSpacing.x;
	const	float	TableRowHeight	= XRay::ImGui::GetEditorSize(XRay::ImGui::EEditorSizes::TableRowHeight);
	if (XRay::ImGui::BeginDarkChild("ObjectToolsBorder", { 0, 0 }, ImGuiChildFlags_AutoResizeY))
	{
		ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 0.f);

		ImGui::SetNextItemOpen(true, ImGuiCond_FirstUseEver);
		if (XRay::ImGui::BeginExpand("Commands"))
		{
			float SizeX = (ImGui::GetContentRegionAvail().x - ItemSpacingX) / 2;
			if (XRay::ImGui::Button("Group", { SizeX, 0 })) ParentTools->GroupObjects();
			ImGui::SameLine(0, ItemSpacingX);
			if (XRay::ImGui::Button("Ungroup", { SizeX, 0 })) ParentTools->UngroupObjects();
			ImGui::Separator();
			if (XRay::ImGui::Button("Make Thumbnail", { SizeX, 0 })) ParentTools->MakeThumbnail();
			ImGui::SameLine(0, ItemSpacingX);
			if (XRay::ImGui::Button("Save As ...", { SizeX, 0 })) ParentTools->SaveSelectedObject();
			XRay::ImGui::EndExpand();
		}

		// Infernis: templates (group files) and the link of the groups placed from them
		ImGui::SetNextItemOpen(true, ImGuiCond_FirstUseEver);
		if (XRay::ImGui::BeginExpand("Template"))
		{
			float SizeX = (ImGui::GetContentRegionAvail().x - ItemSpacingX) / 2;
			if (XRay::ImGui::Button("Detach", { SizeX, 0 })) { ParentTools->DetachSelected(); Tools->UpdateProperties(true); }
			ImGui::SameLine(0, ItemSpacingX);
			if (XRay::ImGui::Button("Revert", { SizeX, 0 })) { ParentTools->RevertSelected(); Tools->UpdateProperties(true); }
			if (XRay::ImGui::Button("Save As New ...", { SizeX, 0 })) m_OpenSaveTemplate = true; // (DrawSaveTemplateDialog)
			ImGui::SameLine(0, ItemSpacingX);
			if (XRay::ImGui::Button("Update Template", { SizeX, 0 })) { ParentTools->SaveSelectedAsTemplate(false); Tools->UpdateProperties(true); }
			if (XRay::ImGui::Button("Browse Templates ...", { SizeX, 0 })) UITemplatesPanel::Show();
			ImGui::SameLine(0, ItemSpacingX);
			if (XRay::ImGui::Button("Reload All Linked", { SizeX, 0 })) { ParentTools->ReloadAllLinked(); Tools->UpdateProperties(true); }
			if (XRay::ImGui::Button("Check Smart Covers", { -0.01f, 0 })) CheckSmartCoverNodes(true);
			if (XRay::ImGui::Button("Add Selected To Group", { -0.01f, 0 })) { ParentTools->AddSelectedToGroup(); Tools->UpdateProperties(true); }

			CGroupObject* Group = ParentTools->SingleSelectedGroup(false);
			xr_string State = "no single group selected";
			if (Group)
				State = !Group->HasReference() ? "no template" : xr_string(Group->IsDetached() ? "detached from " : "linked to ") + Group->RefName();
			XRay::ImGui::TextFramed("Link: %s", { -0.01, 0 }, { 0, 0.5f}, true, State.c_str());
			XRay::ImGui::EndExpand();
		}

		ImGui::SetNextItemOpen(true, ImGuiCond_FirstUseEver);
		if (XRay::ImGui::BeginExpand("Current Object"))
		{
			float SizeX = (ImGui::GetContentRegionAvail().x - ItemSpacingX) / 2;
			if (XRay::ImGui::Button("Select ...", { SizeX, 0 }))
			{
				string_path ObjectPath = {};

				FS.update_path(ObjectPath, _groups_, "");
				FS.rescan_path(ObjectPath, true);

				UIChooseForm::SelectItem(smGroup, 1, m_Current.c_str());
				m_ChooseGroup = true;
			}
			ImGui::SameLine(0, ItemSpacingX);
			if (XRay::ImGui::Button("Reload Refs", { SizeX, 0 }))
			{
				ParentTools->ReloadRefsSelectedObject();
				//bForceInitListBox = true;
				Tools->UpdateProperties(true);
			}
			XRay::ImGui::TextFramed("Current: %s", { -0.01, 0 }, { 0, 0.5f}, true, m_Current.c_str() ? m_Current.c_str() : "");

			XRay::ImGui::EndExpand();
		}

		ImGui::SetNextItemOpen(true, ImGuiCond_FirstUseEver);
		if (XRay::ImGui::BeginExpand("Reference Select"))
		{
			if (XRay::ImGui::BeginTable("##objecttools_refselect", 4, ImGuiTableFlags_BordersInner | ImGuiTableFlags_RowBg))
			{
												ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed);					ImGui::TableSetupColumn("-", ImGuiTableColumnFlags_WidthFixed);														ImGui::TableSetupColumn("--", ImGuiTableColumnFlags_WidthFixed);													ImGui::TableSetupColumn("--", ImGuiTableColumnFlags_WidthStretch);
				XRay::ImGui::TableNextRow();	XRay::ImGui::TableNextColumn();	XRay::ImGui::TextFramed("Select by Current: ");		XRay::ImGui::TableNextColumn();		if (XRay::ImGui::Button(" +", { GUIManager->ScaleByDpi(24.f), 0})) { SelByRefObject(true); }		XRay::ImGui::TableNextColumn();		if (XRay::ImGui::Button(" -", { GUIManager->ScaleByDpi(24.f), 0})) { SelByRefObject(false); }
				XRay::ImGui::TableNextRow();	XRay::ImGui::TableNextColumn();	XRay::ImGui::TextFramed("Select by Selected: ");	XRay::ImGui::TableNextColumn();		if (XRay::ImGui::Button("=%", { GUIManager->ScaleByDpi(24.f), 0})) { MultiSelByRefObject(true); }	XRay::ImGui::TableNextColumn();		if (XRay::ImGui::Button("+%", { GUIManager->ScaleByDpi(24.f), 0})) { MultiSelByRefObject(false); }	XRay::ImGui::TableNextColumn();		ImGui::SetNextItemWidth(-TableRowHeight); ImGui::DragFloat("%", &m_selPercent, 1, 0, 100, "%.1f");
				XRay::ImGui::EndTable();
			}

			XRay::ImGui::EndExpand();
		}

		ImGui::SetNextItemOpen(true, ImGuiCond_FirstUseEver);
		if (XRay::ImGui::BeginExpand("Pivot Alignment"))
		{
			float SizeX = (ImGui::GetContentRegionAvail().x - ItemSpacingX) / 2;
			{
				if (XRay::ImGui::Button("Center To Group", { SizeX, 0 })) { ParentTools->CenterToGroup(); }
				ImGui::SameLine(0, ItemSpacingX);
				if (XRay::ImGui::Button("Align To Object...", { SizeX, 0 })) { ParentTools->AlignToObject(); }
			}
			XRay::ImGui::EndExpand();
		}

		ImGui::PopStyleVar(); // IndentSpacing

		XRay::ImGui::EndDarkChild();
	}
	DrawSaveTemplateDialog();
}

// Infernis: Save As New. A template is a group file under the groups folder; its folder there is its category in the
// Templates window. The dialog asks for both, shows the file it makes, and says what saving replaces: an existing
// template, and the scene's other linked groups of it, which are rebuilt. (IX-Ray: the system's file dialog.)
void UIGroupTool::DrawSaveTemplateDialog()
{
	if (m_OpenSaveTemplate)
	{
		m_OpenSaveTemplate = false;
		CGroupObject* Group = ParentTools->SingleSelectedGroup(true);
		if (!Group)
			return;
		// the group's own template as the start, or its name for a group that has none
		xr_string Ref = Group->HasReference() ? Group->RefName() : Group->GetName();
		const size_t Slash = Ref.find_last_of("\\/");
		xr_strcpy(m_TemplateCategory, Slash == xr_string::npos ? "" : Ref.substr(0, Slash).c_str());
		xr_strcpy(m_TemplateName, Slash == xr_string::npos ? Ref.c_str() : Ref.substr(Slash + 1).c_str());
		ImGui::OpenPopup("Save As Template");
	}

	ImGui::SetNextWindowSize({ GUIManager->ScaleByDpi(420.f), 0.f }, ImGuiCond_Appearing);
	if (!ImGui::BeginPopupModal("Save As Template", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		return;

	const float ComboWidth = ImGui::GetFrameHeight();
	ImGui::TextUnformatted("Category (a folder; nested with \\, as covers\\sit_low)");
	ImGui::SetNextItemWidth(GUIManager->ScaleByDpi(400.f) - ComboWidth - ImGui::GetStyle().ItemSpacing.x);
	ImGui::InputText("##template_category", m_TemplateCategory, sizeof(m_TemplateCategory));
	ImGui::SameLine();
	if (ImGui::BeginCombo("##template_categories", "", ImGuiComboFlags_NoPreview | ImGuiComboFlags_PopupAlignLeft))
	{
		for (const xr_string& Category : UITemplatesPanel::Categories())
			if (!Category.empty() && ImGui::Selectable(Category.c_str()))
				xr_strcpy(m_TemplateCategory, Category.c_str());
		ImGui::EndCombo();
	}
	ImGui::TextUnformatted("Name");
	ImGui::SetNextItemWidth(GUIManager->ScaleByDpi(400.f));
	ImGui::InputText("##template_name", m_TemplateName, sizeof(m_TemplateName));

	// The reference: category\name, lower case, as the file system keeps names
	auto Clean = [](const char* Text, bool Folders)
	{
		xr_string Out;
		for (const char* c = Text; *c; ++c)
		{
			if (*c == '/' || *c == '\\')
			{
				if (Folders && !Out.empty() && Out.back() != '\\')
					Out += '\\';
			}
			else if (!strchr(":*?\"<>|", *c))
				Out += char(tolower((unsigned char)*c));
		}
		while (!Out.empty() && (Out.back() == ' ' || Out.back() == '\\' || Out.back() == '.'))
			Out.pop_back();
		while (!Out.empty() && Out.front() == ' ')
			Out.erase(Out.begin());
		return Out;
	};
	const xr_string Category = Clean(m_TemplateCategory, true), Name = Clean(m_TemplateName, false);
	const bool Valid = !Name.empty() && Category.find("..") == xr_string::npos;
	const xr_string Ref = Category.empty() ? Name : Category + "\\" + Name;

	CGroupObject* Group = ParentTools->SingleSelectedGroup(false);
	bool Exists = false;
	int Others = 0;
	if (Valid)
	{
		string_path File;
		FS.update_path(File, _groups_, (Ref + ".group").c_str());
		Exists = !!FS.exist(File);
		Others = ParentTools->CountLinkedGroups(Ref.c_str(), Group);
		ImGui::TextDisabled("groups\\%s.group", Ref.c_str());
	}
	else
		ImGui::TextDisabled("Give the template a name.");
	if (Exists)
		ImGui::TextColored(ImVec4(1.f, 0.6f, 0.2f, 1.f), "This template exists and will be replaced.");
	if (Others)
		ImGui::TextColored(ImVec4(1.f, 0.6f, 0.2f, 1.f), "%d other linked group(s) in this scene will be rebuilt from it.", Others);
	if (!Group)
		ImGui::TextColored(ImVec4(1.f, 0.3f, 0.3f, 1.f), "Select one group.");

	ImGui::Separator();
	ImGui::BeginDisabled(!Valid || !Group);
	if (ImGui::Button(Exists ? "Replace" : "Save", { GUIManager->ScaleByDpi(120.f), 0.f }))
	{
		ParentTools->SaveSelectedAsTemplate(true, Ref.c_str());
		Tools->UpdateProperties(true);
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Cancel", { GUIManager->ScaleByDpi(120.f), 0.f }))
		ImGui::CloseCurrentPopup();
	ImGui::EndPopup();
}

void UIGroupTool::OnDrawUI()
{
	if (m_ChooseGroup)
	{
		xr_string in;
		bool resutl;
		if (UIChooseForm::GetResult(resutl,in))
		{
			if (resutl)
			{
				m_Current = in;
				ParentTools->SetCurrentObject(m_Current.c_str());
			}
			m_ChooseGroup = false;
		}
		UIChooseForm::Update();
	}
}

void UIGroupTool::MultiSelByRefObject(bool clear_prev)
{
	ObjectList 	objlist;
	LPU32Vec 	sellist;
	if (Scene->GetQueryObjects(objlist, OBJCLASS_GROUP, 1, 1, -1)) {
		for (ObjectIt it = objlist.begin(); it != objlist.end(); it++) {
			const char* N = ((CGroupObject*)*it)->RefName();
			ObjectIt _F = Scene->FirstObj(OBJCLASS_GROUP);
			ObjectIt _E = Scene->LastObj(OBJCLASS_GROUP);
			for (; _F != _E; _F++) {
				CGroupObject* _O = (CGroupObject*)(*_F);
				if ((*_F)->Visible() && _O->RefCompare(N)) {
					if (clear_prev) {
						_O->Select(false);
						sellist.push_back((u32*)_O);
					}
					else {
						if (!_O->Selected())
							sellist.push_back((u32*)_O);
					}
				}
			}
		}
		std::sort(sellist.begin(), sellist.end());
		sellist.erase(std::unique(sellist.begin(), sellist.end()), sellist.end());
		std::shuffle(sellist.begin(), sellist.end(), std::mt19937{std::random_device{}()});
		int max_k = iFloor(float(sellist.size()) / 100.f * float(m_selPercent) + 0.5f);
		int k = 0;
		for (auto o_it = sellist.begin(); k < max_k; o_it++, k++) {
			CGroupObject* _O = (CGroupObject*)(*o_it);
			_O->Select(true);
		}
	}
}

void UIGroupTool::SelByRefObject(bool flag)
{
	ObjectList objlist;
	
	if (m_Current.empty()) {
		const char* N = m_Current.c_str();
		ObjectIt _F = Scene->FirstObj(OBJCLASS_GROUP);
		ObjectIt _E = Scene->LastObj(OBJCLASS_GROUP);
		for (; _F != _E; _F++) {
			if ((*_F)->Visible()) {
				CGroupObject* _O = (CGroupObject*)(*_F);
				if (_O->RefCompare(N)) _O->Select(flag);
			}
		}
	}
}
