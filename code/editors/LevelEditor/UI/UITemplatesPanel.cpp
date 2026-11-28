#include "stdafx.h"
#include "UITemplatesPanel.h"
#include "imgui_editor_items.h"

namespace
{
struct TemplateItem
{
	xr_string Ref;		// under $groups$, no extension: what a group's reference holds
	xr_string Category; // the folder ("" for the groups folder itself)
	xr_string Name;		// the file's name, no extension
	xr_string File;		// the full path of the .group file (the drag payload)
	ref_texture Thumbnail;
	bool ThumbnailTried = false;
};

bool Open = false;
bool NeedRescan = true;
xr_vector<TemplateItem> Items;
xr_vector<xr_string> CategoryList;
xr_string CurrentCategory; // "" with AllCategories: every category
bool AllCategories = true;
xr_string SelectedRef;
string64 Filter = "";

// What the viewport's drop target reads (UIRenderForm: a file name, by the "TEST" payload the content browser sends)
struct DragDropData
{
	xr_string FileName;
} DragData;

void Rescan()
{
	Items.clear();
	CategoryList.clear();

	string_path Root;
	FS.update_path(Root, _groups_, "");
	FS.rescan_path(Root, true);
	FS_FileSet Files;
	FS.file_list(Files, Root, FS_ListFiles, "*.group");
	for (const FS_File& File : Files)
	{
		xr_string Relative = File.name.c_str();
		if (Relative.size() <= 6)
			continue;
		TemplateItem Item;
		Item.Ref = Relative.substr(0, Relative.size() - 6); // ".group"
		const size_t Slash = Item.Ref.find_last_of("\\/");
		Item.Category = Slash == xr_string::npos ? "" : Item.Ref.substr(0, Slash);
		Item.Name = Slash == xr_string::npos ? Item.Ref : Item.Ref.substr(Slash + 1);
		Item.File = xr_string(Root) + Relative;
		if (std::find(CategoryList.begin(), CategoryList.end(), Item.Category) == CategoryList.end())
			CategoryList.push_back(Item.Category);
		Items.push_back(Item);
	}
	std::sort(CategoryList.begin(), CategoryList.end());
	std::sort(Items.begin(), Items.end(), [](const TemplateItem& A, const TemplateItem& B) { return A.Ref < B.Ref; });
	if (!AllCategories && std::find(CategoryList.begin(), CategoryList.end(), CurrentCategory) == CategoryList.end())
		AllCategories = true;
}

// The template's .thm as a texture (as the content browser makes its group tiles); none when it has no thumbnail.
void LoadThumbnail(TemplateItem& Item)
{
	Item.ThumbnailTried = true;
	EGroupThumbnail Thm((Item.Ref + ".group").c_str());
	IRHISurface* Surface = nullptr;
	Thm.Update(Surface);
	if (!Surface)
		return;
	CTexture* Texture = new CTexture();
	Texture->surface_set(Surface->GetD3D());
	Surface->Release();
	if (Texture->get_surface_noref())
		Item.Thumbnail = Texture;
	else
		xr_delete(Texture);
}

const char* CategoryLabel(const xr_string& Category)
{
	return Category.empty() ? "(groups folder)" : Category.c_str();
}
} // namespace

void UITemplatesPanel::Show()
{
	Open = true;
	NeedRescan = true;
}

void UITemplatesPanel::Close()
{
	Open = false;
}

bool UITemplatesPanel::IsOpen()
{
	return Open;
}

void UITemplatesPanel::Invalidate()
{
	NeedRescan = true;
}

const xr_vector<xr_string>& UITemplatesPanel::Categories()
{
	// (not while the window is open: a rescan frees the thumbnails its tiles may have drawn this frame, so it is
	// left to the window's own Draw)
	if (NeedRescan && !Open)
	{
		Rescan();
		NeedRescan = false;
	}
	return CategoryList;
}

void UITemplatesPanel::Destroy()
{
	Open = false;
	Items.clear();
}

