#include "stdafx.h"
#include "Editor/Utils/ContentView.h" // ContentPathUnderAlias
#include "UI/UITemplatesPanel.h"
#include "xrServerEntities/xrServer_Objects_Abstract.h" // visual_data (a spawn's preview models)
#include "xrServerEntities/xrServer_Object_Base.h"

void ESceneGroupTool::CreateControls()
{
	inherited::CreateDefaultControls(estDefault);
    AddControl		(new TUI_ControlGroupAdd (estDefault,etaAdd,		this));
	// frame
    pForm = new UIGroupTool();
    ((UIGroupTool*)pForm)->ParentTools = this;
}


void ESceneGroupTool::RemoveControls()
{
	inherited::RemoveControls();
}


void ESceneGroupTool::UngroupObjects(bool bUndo)
{
    ObjectList lst 	= m_Objects;
    int sel_cnt		= 0;
    if (!lst.empty())
    {
    	bool bModif	= false;
        for (ObjectIt it=lst.begin(); it!=lst.end(); ++it)
        {
            if ((*it)->Selected())
            {
            	sel_cnt++;
            	CGroupObject* obj 	= smart_cast<CGroupObject*>(*it); 
                VERIFY(obj);
                if (obj->CanUngroup(true))
                {
                    obj->UngroupObjects	();
                    Scene->RemoveObject	(obj,false,true);
                    xr_delete			(obj);
                    bModif				= true;
                }else
                    ELog.DlgMsg			(mtError,"Can't ungroup object: '%s'.",obj->GetName());
            }
        }
        if (bUndo&&bModif) 
            Scene->UndoSave();
    }
    if (0==sel_cnt)
        ELog.Msg		(mtError,"Nothing selected.");
}


bool  ESceneGroupTool::_RemoveObject(CCustomObject* object)
{
	inherited::_RemoveObject(object);

    CGroupObject* go 	= smart_cast<CGroupObject*>(object); 
    go->Clear1          ();
    return              true;
}

void ESceneGroupTool::GroupObjects(bool bUndo)
{
    string256                   namebuffer;
    Scene->GenObjectName        (OBJCLASS_GROUP, namebuffer);
    CGroupObject* group         = new CGroupObject((LPVOID)0, namebuffer);

    // validate objects
    ObjectList lst;
    if (Scene->GetQueryObjects(lst,OBJCLASS_DUMMY,1,1,0)) 
    	group->GroupObjects(lst);
        
    if (group->ObjectInGroupCount())
    {
		ELog.DlgMsg(mtInformation,"Group '%s' successfully created.\nContain %d object(s)",group->GetName(),group->ObjectInGroupCount());
        Scene->AppendObject(group, bUndo);
    }else
	{
		ELog.DlgMsg	(mtError,"Group can't be created.");
        xr_delete	(group);
    }
}

void ESceneGroupTool::CenterToGroup()
{
    ObjectList& lst 	= m_Objects;
    if (!lst.empty())
    {
    	for (ObjectIt it=lst.begin(); it!=lst.end(); ++it)
        	((CGroupObject*)(*it))->UpdatePivot(0, true);

    	Scene->UndoSave();
    }
}


