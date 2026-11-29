#include "stdafx.h"
#include "EScenePuddlesTools.h"

// Infernis: the Select action of the Puddles tool. With "Paint wet mask" on it is the mask's brush: a drag is one
// stroke, Ctrl paints towards zero. Otherwise it selects, as before.
class TUI_ControlPuddlePaint : public TUI_CustomControl
{
	bool	m_Painting = false;
	bool	m_HasLast = false;
	Fvector	m_Last;

	EScenePuddlesTool* Tool() {return (EScenePuddlesTool*)parent_tool;}

	void Stamp(TShiftState Shift)
	{
		EScenePuddlesTool* T = Tool();
		Fvector Point;
		if (!T->m_WetMask.PickGround(UI->m_CurrentRStart, UI->m_CurrentRDir, Point))
			return;
		const float Value = (Shift & ssCtrl) ? 0.f : T->m_BrushValue;
		// a fast drag leaves the points far apart: the gap is filled, a third of the radius between dabs
		if (m_HasLast)
		{
			const float Step = std::max(T->m_BrushRadius / 3.f, 0.05f);
			const int Count = std::min(iFloor(m_Last.distance_to(Point) / Step), 256);
			for (int i = 1; i < Count; i++)
			{
				Fvector Between;
				Between.lerp(m_Last, Point, float(i) / float(Count));
				T->m_WetMask.StrokeStamp(Between, T->m_BrushRadius, T->m_BrushHardness, Value);
			}
		}
		T->m_WetMask.StrokeStamp(Point, T->m_BrushRadius, T->m_BrushHardness, Value);
		m_Last = Point;
		m_HasLast = true;
		UI->RedrawScene();
	}

public:
	TUI_ControlPuddlePaint(int st, int act, ESceneToolBase* parent) : TUI_CustomControl(st, act, parent) {}

	virtual bool Start(TShiftState Shift)
	{
		if (!Tool()->PaintActive())
			return TUI_CustomControl::Start(Shift);
		m_Painting = true;
		m_HasLast = false;
		Tool()->m_WetMask.StrokeBegin(Tool()->m_BrushChannel);
		Stamp(Shift);
		return true;
	}
	virtual void Move(TShiftState Shift)
	{
		if (m_Painting)
			Stamp(Shift);
		else
			TUI_CustomControl::Move(Shift);
	}
	virtual bool End(TShiftState Shift)
	{
		if (!m_Painting)
			return TUI_CustomControl::End(Shift);
		m_Painting = false;
		if (Tool()->m_WetMask.StrokeEnd())
			Scene->UndoSave(); // the step's stream carries the mask's stroke number (CWetMask::SyncStrokes)
		return true;
	}
};

EScenePuddlesTool::EScenePuddlesTool() :
	ESceneCustomOTool(OBJCLASS_PUDDLES)
{
	m_PaintMode = false;
	m_BrushChannel = 1; // rate, the base channel: nothing else shows before it is painted
	m_BrushRadius = 2.f;
	m_BrushHardness = 0.5f;
	m_BrushValue = 1.f;
	Clear();
}

EScenePuddlesTool::~EScenePuddlesTool()
{
}

void EScenePuddlesTool::Clear(bool bSpecific)
{
	inherited::Clear(bSpecific);

	lcontrol_last_idx	= 0;
	lcontrols.clear		();

	// the pixels are set aside, not freed: an undo step takes them back (CWetMask::Unload)
	m_WetMask.Unload	();
}

void EScenePuddlesTool::BeforeRender()
{
	
}

void EScenePuddlesTool::AfterRender()
{
}