void UITemplatesPanel::Draw()
{
	if (!Open)
		return;
	// (here, before this frame draws a tile: the thumbnails a rescan frees are in no draw list yet)
	if (NeedRescan)
	{
		Rescan();
		NeedRescan = false;
	}

	ImGui::SetNextWindowSize({ GUIManager->ScaleByDpi(420.f), GUIManager->ScaleByDpi(480.f) }, ImGuiCond_FirstUseEver);
	if (ImGui::Begin("Templates", &Open))
	{
		if (ImGui::Button("Refresh"))
			NeedRescan = true;
		ImGui::SameLine();
		ImGui::SetNextItemWidth(GUIManager->ScaleByDpi(170.f));
		if (ImGui::BeginCombo("##category", AllCategories ? "All categories" : CategoryLabel(CurrentCategory)))
		{
			if (ImGui::Selectable("All categories", AllCategories))
				AllCategories = true;
			for (const xr_string& Category : CategoryList)
			{
				if (ImGui::Selectable(CategoryLabel(Category), !AllCategories && Category == CurrentCategory))
				{
					AllCategories = false;
					CurrentCategory = Category;
				}
			}
			ImGui::EndCombo();
		}
		ImGui::SameLine();
		ImGui::SetNextItemWidth(-0.01f);
		ImGui::InputTextWithHint("##filter", "Search...", Filter, sizeof(Filter));

		ImGui::Separator();
		if (Items.empty())
			ImGui::TextWrapped("No templates yet. Select a group in the Group tool and use Template > Save As New.");

		const float TileSize = GUIManager->ScaleByDpi(96.f);
		const float TileWidth = TileSize + ImGui::GetStyle().FramePadding.x * 2.f;
		const float Spacing = ImGui::GetStyle().ItemSpacing.x + GUIManager->ScaleByDpi(4.f);
		if (ImGui::BeginChild("##tiles"))
		{
			const float Right = ImGui::GetWindowPos().x + ImGui::GetContentRegionMax().x;
			int Shown = 0;
			xr_string Wanted = Filter; // (templates are kept in lower case)
			for (char& c : Wanted)
				c = char(tolower((unsigned char)c));
			for (TemplateItem& Item : Items)
			{
				if (!AllCategories && Item.Category != CurrentCategory)
					continue;
				if (!Wanted.empty() && Item.Ref.find(Wanted) == xr_string::npos)
					continue;
				if (!Item.ThumbnailTried)
					LoadThumbnail(Item);

				if (Shown++)
				{
					// next tile on the same line while it fits
					const float NextRight = ImGui::GetItemRectMax().x + Spacing + TileWidth;
					if (NextRight < Right)
						ImGui::SameLine(0.f, Spacing);
				}

				ImGui::PushID(Item.Ref.c_str());
				ImGui::BeginGroup();
				const bool Selected = Item.Ref == SelectedRef;
				if (Selected)
					ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
				bool Clicked = false;
				if (Item.Thumbnail && Item.Thumbnail->get_surface_noref())
					Clicked = ImGui::ImageButton("##tile", Item.Thumbnail->get_surface_noref(), { TileSize, TileSize });
				else
					Clicked = ImGui::Button("no\nthumbnail", { TileWidth, TileSize + ImGui::GetStyle().FramePadding.y * 2.f });
				if (Selected)
					ImGui::PopStyleColor();
				ImGuiEditorItems_Mark((xr_string("tile:") + Item.Ref).c_str()); // for scripted input (-input)

				if (ImGui::BeginDragDropSource())
				{
					DragData.FileName = Item.File;
					ImGui::SetDragDropPayload("TEST", &DragData, sizeof(DragData));
					ImGui::TextUnformatted(Item.Ref.c_str());
					ImGui::EndDragDropSource();
				}
				else if (ImGui::IsItemHovered())
					ImGui::SetTooltip("%s\nDrag into the viewport to place it. Click to make it the Group tool's current object.",
									  Item.Ref.c_str());

				ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + TileWidth);
				ImGui::TextWrapped("%s", Item.Name.c_str());
				ImGui::PopTextWrapPos();
				ImGui::EndGroup();
				ImGui::PopID();

				if (Clicked)
				{
					SelectedRef = Item.Ref;
					if (ESceneGroupTool* GroupTool = smart_cast<ESceneGroupTool*>(Scene->GetTool(OBJCLASS_GROUP)))
						GroupTool->SetCurrentObject(Item.Ref.c_str());
					Msg("Template '%s' is the Group tool's current object.", Item.Ref.c_str());
				}
			}
			if (!Shown && !Items.empty())
				ImGui::TextDisabled("Nothing matches.");
		}
		ImGui::EndChild();
	}
	ImGui::End();
}