void   FillGroupItems(ChooseItemVec& items, void* param)
{
	CGroupObject* group = (CGroupObject*)param;
    ObjectList 			grp_lst;
    group->GetObjects	(grp_lst);
    
    for (ObjectIt it=grp_lst.begin(); it!=grp_lst.end(); ++it)
	    items.push_back	(SChooseItem((*it)->GetName(),""));
}
void ESceneGroupTool::OnDrawUI()
{
    if ((*m_ChooseIt)->Selected())
    {
        if (UIChooseForm::IsActive())
        {
            bool ok;
            xr_string name;
            if (UIChooseForm::GetResult(ok, name))
            {
                m_ChooseCnt++;
                if (ok)
                {
                    ((CGroupObject*)(*m_ChooseIt))->UpdatePivot(name.c_str(), false);
                }
                m_ChooseIt++;
            }
            UIChooseForm::Update();
        }
        else
        {
            UIChooseForm::SelectItem(smCustom, 1, "", FillGroupItems, *m_ChooseIt);
        }
       
    }
    else
    {
        m_ChooseIt++;
    }
    if (m_ChooseIt == m_Objects.end())
    {
        if (0 == m_ChooseCnt)
            ELog.Msg(mtError, "Nothing selected.");
        else 
            Scene->UndoSave();
        EDevice->seqDrawUI.Remove(this);
    }
}
void ESceneGroupTool::AlignToObject()
{
    m_ChooseIt = m_Objects.begin();
    m_ChooseCnt = 0;
    EDevice->seqDrawUI.Add(this);  
}


CCustomObject* ESceneGroupTool::CreateObject(LPVOID data, const char* name)
{
	CCustomObject* O	= new CGroupObject(data, name);
    O->FParentTools		= this;
    return O;
}

// Infernis: the reload itself, shared by Reload Refs, Revert and Update Template. Sectors and portals are kept
// across it (GSC: they name the scene objects a reload replaces).
void ESceneGroupTool::ReloadGroups(ObjectList& groups)
{
    if (groups.empty())
        return;
    string_path				temp_file_name_sector,temp_file_name_portal;
    GetTempFileNameA			( FS.get_path(_temp_)->m_Path, "tmp_sector", 0, temp_file_name_sector );
    Scene->SaveToolLTX		(OBJCLASS_SECTOR, temp_file_name_sector);

    GetTempFileNameA			( FS.get_path(_temp_)->m_Path, "tmp_portal", 0, temp_file_name_portal );
    Scene->SaveToolLTX		(OBJCLASS_PORTAL, temp_file_name_portal);

    bool bModif	= false;
    for (ObjectIt it=groups.begin(); it!=groups.end(); ++it)
    {
        CGroupObject* obj 	= smart_cast<CGroupObject*>(*it);
        VERIFY				(obj);
        if (obj->Revert())
            bModif		= true;
        else
            ELog.Msg	(mtError,"Can't reload group: '%s'.",obj->GetName());
    }
    if(bModif)
        Scene->UndoSave		();

    Scene->LoadToolLTX		(OBJCLASS_SECTOR, temp_file_name_sector);
    Scene->LoadToolLTX		(OBJCLASS_PORTAL, temp_file_name_portal);
    // Infernis: they were left in the temp folder, two a reload
    DeleteFileA				(temp_file_name_sector);
    DeleteFileA				(temp_file_name_portal);
}

void ESceneGroupTool::ReloadRefsSelectedObject()
{
    ObjectList lst;
    int sel_cnt = 0, detached_cnt = 0;
    for (ObjectIt it=m_Objects.begin(); it!=m_Objects.end(); ++it)
    {
        if (!(*it)->Selected())
            continue;
        sel_cnt++;
        // Infernis: a detached group is an edited copy; Revert is what gives its edits up
        if (smart_cast<CGroupObject*>(*it)->IsDetached())
            detached_cnt++;
        else
            lst.push_back(*it);
    }
    ReloadGroups(lst);
    if (detached_cnt)
        ELog.Msg(mtInformation, "Reload Refs: %d detached group(s) skipped (Revert rebuilds them from their template).", detached_cnt);
    if (0==sel_cnt)
    	ELog.Msg	(mtError,"Nothing selected.");
}

int ESceneGroupTool::CountLinkedGroups(const char* ref_name, CGroupObject* except)
{
    int cnt = 0;
    for (ObjectIt it=m_Objects.begin(); it!=m_Objects.end(); ++it)
    {
        CGroupObject* group = smart_cast<CGroupObject*>(*it);
        if (group != except && !group->IsDetached() && group->RefCompare(ref_name))
            cnt++;
    }
    return cnt;
}

