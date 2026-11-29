#include "stdafx.h"
#include "../../Editor/Tools/Puddles/EScenePuddlesTools.h"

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
				int Channel = int(ParentTools->m_BrushChannel);
				if (ImGui::Combo("Channel", &Channel, "Reflectivity\0Rate\0Muddiness\0"))
				{
					ParentTools->m_BrushChannel = u32(Channel);
					Mask.m_Show = u32(Channel);
					PreviewChanged = true;
				}
				ImGui::SliderFloat("Radius (m)", &ParentTools->m_BrushRadius, 0.25f, 30.f, "%.2f");
				ImGui::SliderFloat("Hardness", &ParentTools->m_BrushHardness, 0.f, 1.f, "%.2f");
				ImGui::SliderFloat("Value", &ParentTools->m_BrushValue, 0.f, 1.f, "%.2f");
				ImGui::TextDisabled("Select action: drag paints, Ctrl+drag erases.");

				XRay::ImGui::Separator();

				// the preview (the same settings as in World Properties)
				int Show = int(Mask.m_Show);
				if (ImGui::Combo("Show", &Show, "Reflectivity\0Rate\0Muddiness\0Result\0"))
				{
					Mask.m_Show = u32(Show);
					PreviewChanged = true;
				}
				if (ImGui::SliderFloat("Preview wetness", &Mask.m_PreviewWetness, 0.f, 1.f, "%.2f"))
					PreviewChanged = true;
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
