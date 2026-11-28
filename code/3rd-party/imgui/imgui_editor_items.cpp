// Infernis (not part of Dear ImGui): see imgui_editor_items.h.
#include "imgui_editor_items.h"
#include "imgui_internal.h"

#include <map>
#include <string>

#ifndef IMGUI_ENABLE_TEST_ENGINE
#error imgui_editor_items.cpp is built with IMGUI_ENABLE_TEST_ENGINE (the editors' ImGui DLL)
#endif

namespace
{
struct EditorItem
{
	std::string Window;
	std::string Label;
	ImRect Rect;
	int Frame = -1;
};

// (window, label) -> the item as last drawn
std::map<std::pair<std::string, std::string>, EditorItem> Items;

void Record(ImGuiContext* ctx, const char* label)
{
	if (!label || !label[0] || !ctx->CurrentWindow)
		return;
	EditorItem& Item = Items[{ ctx->CurrentWindow->Name, label }];
	Item.Window = ctx->CurrentWindow->Name;
	Item.Label = label;
	Item.Rect = ctx->LastItemData.Rect;
	Item.Frame = ctx->FrameCount;
}

bool LabelMatches(const std::string& Have, const char* Want)
{
	if (Have == Want)
		return true;
	// the visible part: "Refresh" for "Refresh##2"
	const size_t Hash = Have.find("##");
	return Hash != std::string::npos && Hash != 0 && Have.compare(0, Hash, Want) == 0 && strlen(Want) == Hash;
}
} // namespace

void ImGuiTestEngineHook_ItemAdd(ImGuiContext*, ImGuiID, const ImRect&, const ImGuiLastItemData*) {}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext* ctx, ImGuiID, const char* label, ImGuiItemStatusFlags)
{
	Record(ctx, label);
}

void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}

const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID)
{
	return nullptr;
}

void ImGuiEditorItems_Enable(bool enable)
{
	if (ImGuiContext* ctx = ImGui::GetCurrentContext())
		ctx->TestEngineHookItems = enable;
	if (!enable)
		Items.clear();
}

bool ImGuiEditorItems_Find(const char* window, const char* label, float rect[4])
{
	ImGuiContext* ctx = ImGui::GetCurrentContext();
	if (!ctx || !label)
		return false;
	const size_t WindowLength = window ? strlen(window) : 0;
	const EditorItem* Found = nullptr;
	for (const auto& [Key, Item] : Items)
	{
		if (Item.Frame < ctx->FrameCount - 1) // not drawn any more
			continue;
		if (WindowLength && Item.Window.compare(0, WindowLength, window) != 0)
			continue;
		if (!LabelMatches(Item.Label, label))
			continue;
		if (!Found || Item.Frame > Found->Frame)
			Found = &Item;
	}
	if (!Found)
		return false;
	rect[0] = Found->Rect.Min.x;
	rect[1] = Found->Rect.Min.y;
	rect[2] = Found->Rect.Max.x;
	rect[3] = Found->Rect.Max.y;
	return true;
}

void ImGuiEditorItems_Mark(const char* label)
{
	ImGuiContext* ctx = ImGui::GetCurrentContext();
	if (ctx && ctx->TestEngineHookItems)
		Record(ctx, label);
}
