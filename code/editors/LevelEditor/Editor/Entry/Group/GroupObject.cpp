#include "stdafx.h"


#include "GroupObject.h"
#include "../../Scene/scene.h"
#include "../../Tools/Base/ESceneCustomOTools.h"
#include "xrECore/Editor/ui_main.h"
#include "../../UI_LevelMain.h"



#define GROUPOBJ_CURRENT_VERSION		0x0012

#define GROUPOBJ_CHUNK_VERSION		  	0x0000
#define GROUPOBJ_CHUNK_OBJECT_LIST     	0x0001
#define GROUPOBJ_CHUNK_FLAGS	     	0x0003
#define GROUPOBJ_CHUNK_REFERENCE	  	0x0004
#define GROUPOBJ_CHUNK_OPEN_OBJECT_LIST	0x0005
#define GROUPOBJ_CHUNK_DETACHED			0x0006 // Infernis: u8, the template link (m_Detached); absent: linked

CGroupObject::CGroupObject(LPVOID data, const char* name):CCustomObject(data,name)
{
	Construct	(data);
}

void CGroupObject::Construct(LPVOID data)
{
	FClassID		= OBJCLASS_GROUP;
}

CGroupObject::~CGroupObject()
{
}

u32 CGroupObject::GetObjects(ObjectList& lst)
{
	lst.clear();

	for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
		lst.push_back	(it->pObject);

	return lst.size();
}

void CGroupObject::Select(int  flag)
{
	inherited::Select(flag);
	if(EPrefs->object_flags.test(epoSelectInGroup))
	{
	for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
		it->pObject->Select(flag);
	}
}

void CGroupObject::ClearInternal(ObjectsInGroup& v)
{
	for (ObjectsInGroup::iterator it=v.begin(); it!=v.end(); ++it)
	{
		it->pObject->m_pOwnerObject		= 0;
		Scene->RemoveObject				(it->pObject, false, true);
		xr_delete						(it->pObject);
	}
	v.clear();
}


void CGroupObject::OnFrame()
{
	inherited::OnFrame();
	
	for (ObjectsInGroup::iterator it = m_ObjectsInGroup.begin(); it != m_ObjectsInGroup.end(); ++it)
	{
		it->pObject->OnFrame();
	}
}

bool CGroupObject::LL_AppendObject(CCustomObject* object)
{
	if (!object->CanAttach())
	{
		ELog.Msg(mtError,"Can't attach object: '%s'",object->GetName());
		return false;
	}
	if(object->GetOwner())
	{
		if (mrNo==ELog.DlgMsg(mtConfirmation,mbYes |mbNo,"Object '%s' already in group '%s'. Change group?",object->GetName(),object->GetOwner()->GetName()))
			return false;
			
		object->OnDetach();
	}

	object->OnAttach		(this);
	object->m_CO_Flags.set	(flObjectInGroupUnique, false);
	m_ObjectsInGroup.resize	(m_ObjectsInGroup.size()+1);
	m_ObjectsInGroup.back().pObject = object;

	return true;
}

bool CGroupObject::AppendObjectLoadCB(CCustomObject* object)
{
	object->m_pOwnerObject			= this;
	object->m_CO_Flags.set			(flObjectInGroup, true);
	m_ObjectsInGroup.resize			(m_ObjectsInGroup.size()+1);
	m_ObjectsInGroup.back().pObject = object;


	string256 			buf;
	Scene->GenObjectName(object->FClassID, buf, object->GetName());
	const char* N = object->GetName();
	if (xr_strcmp(N,buf)!=0)
	{
		Msg					("Load_Append name changed from[%s] to[%s]",object->GetName(), buf);
		object->SetName(buf);
	}

	Scene->AppendObject				(object, false);
	
	return true;
}

void  CGroupObject::SetRefName(const char* nm)
{
	m_ReferenceName_ = nm;
	if(nm && strstr(nm, "light_preset"))
		save_id = 1;
	else
		save_id = 0;
}