int ESceneGroupTool::ReloadAllLinked()
{
    ObjectList lst;
    int detached_cnt = 0;
    for (ObjectIt it=m_Objects.begin(); it!=m_Objects.end(); ++it)
    {
        CGroupObject* group = smart_cast<CGroupObject*>(*it);
        if (!group->HasReference())
            continue;
        if (group->IsDetached())
            detached_cnt++;
        else
            lst.push_back(group);
    }
    ReloadGroups(lst);
    ELog.Msg(mtInformation, "Reload All Linked: %d group(s) rebuilt from their templates, %d detached left as they are.",
             int(lst.size()), detached_cnt);
    return int(lst.size());
}

CGroupObject* ESceneGroupTool::SingleSelectedGroup(bool bMsg)
{
    CGroupObject* found = nullptr;
    int cnt = 0;
    for (ObjectIt it=m_Objects.begin(); it!=m_Objects.end(); ++it)
        if ((*it)->Selected())
        {
            found = smart_cast<CGroupObject*>(*it);
            cnt++;
        }
    if (cnt != 1)
    {
        if (bMsg)
            ELog.DlgMsg(mtError, "Select 1 GroupObject.");
        return nullptr;
    }
    return found;
}

void ESceneGroupTool::DetachSelected()
{
    int cnt = 0;
    for (ObjectIt it=m_Objects.begin(); it!=m_Objects.end(); ++it)
    {
        CGroupObject* group = smart_cast<CGroupObject*>(*it);
        if (group->Selected() && !group->IsDetached())
        {
            group->Detach();
            cnt++;
        }
    }
    if (cnt)
    {
        Scene->UndoSave();
        ELog.Msg(mtInformation, "%d group(s) detached: their members can be edited in their own tools.", cnt);
    }else
        ELog.Msg(mtError, "No linked group selected.");
}

void ESceneGroupTool::RevertSelected(bool bConfirm)
{
    ObjectList lst;
    for (ObjectIt it=m_Objects.begin(); it!=m_Objects.end(); ++it)
        if ((*it)->Selected() && smart_cast<CGroupObject*>(*it)->HasReference())
            lst.push_back(*it);
    if (lst.empty())
    {
        ELog.Msg(mtError, "No group with a template selected.");
        return;
    }
    if (bConfirm && mrYes != ELog.DlgMsg(mtConfirmation, mbYes | mbNo,
            "Revert %d group(s) to their templates?\nThe changes made to their members are lost, and objects added to a group are deleted with it (Undo brings them back).", int(lst.size())))
        return;
    ReloadGroups(lst);
}

void ESceneGroupTool::AddSelectedToGroup()
{
    CGroupObject* group = SingleSelectedGroup(true);
    if (!group)
        return;
    if (!group->IsDetached())
    {
        ELog.DlgMsg(mtError, "Group '%s' is linked to its template. Detach it first.", group->GetName());
        return;
    }
    ObjectList lst;
    Scene->GetQueryObjects(lst, OBJCLASS_DUMMY, 1, 1, 0);
    int cnt = 0;
    for (ObjectIt it=lst.begin(); it!=lst.end(); ++it)
    {
        CCustomObject* object = *it;
        if (object->FClassID==OBJCLASS_GROUP || object->GetOwner() || !object->CanAttach())
            continue; // (the group itself, and its own members when they are selected with it)
        if (group->AppendToDetached(object))
            cnt++;
    }
    if (cnt)
    {
        group->Select(true); // (attaching deselects; keep the group as the selection)
        Scene->UndoSave();
        ELog.Msg(mtInformation, "%d object(s) added to group '%s'.", cnt, group->GetName());
    }else
        ELog.Msg(mtError, "Nothing to add: select the group together with objects that are in no group.");
}

