#include "stdafx.h"
#include "../../Editor/Tools/Puddles/EScenePuddlesTools.h"

// The lists show rate first, as the base channel; the mask keeps its channels in colour order.
static const u32 ChannelByRow[3] = { 1, 0, 2 };         // rate, reflectivity, muddiness
static const int RowByChannel[3] = { 1, 0, 2 };
static const u32 ShowByRow[4] = { CWetMask::shRate, CWetMask::shReflectivity, CWetMask::shMuddiness, CWetMask::shResult };
static int RowByShow(u32 Show)
{
	for (int i = 0; i < 4; i++)
		if (ShowByRow[i] == Show)
			return i;
	return 3;
}

void UIPuddlesTool::Draw()
{
	if (XRay::ImGui::BeginDarkChild("ObjectToolsBorder", { 0, 0 }, ImGuiChildFlags_AutoResizeY))
	{
		ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 0.f);
		ImGui::SetNextItemOpen(true, ImGuiCond_FirstUseEver);
		if (XRay::ImGui::BeginExpand("Wet mask"))
		{
			CWetMask& Mask = ParentTools->m_WetMask;
			if (!Mask.HasMask())
			{
				ImGui::TextWrapped("The scene has no wet mask. Create one in Scene > World Properties, under Puddles > Wet mask.");
			}
			else
			{
				bool PreviewChanged = false;

				// the brush
				if (ImGui::Checkbox("Paint wet mask", &ParentTools->m_PaintMode) && ParentTools->m_PaintMode)
				{
					// painting something that is not shown would look like a brush that does nothing
					Mask.m_Flags.set(CWetMask::flDraw, true);
					Mask.m_Show = ParentTools->m_BrushChannel;
					PreviewChanged = true;
				}
				int Channel = RowByChannel[ParentTools->m_BrushChannel < 3 ? ParentTools->m_BrushChannel : 1];
				if (ImGui::Combo("Channel", &Channel, "Rate\0Reflectivity\0Muddiness\0"))
				{
					ParentTools->m_BrushChannel = ChannelByRow[Channel];
					Mask.m_Show = ParentTools->m_BrushChannel;
					PreviewChanged = true;
				}
				ImGui::SliderFloat("Radius (m)", &ParentTools->m_BrushRadius, 0.25f, 30.f, "%.2f");
				ImGui::SliderFloat("Hardness", &ParentTools->m_BrushHardness, 0.f, 1.f, "%.2f");
				ImGui::SliderFloat("Value", &ParentTools->m_BrushValue, 0.f, 1.f, "%.2f");
				ImGui::TextDisabled("Select action: drag paints, Ctrl+drag erases.");
				ImGui::TextWrapped("Rate is the base: reflectivity and muddiness show only where rate is painted.");

				XRay::ImGui::Separator();

				// the preview (the same settings as in World Properties)
				int Show = RowByShow(Mask.m_Show);
				if (ImGui::Combo("Show", &Show, "Rate\0Reflectivity\0Muddiness\0Result\0"))
				{
					Mask.m_Show = ShowByRow[Show];
					PreviewChanged = true;
				}
				if (ImGui::SliderFloat("Preview wetness", &Mask.m_PreviewWetness, 0.f, 1.f, "%.2f"))
					PreviewChanged = true;
				ImGui::TextWrapped("Result shows where the ground gets wet. In the game the border is softer: damp ground first, standing water further in.");
				bool Draw = !!Mask.m_Flags.is(CWetMask::flDraw);
				if (ImGui::Checkbox("Draw", &Draw))
				{
					Mask.m_Flags.set(CWetMask::flDraw, Draw);
					if (!Draw)
						ParentTools->m_PaintMode = false; // a brush whose strokes are not shown
					PreviewChanged = true;
				}
				ImGui::SameLine();
				bool Blended = !!Mask.m_Flags.is(CWetMask::flBlended);
				if (ImGui::Checkbox("Blended", &Blended))
				{
					Mask.m_Flags.set(CWetMask::flBlended, Blended);
					PreviewChanged = true;
				}

				if (PreviewChanged)
				{
					Mask.InvalidatePreview();
					UI->RedrawScene();
				}
			}
			XRay::ImGui::EndExpand();
		}
		ImGui::PopStyleVar(); // IndentSpacing

		XRay::ImGui::EndDarkChild();
	}
}