bool CGroupObject::LoadLTX(CInifile& ini, const char* sect_name)
{
	u32 version = ini.r_u32(sect_name, "version");
	if (version<0x0011)
	{
		ELog.DlgMsg( mtError, "CGroupObject: unsupported file version. Object can't load.");
		return false;
	}
	CCustomObject::LoadLTX(ini, sect_name);

	Flags32 tmp_flags;tmp_flags.zero();
	if(version<0x0012)
		tmp_flags.assign(ini.r_u32(sect_name, "flags") );

	// objects
	if(/*IsOpened()*/ tmp_flags.test((1<<0)))
	{    //old opened group save format
		ELog.DlgMsg( mtError, "old opened group save format");
		return false;
/*      
		u32 cnt 	= ini.r_u32			(sect_name, "objects_in_group_count");
		shared_str 		tmp;
		string128		buff;

		for (u32 k=0; k<cnt; ++k)
		{
			m_ObjectsInGroup.resize				(m_ObjectsInGroup.size()+1);
			sprintf								(buff,"objects_in_group_%d",k);
			m_ObjectsInGroup.back().ObjectName	= ini.r_string(sect_name, buff);
		}
*/        
	}else
	{
		Scene->ReadObjectsLTX			(ini, sect_name, "ingroup", EScene::TAppendObject(this, &CGroupObject::AppendObjectLoadCB), 0);
	}
	VERIFY(m_ObjectsInGroup.size());

	SetRefName(ini.r_string	(sect_name, "ref_name")) ;
	m_Detached = ini.line_exist(sect_name, "detached") && ini.r_bool(sect_name, "detached");
	if (!m_ReferenceName_.size())
		ELog.Msg			(mtError,"ERROR: group '%s' - has empty reference. Corrupted file?", GetName());
	

	if(version<0x0012)
	{
		for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
			if(it->pObject)
			{
				it->pObject->m_CO_Flags.set(flObjectInGroup, true);
				it->pObject->m_CO_Flags.set(flObjectInGroupUnique, true);
			}
	}

	return 			true;
}

void CGroupObject::SaveLTX(CInifile& ini, const char* sect_name)
{
	CCustomObject::SaveLTX(ini, sect_name);

	ini.w_u32			(sect_name, "version", GROUPOBJ_CURRENT_VERSION);

	ObjectList		grp_lst;
	GetObjects		(grp_lst);
	ObjectList::iterator it;
	for(it=grp_lst.begin(); it!=grp_lst.end(); ++it)
		(*it)->m_CO_Flags.set(CCustomObject::flObjectInGroup, false);
		
	Scene->SaveObjectsLTX(grp_lst, sect_name, "ingroup", ini);

	for(it=grp_lst.begin(); it!=grp_lst.end(); ++it)
		(*it)->m_CO_Flags.set(CCustomObject::flObjectInGroup, true);

	ini.w_string		(sect_name, "ref_name", m_ReferenceName_.c_str());
	if (m_Detached) // (only when set: scenes without detached groups stay as other editors write them)
		ini.w_bool		(sect_name, "detached", true);
}

