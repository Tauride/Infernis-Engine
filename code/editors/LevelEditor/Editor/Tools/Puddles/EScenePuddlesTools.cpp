#include "stdafx.h"
#include "EScenePuddlesTools.h"

EScenePuddlesTool::EScenePuddlesTool() :
	ESceneCustomOTool(OBJCLASS_PUDDLES)
{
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
	{"Reflectivity",	CWetMask::shReflectivity},
	{"Rate",			CWetMask::shRate},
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
	ButtonValue* B = PHelper().CreateButton(items, PrepareKey(pref, "Wet mask\\Mask"), "Create,Import,Remove,Refresh", 0);
	B->OnBtnClickEvent.bind(this, &EScenePuddlesTool::OnWetMaskButtonClick);
	PHelper().CreateFloat(items, PrepareKey(pref, "Wet mask\\Pixel size for Create (m)"), &m_WetMask.m_PixelSize, 0.05f, 4.f, 0.05f, 2);
	if (m_WetMask.HasMask())
	{
		string256 size;
		const Fbox& box = m_WetMask.Box();
		sprintf(size, "%u x %u pixels over %.0f x %.0f m", m_WetMask.Width(), m_WetMask.Height(), box.max.x - box.min.x, box.max.z - box.min.z);
		PHelper().CreateCaption(items, PrepareKey(pref, "Wet mask\\Size"), size);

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