bool ESceneGroupTool::SaveSelectedAsTemplate(bool bNew, const char* ref_name)
{
    CGroupObject* group = SingleSelectedGroup(true);
    if (!group)
        return false;

    const bool bAsked = !(ref_name && ref_name[0]);
    xr_string ref;
    if (!bAsked)
        ref = ref_name;
    else if (bNew)
    {
        xr_string fn = group->HasReference() ? group->RefName() : group->GetName();
        if (!EFS.GetSaveName(_groups_, fn))
            return false;
        xr_string relative;
        if (!ContentPathUnderAlias(fn, _groups_, relative))
        {
            ELog.DlgMsg(mtError, "A template has to be saved under the groups folder.");
            return false;
        }
        ref = EFS.ChangeFileExt(relative, "");
    }else
    {
        if (!group->HasReference())
        {
            ELog.DlgMsg(mtError, "Group '%s' has no template yet. Use Save As New.", group->GetName());
            return false;
        }
        ref = group->RefName();
    }

    // The scene's other groups of that template: the linked ones take the new contents.
    ObjectList others;
    for (ObjectIt it=m_Objects.begin(); it!=m_Objects.end(); ++it)
    {
        CGroupObject* other = smart_cast<CGroupObject*>(*it);
        if (other != group && !other->IsDetached() && other->RefCompare(ref.c_str()))
            others.push_back(other);
    }
    if (!others.empty() && bAsked &&
        mrYes != ELog.DlgMsg(mtConfirmation, mbYes | mbNo,
            "Template '%s' is used by %d other linked group(s) in this scene.\nThey will be rebuilt from the new contents. Continue?",
            ref.c_str(), int(others.size())))
        return false;

    if (!group->SaveAsTemplate(ref.c_str()))
        return false;
    ELog.Msg(mtInformation, "Group '%s' saved as template '%s'.", group->GetName(), ref.c_str());
    MakeTemplateThumbnail(group); // (and the Templates window reads its list again)
    UITemplatesPanel::Invalidate();
    if (others.empty())
        Scene->UndoSave();
    else
        ReloadGroups(others); // (saves the undo step)
    return true;
}

void ESceneGroupTool::SaveSelectedObject()
{
	u32 scnt = SelectionCount(true);
	if(scnt==0)
    {
        ELog.DlgMsg(mtError,"No object(s) selected.");
        return;
    }else
	if(scnt>1)
    {
        if(mrYes != ELog.DlgMsg(mtConfirmation, mbYes | mbNo, "Process multiple objects?") )
        	return;
    }
    
	CGroupObject* obj	= 0;
	// find single selected object
    for(ObjectIt it=m_Objects.begin(); it!=m_Objects.end(); ++it)
    {
    	if((*it)->Selected())
        {
        	obj 		= smart_cast<CGroupObject*>(*it);
            
            xr_string fn;
            if(scnt==1)
            {
            	fn 					= obj->RefName();
                if( !EFS.GetSaveName(_groups_,fn) )
                    return;
            }else
            {
            	string_path 		S;
               FS.update_path		(S, _groups_, obj->RefName());
               fn 					= S;
               fn 					+= ".group";
            }
            
            IWriter* W 				= FS.w_open(fn.c_str());
            if (W)
            {
                obj->SaveStream		(*W);
                FS.w_close			(W);
            }else
                ELog.DlgMsg			(mtError, "Cant write file [%s]", fn.c_str());
      }          
    }
}


void ESceneGroupTool::SetCurrentObject(const char* nm)
{
	m_CurrentObject				= nm;
/*	TfraGroup* frame			=(TfraGroup*)pFrame;
    frame->lbCurrent->Caption 	= m_CurrentObject.c_str();*/
}

void ESceneGroupTool::OnActivate()
{
	inherited::OnActivate		();
	/*TfraGroup* frame			= (TfraGroup*)pFrame;
    frame->lbCurrent->Caption 	= m_CurrentObject.c_str();*/
}