bool CGroupObject::LoadStream(IReader& F)
{
	u16 version=0;

	R_ASSERT(F.r_chunk(GROUPOBJ_CHUNK_VERSION,&version));
	if (version<0x0011)
	{
		ELog.DlgMsg( mtError, "CGroupObject: unsupported file version. Object can't load.");
		return false;
	}
	CCustomObject::LoadStream(F);

	Flags32 tmp_flags; tmp_flags.zero();
	if(version<0x0012)
		F.r_chunk(GROUPOBJ_CHUNK_FLAGS,&tmp_flags);

	// objects
	if (tmp_flags.test(1<<0))
	{
		// Infernis: the names are the members' object names (GSC's SDK), not group files (IX-Ray read them as
		// references to .group files, which an SoC scene does not have). Attached after loading.
		R_ASSERT(F.find_chunk(GROUPOBJ_CHUNK_OPEN_OBJECT_LIST));
		u32 cnt = F.r_u32();
		xr_string 	tmp;
		for (u32 k = 0; k < cnt; k++)
		{
			F.r_stringZ(tmp);
			m_OpenMemberNames.push_back(tmp.c_str());
		}
	}
	else
	{
		Scene->ReadObjectsStream(F,GROUPOBJ_CHUNK_OBJECT_LIST, EScene::TAppendObject(this, &CGroupObject::AppendObjectLoadCB),0);
	}
	VERIFY(m_ObjectsInGroup.size() || m_OpenMemberNames.size());

	if (F.find_chunk(GROUPOBJ_CHUNK_REFERENCE))	
	{
		shared_str rn;
		F.r_stringZ	(rn);
		SetRefName(rn.c_str());
	 }
	m_Detached = F.find_chunk(GROUPOBJ_CHUNK_DETACHED) && F.r_u8();

	if(version<0x0012)
	{
		for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
			if(it->pObject)
			{
				it->pObject->m_CO_Flags.set(flObjectInGroup, true);
				it->pObject->m_CO_Flags.set(flObjectInGroupUnique, true);
			}
	}

	return 			true;
}

// Infernis: attaches the members an open group named (see LoadStream). Members that the scene no longer has (an
// SoC scene's spawn is replaced by a decompiled one, whose objects may be named otherwise) are left out. Returns the
// number attached.
u32 CGroupObject::ResolveOpenMembers()
{
	u32 attached = 0, missing = 0;
	for (const shared_str& name : m_OpenMemberNames)
	{
		CCustomObject* object = Scene->FindObjectByName(name.c_str(), (CCustomObject*)0);
		if (object && object != this && !object->GetOwner() && object->CanAttach() && LL_AppendObject(object))
			++attached;
		else
			++missing;
	}
	if (missing)
		Msg("~ Group '%s': %u of %u members not in the scene", GetName(), missing, u32(m_OpenMemberNames.size()));
	m_OpenMemberNames.clear();
	return attached;
}

void CGroupObject::SaveStream(IWriter& F)
{
	CCustomObject::SaveStream(F);

	F.open_chunk	(GROUPOBJ_CHUNK_VERSION);
	F.w_u16			(GROUPOBJ_CURRENT_VERSION);
	F.close_chunk	();

	{
		ObjectList		grp_lst;
		GetObjects		(grp_lst);
		ObjectList::iterator it;
		for (it=grp_lst.begin(); it!=grp_lst.end(); ++it)
			(*it)->m_CO_Flags.set(CCustomObject::flObjectInGroup, false);

		Scene->SaveObjectsStream(grp_lst,GROUPOBJ_CHUNK_OBJECT_LIST,F);

		for (it=grp_lst.begin(); it!=grp_lst.end(); ++it)
			(*it)->m_CO_Flags.set(CCustomObject::flObjectInGroup, true);
	}

	F.open_chunk	(GROUPOBJ_CHUNK_REFERENCE);
	F.w_stringZ		(m_ReferenceName_);
	F.close_chunk	();

	if (m_Detached)
	{
		F.open_chunk	(GROUPOBJ_CHUNK_DETACHED);
		F.w_u8			(1);
		F.close_chunk	();
	}
}

// Infernis: the template link (GroupObject.h, m_Detached)
void CGroupObject::Detach()
{
	m_Detached = true;
	for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
		it->pObject->m_CO_Flags.set(flObjectInGroupUnique, true); // editable in its own tool
}

bool CGroupObject::Revert()
{
	if (!HasReference())
	{
		ELog.Msg(mtError, "Group '%s' has no template to revert to.", GetName());
		return false;
	}
	string_path fn;
	FS.update_path(fn, _groups_, EFS.ChangeFileExt(m_ReferenceName_.c_str(), ".group").c_str());
	if (!FS.exist(fn)) // (before the members are thrown away)
	{
		ELog.Msg(mtError, "Group '%s': no template file '%s'.", GetName(), fn);
		return false;
	}
	return UpdateReference(true); // (a forced reload replaces every member, and links the group)
}