void EScenePuddlesTool::OnRender(int priority, bool strictB2F)
{
	for (ObjectIt it=m_Objects.begin(); it!=m_Objects.end(); it++)
    	(*it)->Render(priority,strictB2F);

	// the wet mask preview, where the details tool draws its base texture
	if (1==priority && strictB2F)
		m_WetMask.RenderPreview();

	// the brush under the pointer: its radius, and inside it the part painted at full strength
	if (1==priority && !strictB2F && PaintActive() && LTools->CurrentClassID()==OBJCLASS_PUDDLES)
	{
		Fvector Start, Direction, Point;
		const Ivector2 Pointer = UI->GetRenderMousePosition();
		// not while the pointer is over a panel, and not while the camera is being moved
		const bool InView = Pointer.x >= 0 && Pointer.y >= 0 && Pointer.x < int(EDevice->dwWidth) && Pointer.y < int(EDevice->dwHeight)
			&& !UI->CurrentView().m_Camera.IsMoving();
		if (InView)
			UI->CurrentView().m_Camera.MouseRayFromPoint(Start, Direction, Pointer);
		if (InView && m_WetMask.PickGround(Start, Direction, Point))
		{
			RCache.set_xform_world	(Fidentity);
			EDevice->SetShader		(EDevice->m_WireShader);
			const int Segments = 48;
			const float Radii[2] = {m_BrushRadius, m_BrushRadius * m_BrushHardness};
			const u32 Colors[2] = {0xffffffff, 0xff80c0ff};
			for (int c = 0; c < 2; c++)
			{
				if (Radii[c] < 0.05f)
					continue;
				Fvector Previous;
				for (int i = 0; i <= Segments; i++)
				{
					const float Angle = PI_MUL_2 * float(i) / float(Segments);
					Fvector Next;
					Next.set(Point.x + Radii[c] * std::cos(Angle), Point.y + 0.1f, Point.z + Radii[c] * std::sin(Angle));
					if (i)
						DU_impl.DrawLine(Previous, Next, Colors[c]);
					Previous = Next;
				}
			}
		}
	}
}

void EScenePuddlesTool::OnFrame()
{
	inherited::OnFrame	();
	m_WetMask.OnFrame	();
}

void EScenePuddlesTool::OnDeviceCreate()
{
	inherited::OnDeviceCreate	();
	m_WetMask.OnDeviceCreate	();
}

void EScenePuddlesTool::OnDeviceDestroy()
{
	inherited::OnDeviceDestroy	();
	m_WetMask.OnDeviceDestroy	();
}

void EScenePuddlesTool::OnObjectRemove(CCustomObject* O, bool bDeleting)
{
	inherited::OnObjectRemove	(O, bDeleting);
	m_WetMask.OnObjectRemove	(O);
}

static const u32 CHUNK_WET_MASK = 0x1101;

bool EScenePuddlesTool::LoadStream(IReader& F)
{
	if (!inherited::LoadStream(F))
		return false;
	if (IReader* chunk = F.open_chunk(CHUNK_WET_MASK))
	{
		m_WetMask.LoadStream(*chunk);
		chunk->close	();
	}
	return true;
}

void EScenePuddlesTool::SaveStream(IWriter& F)
{
	inherited::SaveStream	(F);
	F.open_chunk			(CHUNK_WET_MASK);
	m_WetMask.SaveStream	(F);
	F.close_chunk			();
}

bool EScenePuddlesTool::LoadLTX(CInifile& ini)
{
	if (!inherited::LoadLTX(ini))
		return false;
	m_WetMask.LoadLTX	(ini);
	return true;
}

void EScenePuddlesTool::SaveLTX(CInifile& ini, int id)
{
	inherited::SaveLTX	(ini, id);
	m_WetMask.SaveLTX	(ini);
}

void EScenePuddlesTool::OnWetMaskButtonClick(ButtonValue* sender, bool& bDataModified, bool& bSafe)
{
	bDataModified = false;
	switch (sender->btn_num)
	{
	case 0:
		if (m_WetMask.HasMask() && ELog.DlgMsg(mtConfirmation, mbYes | mbNo, "Replace the wet mask with an empty one?") != mrYes)
			break;
		bDataModified = m_WetMask.Create(m_WetMask.m_PixelSize);
		break;
	case 1:
	{
		xr_string fn;
		if (EFS.GetOpenName(_import_, fn))
			bDataModified = m_WetMask.Import(fn.c_str());
	}
	break;
	case 2:
		if (m_WetMask.HasMask() && ELog.DlgMsg(mtConfirmation, mbYes | mbNo, "Remove the wet mask from the scene?") == mrYes)
		{
			m_WetMask.Remove();
			bDataModified = true;
		}
		break;
	case 3:
		// the terrain was moved or edited: build the preview again
		m_WetMask.Refresh	();
		UI->RedrawScene		();
		break;
	case 4:
		// what a build does before it writes level.wetmask: painted ground too steep for the game turns red
		if (m_WetMask.HasMask())
		{
			const u32 Dry = m_WetMask.BakeHeights();
			ELog.DlgMsg		(mtInformation, Dry ? "Wet mask: %u painted cell(s) stay dry in the game: too steep, or with no ground under them. They are marked red until the mask is painted on again." : "Wet mask: all painted ground is flat enough and has ground under it.", Dry);
			UI->RedrawScene	();
		}
		break;
	}
	if (bDataModified)
	{
		Scene->UndoSave	();
		ExecCommand		(COMMAND_UPDATE_PROPERTIES);
		UI->RedrawScene	();
	}
}