// Infernis: the template's thumbnail, rendered for it: the group alone (everything else in the scene hidden for the
// shot), framed by its box from the front right and above, unlit on a grey background, as the object library's
// thumbnails are (UIEditLibrary::MakeObjectThumbnail). Saved next to the group file, under the template's name, where
// the content browser, the chooser and the Templates window look for it. IX-Ray's was a shot of the viewport as it
// was, saved under the scene object's name.
xr_string ESceneGroupTool::s_ThumbnailPicture;

// A 32-bit BMP of the thumbnail's pixels (0xAARRGGBB words, bottom row first: the file's own order).
static void WriteThumbnailPicture(const char* FileName, const U32Vec& Pixels, u32 Size)
{
    FILE* File = fopen(FileName, "wb");
    if (!File)
    {
        Msg("! Thumbnail: cannot write '%s'", FileName);
        return;
    }
    const u32 DataSize = Size * Size * 4;
#pragma pack(push, 1)
    struct { u16 Type; u32 FileSize; u32 Reserved; u32 Offset; u32 HeaderSize; s32 Width; s32 Height; u16 Planes; u16 Bits;
             u32 Compression; u32 ImageSize; s32 XPPM; s32 YPPM; u32 Used; u32 Important; } Header =
        { 0x4D42, 54 + DataSize, 0, 54, 40, s32(Size), s32(Size), 1, 32, 0, DataSize, 2835, 2835, 0, 0 };
#pragma pack(pop)
    fwrite(&Header, sizeof(Header), 1, File);
    fwrite(Pixels.data(), 4, Size * Size, File);
    fclose(File);
}