bool CGroupObject::AppendToDetached(CCustomObject* object)
{
	if (!m_Detached || !object || object==this || object->GetOwner() || !LL_AppendObject(object))
		return false;
	object->m_CO_Flags.set(flObjectInGroupUnique, true);
	return true;
}

bool CGroupObject::SaveAsTemplate(const char* ref_name)
{
	if (!ref_name || !ref_name[0] || m_ObjectsInGroup.empty())
		return false;
	string_path fn;
	FS.update_path(fn, _groups_, EFS.ChangeFileExt(ref_name, ".group").c_str());

	// The file holds a linked group whose members are not editable on their own: what a reload gives.
	const shared_str old_ref = m_ReferenceName_;
	const bool old_detached = m_Detached;
	xr_vector<bool> old_unique;
	for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
	{
		old_unique.push_back(!!it->pObject->m_CO_Flags.test(flObjectInGroupUnique));
		it->pObject->m_CO_Flags.set(flObjectInGroupUnique, false);
	}
	SetRefName(ref_name);
	m_Detached = false;

	IWriter* W = FS.w_open(fn);
	if (W)
	{
		SaveStream(*W);
		FS.w_close(W);
		return true; // linked to the new file, whose members are this group's as they are
	}

	SetRefName(old_ref.c_str());
	m_Detached = old_detached;
	u32 k = 0;
	for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it, ++k)
		it->pObject->m_CO_Flags.set(flObjectInGroupUnique, old_unique[k]);
	ELog.DlgMsg(mtError, "Can't write file [%s]", fn);
	return false;
}


bool CGroupObject::ExportGame(SExportStreams* data)
{
	return true;
}

void CGroupObject::ReferenceChange(PropValue* sender)
{
	UpdateReference		(true);
}


bool CGroupObject::SetReference(const char* ref_name)
{
	shared_str old_refs	= m_ReferenceName_;
	SetRefName(ref_name);
	bool bres 			= UpdateReference(old_refs!=ref_name);
	if (false==bres)	
		SetRefName(old_refs.c_str());
		
	return bres;
}