void EScenePuddlesTool::OnWetMaskPreviewChange(PropValue* sender)
{
	m_WetMask.InvalidatePreview();
	UI->RedrawScene	();
}

static xr_token wet_mask_show_token[] = {
	{"Rate",			CWetMask::shRate},
	{"Reflectivity",	CWetMask::shReflectivity},
	{"Muddiness",		CWetMask::shMuddiness},
	{"Result",			CWetMask::shResult},
	{0,					0}
};

void EScenePuddlesTool::OnControlAppendClick(ButtonValue* sender, bool& bDataModified, bool& bSafe)
{
	ExecCommand(COMMAND_UPDATE_PROPERTIES);
	bDataModified = true;
}

void EScenePuddlesTool::OnControlRenameRemoveClick(ButtonValue* V, bool& bDataModified, bool& bSafe)
{
}

void EScenePuddlesTool::FillProp(const char* pref, PropItemVec& items)
{
	inherited::FillProp(pref, items);

	// Infernis: the wet mask
	ButtonValue* B = PHelper().CreateButton(items, PrepareKey(pref, "Wet mask\\Mask"), "Create,Import,Remove,Refresh,Check slopes", 0);
	B->OnBtnClickEvent.bind(this, &EScenePuddlesTool::OnWetMaskButtonClick);
	PHelper().CreateFloat(items, PrepareKey(pref, "Wet mask\\Pixel size for Create (m)"), &m_WetMask.m_PixelSize, 0.05f, 4.f, 0.05f, 2);
	if (m_WetMask.HasMask())
	{
		string256 size;
		const Fbox& box = m_WetMask.Box();
		sprintf(size, "%u x %u pixels over %.0f x %.0f m", m_WetMask.Width(), m_WetMask.Height(), box.max.x - box.min.x, box.max.z - box.min.z);
		PHelper().CreateCaption(items, PrepareKey(pref, "Wet mask\\Size"), size);
		PHelper().CreateCaption(items, PrepareKey(pref, "Wet mask\\Objects"), m_WetMask.ObjectsText().c_str());

		PropValue* P;
		P = PHelper().CreateColor(items, PrepareKey(pref, "Wet mask\\Mud colour"), &m_WetMask.m_MudColor);
		P->OnChangeEvent.bind(this, &EScenePuddlesTool::OnWetMaskPreviewChange);
		P = PHelper().CreateFlag32(items, PrepareKey(pref, "Wet mask\\Draw"), &m_WetMask.m_Flags, CWetMask::flDraw);
		P->OnChangeEvent.bind(this, &EScenePuddlesTool::OnWetMaskPreviewChange);
		P = PHelper().CreateFlag32(items, PrepareKey(pref, "Wet mask\\Blended"), &m_WetMask.m_Flags, CWetMask::flBlended);
		P->OnChangeEvent.bind(this, &EScenePuddlesTool::OnWetMaskPreviewChange);
		P = PHelper().CreateToken32(items, PrepareKey(pref, "Wet mask\\Show"), &m_WetMask.m_Show, wet_mask_show_token);
		P->OnChangeEvent.bind(this, &EScenePuddlesTool::OnWetMaskPreviewChange);
		P = PHelper().CreateFloat(items, PrepareKey(pref, "Wet mask\\Preview wetness"), &m_WetMask.m_PreviewWetness, 0.f, 1.f, 0.05f, 2);
		P->OnChangeEvent.bind(this, &EScenePuddlesTool::OnWetMaskPreviewChange);
	}
}

bool EScenePuddlesTool::Validate(bool full_test)
{
	return true;
}

void EScenePuddlesTool::CreateControls()
{
	inherited::CreateDefaultControls(estDefault);
	// Infernis: the Select action doubles as the wet mask's brush; the panel has its settings
	AddControl(new TUI_ControlPuddlePaint(estDefault, etaSelect, this));
	pForm = new UIPuddlesTool();
	((UIPuddlesTool*)pForm)->ParentTools = this;
}
 
void EScenePuddlesTool::RemoveControls()
{
	inherited::RemoveControls();
}


CCustomObject* EScenePuddlesTool::CreateObject(LPVOID data, const char* name)
{
	CCustomObject* O = new CPuddle(data, name);
	O->FParentTools = this;
	return O;
}

void EScenePuddlesTool::OnDrawUI()
{
	xr_string result;
	bool ok = false;
	if (UITextForm::GetResult(ok,result))
	{
		if (ok)
		{
		}
	}

	UITextForm::Update();
}