bool ESceneGroupTool::MakeTemplateThumbnail(CGroupObject* group)
{
    if (!group || !group->HasReference())
        return false;
    ObjectList members;
    group->GetObjects(members);
    Fbox Box;
    if (members.empty() || !group->GetBox(Box))
        return false;
    // Framed by the static objects when the group has any: a spawn's shape (a smart cover's sphere of two metres) is
    // far larger than the bench it belongs to, and left the bench a speck in the middle.
    {
        Fbox Statics, One;
        Statics.invalidate();
        for (CCustomObject* Member : members)
            if (Member->FClassID==OBJCLASS_SCENEOBJECT && Member->GetBox(One))
                Statics.merge(One);
        if (Statics.is_valid())
            Box = Statics;
    }

    // Only the group and its members are drawn
    xr_set<CCustomObject*> Keep(members.begin(), members.end());
    Keep.insert(group);
    xr_vector<CCustomObject*> Hidden;
    xr_vector<ESceneToolBase*> HiddenTools;
    for (SceneToolsMapPairIt it = Scene->FirstTool(); it != Scene->LastTool(); ++it)
    {
        ESceneToolBase* Tool = it->second;
        if (!Tool)
            continue;
        if (ESceneCustomOTool* ObjectTool = smart_cast<ESceneCustomOTool*>(Tool))
        {
            for (CCustomObject* Object : ObjectTool->GetObjects())
                if (Object->Visible() && !Keep.contains(Object))
                {
                    Object->m_RT_Flags.set(CCustomObject::flRT_Visible, false);
                    Hidden.push_back(Object);
                }
        }
        else if (Tool->IsVisible()) // details, the AI map, wallmarks...
        {
            Tool->m_EditFlags.set(ESceneToolBase::flVisible, false);
            HiddenTools.push_back(Tool);
        }
    }
    const bool WasSelected = group->Selected();
    xr_vector<CCustomObject*> SelectedMembers;
    for (CCustomObject* Member : members)
        if (Member->Selected())
        {
            SelectedMembers.push_back(Member);
            Member->m_RT_Flags.set(CCustomObject::flRT_Selected, false);
        }
    group->m_RT_Flags.set(CCustomObject::flRT_Selected, false);

    // A camera in front, to the right and above, framing the box's bounding sphere (60 degrees)
    Fvector Center, Dir, Up, Pos;
    float Radius = 0.f;
    Fmatrix View, Project;
    const float Fov = deg2rad(60.f);
    Dir.setHP(deg2rad(-135.f), deg2rad(-25.f));
    auto FrameBox = [&]()
    {
        Box.getcenter(Center);
        Radius = std::max(Box.getradius(), 0.05f);
        const float Distance = Radius / std::sin(Fov * 0.5f) * 1.05f;
        Up.set(0.f, 1.f, 0.f);
        Pos.mad(Center, Dir, -Distance);
        View.build_camera_dir(Pos, Dir, Up);
        Project.build_projection(Fov, 1.f, std::max(Distance - Radius * 1.5f, 0.02f), Distance + Radius * 1.5f);
    };
    FrameBox();

    Fmatrix SaveProject = EDevice->mProject, SaveView = EDevice->mView, SaveFull = EDevice->mFullTransform;
    const Flags32 SaveFlags = psDeviceFlags;
    const u32 SaveFill = EDevice->dwFillMode, SaveShade = EDevice->dwShadeMode, SaveClear = EPrefs->scene_clear_color;
    psDeviceFlags.zero();
    psDeviceFlags.set(rsFilterLinear, true);
    EDevice->dwFillMode = D3DFILL_SOLID;
    EDevice->dwShadeMode = D3DSHADE_GOURAUD;
    EPrefs->scene_clear_color = 0x00505050;
    // The scene's objects are drawn within the render radius of the device's camera position (CCustomObject::
    // IsRender), which is the editor camera's: a group far from where the editor looks was left out of its own
    // thumbnail.
    const Fvector SaveCameraPosition = EDevice->vCameraPosition;
    EDevice->vCameraPosition = Pos;
    RCache.set_xform_project(Project);
    RCache.set_xform_view(View);
    EDevice->mFullTransform.mul(Project, View);

    U32Vec pixels;
    const u32 Size = 512;
    CSpawnPoint::s_ThumbnailRender = true; // preview models instead of shapes (SpawnPoint.h)
    // A spawn member makes its preview models when it is first drawn (a smart cover reads its loopholes then) and
    // loads them on the frame after: a member that was never on screen gets a shot and a frame of its own first.
    bool HasSpawn = false;
    for (CCustomObject* Member : members)
        HasSpawn |= Member->FClassID==OBJCLASS_SPAWNPOINT;
    if (HasSpawn && EDevice->MakeScreenshot(pixels, Size, Size))
    {
        // (the spawn data's own frame: the spawn point's is skipped when it already ran in this frame)
        for (CCustomObject* Member : members)
            if (CSpawnPoint* Spawn = smart_cast<CSpawnPoint*>(Member); Spawn && Spawn->m_SpawnData.Valid())
                Spawn->m_SpawnData.OnFrame();
        // The preview models are part of the picture: room for a person at each (a metre wide, 1.8 m tall)
        bool Reframe = false;
        for (CCustomObject* Member : members)
        {
            CSpawnPoint* Spawn = smart_cast<CSpawnPoint*>(Member);
            if (!Spawn || !Spawn->m_SpawnData.Valid())
                continue;
            const u32 Count = std::min(u32(Spawn->m_SpawnData.m_VisualHelpers.size()), Spawn->m_SpawnData.GetEntity()->visual_collection_size());
            visual_data* Visuals = Spawn->m_SpawnData.GetEntity()->visual_collection();
            for (u32 i = 0; i < Count; ++i)
            {
                Fmatrix M;
                M.mul(Spawn->FTransformRP, Visuals[i].matrix);
                Fbox Person;
                Person.set(M.c, M.c);
                Person.min.x -= 0.5f; Person.min.z -= 0.5f;
                Person.max.x += 0.5f; Person.max.z += 0.5f; Person.max.y += 1.8f;
                Box.merge(Person);
                if (!Reframe)
                {
                    // Seen from the front of the first preview model, 35 degrees to its side and 25 above:
                    // the picture of a template does not depend on where in the level its group stands.
                    Fvector Front = M.k;
                    Front.y = 0.f;
                    if (Front.square_magnitude() > EPS)
                    {
                        Front.normalize();
                        const float A = deg2rad(35.f), P = deg2rad(25.f);
                        Fvector Side;
                        Side.set(Front.x * std::cos(A) + Front.z * std::sin(A), 0.f, -Front.x * std::sin(A) + Front.z * std::cos(A));
                        Dir.set(-Side.x * std::cos(P), -std::sin(P), -Side.z * std::cos(P));
                        Dir.normalize();
                    }
                }
                Reframe = true;
            }
        }
        if (Reframe)
        {
            FrameBox();
            EDevice->vCameraPosition = Pos;
        }
        // (the first shot leaves the device's matrices as they were before it)
        RCache.set_xform_project(Project);
        RCache.set_xform_view(View);
        EDevice->mFullTransform.mul(Project, View);
    }
    const bool Made = EDevice->MakeScreenshot(pixels, Size, Size);
    CSpawnPoint::s_ThumbnailRender = false;

    psDeviceFlags = SaveFlags;
    EDevice->dwFillMode = SaveFill;
    EDevice->dwShadeMode = SaveShade;
    EPrefs->scene_clear_color = SaveClear;
    EDevice->vCameraPosition = SaveCameraPosition;
    RCache.set_xform_view(SaveView);
    RCache.set_xform_project(SaveProject);
    EDevice->mFullTransform = SaveFull;
    ::Render->ViewBase.CreateFromMatrix(SaveFull, FRUSTUM_P_ALL);

    for (CCustomObject* Object : Hidden)
        Object->m_RT_Flags.set(CCustomObject::flRT_Visible, true);
    for (ESceneToolBase* Tool : HiddenTools)
        Tool->m_EditFlags.set(ESceneToolBase::flVisible, true);
    for (CCustomObject* Member : SelectedMembers)
        Member->m_RT_Flags.set(CCustomObject::flRT_Selected, true);
    group->m_RT_Flags.set(CCustomObject::flRT_Selected, WasSelected);
    UI->RedrawScene();

    if (!Made)
    {
        ELog.Msg(mtError, "Template '%s': can't render the thumbnail.", group->RefName());
        return false;
    }
    // opaque (the capture keeps the clear colour's alpha, and thumbnails are drawn with their alpha)
    u32 Drawn = 0;
    for (u32& Pixel : pixels)
    {
        Drawn += (Pixel & 0x00ffffff) != (pixels[0] & 0x00ffffff);
        Pixel |= 0xff000000;
    }
    if (!Drawn)
        ELog.Msg(mtError, "Template '%s': its thumbnail is the background alone (nothing was drawn; %d members, framed at %.2f, %.2f, %.2f, radius %.2f).",
                 group->RefName(), int(members.size()), Center.x, Center.y, Center.z, Radius);

    if (!s_ThumbnailPicture.empty())
        WriteThumbnailPicture(s_ThumbnailPicture.c_str(), pixels, Size);

    SStringVec lst;
    for (CCustomObject* Member : members)
        lst.push_back(Member->GetName());
    xr_string tex_name = ChangeFileExt(group->RefName(), ".thm");
    EGroupThumbnail tex(tex_name.c_str(), false);
    tex.CreateFromData(pixels.data(), Size, Size, lst);
    string_path fn;
    FS.update_path(fn, _groups_, ChangeFileExt(group->RefName(), ".group").c_str());
    tex.Save(FS.get_file_age(fn));
    UITemplatesPanel::Invalidate();
    return Drawn != 0;
}

void ESceneGroupTool::MakeThumbnail()
{
    CGroupObject* group = SingleSelectedGroup(true);
    if (!group)
        return;
    if (!group->HasReference())
    {
        ELog.DlgMsg(mtError, "Group '%s' has no template yet. Use Save As New.", group->GetName());
        return;
    }
    if (MakeTemplateThumbnail(group))
        ELog.Msg(mtInformation, "Thumbnail of template '%s' made.", group->RefName());
}