bool CGroupObject::UpdateReference(bool bForceReload)
{
	if (!m_ReferenceName_.size())
	{
		ELog.Msg			(mtError,"ERROR: '%s' - has empty reference.",GetName());
		return 				false;
	}

	
	xr_string fn			= m_ReferenceName_.c_str();
	fn						= EFS.ChangeFileExt(fn,".group");
	IReader* R				= FS.r_open(_groups_, fn.c_str());
	bool bres				= false;
	if (R)
	{
		ObjectsInGroup		ObjectsInGroupBk = m_ObjectsInGroup;

		// Infernis: the names the members have, to give back to the rebuilt ones (below). A smart cover is referred
		// to by its name; without this a rebuilt member took the template's name made unique again, which is another
		// name whenever the scene's numbering has a gap.
		xr_vector<std::pair<ObjClassID, xr_string>> ForcedNames;
		if(bForceReload)
		{
			for (ObjectsInGroup::iterator it=ObjectsInGroupBk.begin(); it!=ObjectsInGroupBk.end(); ++it)
				ForcedNames.push_back({ it->pObject->FClassID, it->pObject->GetName() });
			ClearInternal		(ObjectsInGroupBk);
		}
		
		m_ObjectsInGroup.clear();
		

		xr_string nm		= GetName();
		shared_str old_refs	= m_ReferenceName_;
		UpdateTransform		(true);
		Fvector old_pos		= GetPosition();
		Fvector old_rot		= GetRotation();
		Fvector old_sc		= GetScale();

		if(LoadStream(*R))
		{
			SetName(nm.c_str());
			bres		= true;
			UpdateTransform	(true);
		}
		FS.r_close			(R);
	
		SetRefName(old_refs.c_str());
		if (bres)
			m_Detached		= false; // Infernis: rebuilt from the file, so linked (whatever the file itself says)
		NumSetPosition		(old_pos);
		NumSetRotation		(old_rot);
		NumSetScale			(old_sc);
		UpdateTransform		(true);

		if(m_ObjectsInGroup.size()==ObjectsInGroupBk.size())
		{
			ObjectsInGroup::iterator it = m_ObjectsInGroup.begin();
			ObjectsInGroup::iterator itBk = ObjectsInGroupBk.begin();
			for(; it!=m_ObjectsInGroup.end(); ++it, ++itBk)
			{
				it->pObject->m_CO_Flags.set(flObjectInGroupUnique, false);
			   
			   if(itBk->pObject->m_CO_Flags.test(flObjectInGroupUnique) )
			   {
				  std::swap(*itBk, *it);
			   }
			   else
				   it->pObject->SetName(itBk->pObject->GetName());
			}
		}else
		{
			if(ObjectsInGroupBk.size())
			{
				ELog.Msg		(mtError, "Not all objects synchronised correctly", GetName());
				for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
						it->pObject->m_CO_Flags.set(flObjectInGroupUnique, false);
			}else
			{ // first setup
				for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
						it->pObject->m_CO_Flags.set(flObjectInGroupUnique, false);
			}
		}

		ClearInternal		(ObjectsInGroupBk);

		// Infernis: a forced reload of a group that has the members it had (as many, of the same classes, in the
		// same order): each keeps the name its predecessor had, when that name is free or held by another member
		// of this group (then the two change names).
		bool SameMembers = bres && !ForcedNames.empty() && ForcedNames.size()==m_ObjectsInGroup.size();
		size_t k = 0;
		for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); SameMembers && it!=m_ObjectsInGroup.end(); ++it, ++k)
			SameMembers = it->pObject->FClassID==ForcedNames[k].first;
		k = 0;
		for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); SameMembers && it!=m_ObjectsInGroup.end(); ++it, ++k)
		{
			CCustomObject* Member = it->pObject;
			const xr_string& Name = ForcedNames[k].second;
			if (Name==Member->GetName())
				continue;
			CCustomObject* Holder = Scene->FindObjectByName(Name.c_str(), Member);
			if (Holder && Holder->GetOwner()!=this)
				continue; // (taken meanwhile by an object outside the group)
			const xr_string Was = Member->GetName();
			if (Holder)
				Holder->SetName(Was.c_str());
			Member->SetName(Name.c_str());
		}
	}else
	{
		ELog.Msg		(mtError,"ERROR: Can't open group file: '%s'.",fn.c_str());
	}
	
	return bres;
}


void CGroupObject::FillProp(const char* pref, PropItemVec& items)
{
	inherited::FillProp(pref, items);
	PropValue* V		= PHelper().CreateChoose	(items,PrepareKey(pref,"Reference"),&m_ReferenceName_, smGroup); 
	V->OnChangeEvent.bind(this,&CGroupObject::ReferenceChange);

	if (HasReference()) // Infernis (Detach, Revert and the rest are in the Group tool's Template commands)
		PHelper().CreateCaption	(items,PrepareKey(pref,"Template link"), m_Detached ? "detached" : "linked");

	ButtonValue* B;
	B=PHelper().CreateButton	(items,PrepareKey(pref,"FreezeObjects"), 	"Unique,Reference",0);
	B->OnBtnClickEvent.bind		(this,&CGroupObject::OnFreezeAllClick);

	for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
	{
		string_path					pk;
		sprintf						(pk,"%s (%s)",PrepareKey(pref, it->pObject->GetName()).c_str(),it->pObject->FParentTools->ClassDesc());
		V = PHelper().CreateFlag32	(items, pk, &it->pObject->m_CO_Flags, flObjectInGroupUnique);
		V->OnChangeEvent.bind		(this,&CCustomObject::OnChangeIngroupUnique);
	}
}

void CGroupObject::OnFreezeAllClick(ButtonValue* sender, bool& bModif, bool& bSafe)
{
	ButtonValue* V = smart_cast<ButtonValue*>(sender);
	bool bDoUnique = false;
	switch (V->btn_num)
	{
		case 0: 
		{   
			bDoUnique = true;
		}break;
		case 1:
		{   
			bDoUnique = false;
		}break;
	}
	for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
		it->pObject->m_CO_Flags.set(flObjectInGroupUnique, bDoUnique);
	
	bModif = true;
}



void CGroupObject::OnShowHint(AStringVec& dest)
{
	inherited::OnShowHint(dest);
	dest.push_back(xr_string("Reference: ")+m_ReferenceName_.c_str());
	if (HasReference())
		dest.push_back(m_Detached ? "Link: detached (edited copy)" : "Link: linked");
	dest.push_back(xr_string("-------"));
	for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
		dest.push_back(it->pObject->GetName());
}


void CGroupObject::OnObjectRemove(const CCustomObject* object)
{
	ObjectsInGroup::iterator it = std::find(m_ObjectsInGroup.begin(),m_ObjectsInGroup.end(),object);
	if(it==m_ObjectsInGroup.end())
		return;
			
	m_ObjectsInGroup.erase(it);
}

void CGroupObject::OnSceneUpdate()
{
	inherited::OnSceneUpdate();

		for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
		{
			if(it->pObject==NULL)
			{
				R_ASSERT(0);
/*            
				R_ASSERT(it->ObjectName.size());
				CCustomObject* CO 	= Scene->FindObjectByName(it->ObjectName.c_str(), (CCustomObject*)0);
			   
				R_ASSERT2			(!CO->m_CO_Flags.test(flObjectInGroup), it->ObjectName.c_str());
				it->pObject			= CO;

				string256 			buf;
				Scene->GenObjectName(CO->ClassID, buf, CO->GetName());
				if (CO->GetName()!=buf)
				{
					Msg("OG name changed from[%s] to[%s]",CO->GetName(), buf);
					CO->GetName()		= buf;
					it->ObjectName	= buf;
				}
				
				it->pObject->m_CO_Flags.set(flObjectInGroup, 		true);
				it->pObject->m_CO_Flags.set(flObjectInGroupUnique, 	true);
				if(it->pObject==NULL)
					ELog.Msg	(mtError,"Gr%s' has invalid roup 'eference to object '%s'.", GetName(), it->ObjectName.c_str());
*/                    
			}
			
	}
	if (m_ObjectsInGroup.empty())
	{
		ELog.Msg	(mtInformation,"Group '%s' has no objects and will be removed.",GetName());
		DeleteThis	();
	}
}


bool CGroupObject::CanUngroup(bool bMsg)
{
	bool res	= true;
	for (ObjectsInGroup::iterator it =m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
	{
		ESceneToolBase* tool = Scene->GetTool(it->pObject->FClassID);
		if ( !tool->IsEditable()  )
		{
			if (bMsg) Msg("!.Can't detach object '%s'. Target '%s' in readonly mode.",it->pObject->GetName(), tool->ClassDesc());
			res = false;
		}
	}
	return res;
}

void CGroupObject::GroupObjects(ObjectList& lst)
{
	R_ASSERT(lst.size());
	for (CCustomObject* Obj : lst)
	{
		if (Obj->m_CO_Flags.test(flObjectInGroup))
		{
			Msg("object[%s] already in group", Obj->GetName());
			continue;
		}
		LL_AppendObject(Obj);
	}

	if (m_ObjectsInGroup.size())
		UpdatePivot(0, false);
}

void CGroupObject::UngroupObjects()
{
	for (ObjectsInGroup::iterator it=m_ObjectsInGroup.begin(); it!=m_ObjectsInGroup.end(); ++it)
		it->pObject->OnDetach		();

	m_ObjectsInGroup.clear();
}

