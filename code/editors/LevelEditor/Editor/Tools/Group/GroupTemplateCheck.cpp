#include "stdafx.h"
#include "xrServerEntities/xrServer_Object_Base.h" // the spawn entity (its section)

// -template_check (with -level, and -frames for an unattended run): the template link of groups, step by step on
// the loaded scene, each step logged as ok or FAILED. Uses three scene objects that are in no group; the scene is
// not saved, and the two template files it writes (groups\_check\) are deleted at the end, with their thumbnails;
// -template_check_keep leaves a copy of the first (template_check_kept) to look at.
//   save as template, detach, edit, undo round trip, revert, delete a member, add a member, save as new template,
//   update template (a second linked group takes the new contents, a detached one does not).
int CheckSmartCoverNodes(bool bSelect); // SmartCoverCheck.cpp

namespace
{
int Failed = 0;

void Step(const char* Name, bool Ok)
{
	if (!Ok)
		++Failed;
	Msg("%s -template_check: %s: %s", Ok ? "*" : "!", Name, Ok ? "ok" : "FAILED");
}

ESceneGroupTool* GroupTool()
{
	return smart_cast<ESceneGroupTool*>(Scene->GetTool(OBJCLASS_GROUP));
}

CGroupObject* FindGroup(const xr_string& Name)
{
	return smart_cast<CGroupObject*>(Scene->FindObjectByName(Name.c_str(), OBJCLASS_GROUP));
}

void SelectOnly(CCustomObject* A, CCustomObject* B = nullptr)
{
	Scene->SelectObjects(false);
	// (a group selects its members too with the Select In Group preference, so deselect them after)
	if (A)
		A->Select(true);
	if (B)
		B->Select(true);
}

u32 MemberCount(CGroupObject* Group)
{
	ObjectList Members;
	return Group ? Group->GetObjects(Members) : 0;
}

CCustomObject* FirstMember(CGroupObject* Group)
{
	ObjectList Members;
	Group->GetObjects(Members);
	return Members.empty() ? nullptr : Members.front();
}

bool AnyMemberAt(CGroupObject* Group, const Fvector& Pos)
{
	ObjectList Members;
	Group->GetObjects(Members);
	for (CCustomObject* Member : Members)
		if (Member->GetPosition().distance_to(Pos) < 0.01f)
			return true;
	return false;
}
} // namespace

void GroupTemplateCheck()
{
	Failed = 0;
	const char* RefA = "_check\\template_check_a";
	const char* RefB = "_check\\template_check_b";

	// Three scene objects that are in no group
	xr_vector<CCustomObject*> Free;
	for (CCustomObject* Object : Scene->ListObj(OBJCLASS_SCENEOBJECT))
		if (!Object->GetOwner() && !Object->Locked() && Object->Visible())
			Free.push_back(Object);
	// (the first and its nearest neighbours: a group as someone would make it, whose thumbnail shows its members)
	if (!Free.empty())
	{
		const Fvector Origin = Free[0]->GetPosition();
		std::sort(Free.begin() + 1, Free.end(), [&](CCustomObject* A, CCustomObject* B)
			{ return A->GetPosition().distance_to_sqr(Origin) < B->GetPosition().distance_to_sqr(Origin); });
		if (Free.size() > 3)
			Free.resize(3);
	}
	if (Free.size() < 3)
	{
		Msg("! -template_check: the scene needs three scene objects that are in no group");
		return;
	}
	const xr_string ThirdName = Free[2]->GetName();
	Msg("* -template_check: objects '%s', '%s', '%s'", Free[0]->GetName(), Free[1]->GetName(), Free[2]->GetName());

	// A group of two
	xr_set<CCustomObject*> Before;
	for (CCustomObject* Object : Scene->ListObj(OBJCLASS_GROUP))
		Before.insert(Object);
	SelectOnly(Free[0], Free[1]);
	GroupTool()->GroupObjects(false);
	CGroupObject* Group = nullptr;
	for (CCustomObject* Object : Scene->ListObj(OBJCLASS_GROUP))
		if (!Before.contains(Object))
			Group = smart_cast<CGroupObject*>(Object);
	Step("group two objects", Group && MemberCount(Group) == 2 && !Group->HasReference());
	if (!Group)
		return;
	const xr_string GroupName = Group->GetName();
	Msg("* -template_check: the group is at %.2f, %.2f, %.2f", Group->GetPosition().x, Group->GetPosition().y, Group->GetPosition().z);

	// Save as template: linked, members not editable
	SelectOnly(Group);
	Step("save as template", GroupTool()->SaveSelectedAsTemplate(true, RefA) && Group->RefCompare(RefA) && !Group->IsDetached() &&
							 !FirstMember(Group)->Editable());

	// Saving made the thumbnail, with something drawn in it
	{
		string_path Thm;
		FS.update_path(Thm, _groups_, EFS.ChangeFileExt(RefA, ".thm").c_str());
		Step("the template has a thumbnail", !!FS.exist(Thm) && GroupTool()->MakeTemplateThumbnail(Group));
		const char* Keep = strstr(Core.Params, "-template_check_keep") ? "kept" : nullptr;
		if (Keep)
		{
			string_path Copy;
			FS.update_path(Copy, _groups_, "_check\\template_check_kept.thm");
			FS.file_copy(Thm, Copy);
			FS.update_path(Thm, _groups_, EFS.ChangeFileExt(RefA, ".group").c_str());
			FS.update_path(Copy, _groups_, "_check\\template_check_kept.group");
			FS.file_copy(Thm, Copy);
		}
	}

	// Detach and edit: members editable, a member moved
	GroupTool()->DetachSelected();
	CCustomObject* Member = FirstMember(Group);
	const Fvector Original = Member->GetPosition();
	Fvector Moved = Original;
	Moved.y += 5.f;
	Member->SetPosition(Moved);
	Step("detach and move a member", Group->IsDetached() && Member->Editable() && AnyMemberAt(Group, Moved));

	// Reload Refs leaves a detached group alone
	SelectOnly(Group);
	GroupTool()->ReloadRefsSelectedObject();
	Group = FindGroup(GroupName);
	Step("reload refs skips the detached group", Group && Group->IsDetached() && AnyMemberAt(Group, Moved));

	// The undo stack keeps the link state (it saves and loads the scene's binary form)
	Scene->UndoSave();
	Scene->UndoSave();
	Scene->Undo();
	Group = FindGroup(GroupName);
	Step("undo round trip keeps detached and the edit", Group && Group->IsDetached() && Group->RefCompare(RefA) &&
														AnyMemberAt(Group, Moved));
	if (!Group)
		return;

	// Revert: back to the template
	SelectOnly(Group);
	GroupTool()->RevertSelected(false);
	Group = FindGroup(GroupName);
	Step("revert", Group && !Group->IsDetached() && MemberCount(Group) == 2 && AnyMemberAt(Group, Original) &&
				   !AnyMemberAt(Group, Moved) && !FirstMember(Group)->Editable());
	if (!Group)
		return;

	// A linked group's member cannot be deleted; a detached group's can
	Member = FirstMember(Group);
	SelectOnly(Member);
	Scene->GetOTool(OBJCLASS_SCENEOBJECT)->RemoveSelection();
	Step("a linked group's member is not deleted", MemberCount(Group) == 2);
	SelectOnly(Group);
	GroupTool()->DetachSelected();
	SelectOnly(FirstMember(Group));
	Scene->GetOTool(OBJCLASS_SCENEOBJECT)->RemoveSelection();
	Step("delete a member of the detached group", MemberCount(Group) == 1);

	// Add a member: a smart cover when the game data has them (what templates are for: a static object with its
	// smart cover), or the third scene object
	CCustomObject* Third = nullptr;
	bool WithCover = false;
	if (pSettings->section_exist("smart_cover"))
	{
		string256 CoverName;
		Scene->GenObjectName(OBJCLASS_SPAWNPOINT, CoverName, "template_check_cover");
		CCustomObject* Cover = Scene->GetOTool(OBJCLASS_SPAWNPOINT)->CreateObject((void*)"smart_cover", CoverName);
		if (Cover && Cover->Valid())
		{
			Cover->SetPosition(FirstMember(Group)->GetPosition());
			Cover->OnFrame(); // (the cover's shape takes its place on a frame, and none passes here)
			Cover->SetLoadedState();
			Scene->AppendObject(Cover, false);
			Third = Cover;
			WithCover = true;
		}
		else
			xr_delete(Cover);
		Step("make a smart cover", WithCover);
	}
	if (!Third)
		Third = Scene->FindObjectByName(ThirdName.c_str(), OBJCLASS_SCENEOBJECT);
	SelectOnly(Group, Third);
	if (Third)
		GroupTool()->AddSelectedToGroup();
	Step("add a member to the detached group", Third && MemberCount(Group) == 2 && Third->GetOwner() == Group);

	// Save as a new template: linked to the new one
	SelectOnly(Group);
	Step("save as new template", GroupTool()->SaveSelectedAsTemplate(true, RefB) && Group->RefCompare(RefB) && !Group->IsDetached());

	// Two more groups of template B, one of them detached
	auto PlaceB = [&]() -> CGroupObject*
	{
		string256 Name;
		Scene->GenObjectName(OBJCLASS_GROUP, Name, "template_check");
		CGroupObject* Placed = smart_cast<CGroupObject*>(GroupTool()->CreateObject(nullptr, Name));
		if (!Placed->SetReference(RefB))
		{
			xr_delete(Placed);
			return nullptr;
		}
		Scene->AppendObject(Placed, false);
		return Placed;
	};
	CGroupObject* Linked = PlaceB();
	CGroupObject* Detached = PlaceB();
	Step("place two more groups of the template", Linked && Detached && MemberCount(Linked) == 2 && MemberCount(Detached) == 2);
	if (Linked && Detached && WithCover)
	{
		// Each placed group has a smart cover of its own, under its own name (the spawn's name in the game)
		auto CoverOf = [](CGroupObject* Of) -> CCustomObject*
		{
			ObjectList Members;
			Of->GetObjects(Members);
			for (CCustomObject* Member : Members)
				if (Member->FClassID == OBJCLASS_SPAWNPOINT)
					return Member;
			return nullptr;
		};
		CCustomObject *A = CoverOf(Group), *B = CoverOf(Linked), *C = CoverOf(Detached);
		Step("placed groups have their own smart covers", A && B && C && xr_strcmp(A->GetName(), B->GetName()) &&
													  xr_strcmp(A->GetName(), C->GetName()) && xr_strcmp(B->GetName(), C->GetName()));
		const int Missing = CheckSmartCoverNodes(false);
		Msg("* -template_check: smart cover check: %d (-1: no AI map)", Missing);
		if (strstr(Core.Params, "-template_check_keep"))
		{
			string_path From, To;
			for (const char* Ext : { ".group", ".thm" })
			{
				FS.update_path(From, _groups_, EFS.ChangeFileExt(RefB, Ext).c_str());
				FS.update_path(To, _groups_, EFS.ChangeFileExt("_check\\template_check_kept_cover", Ext).c_str());
				FS.file_copy(From, To);
			}
		}
	}
	if (Linked && Detached)
	{
		Detached->Detach();

		// Update the template from the first group with one member less: the linked group follows
		SelectOnly(Group);
		GroupTool()->DetachSelected();
		SelectOnly(FirstMember(Group));
		Scene->GetOTool(OBJCLASS_SCENEOBJECT)->RemoveSelection();
		SelectOnly(Group);
		const bool Saved = GroupTool()->SaveSelectedAsTemplate(false, RefB);
		Step("update template", Saved && !Group->IsDetached() && MemberCount(Group) == 1);
		Step("the linked group takes the new contents", MemberCount(Linked) == 1 && !Linked->IsDetached());
		Step("the detached group keeps its own", MemberCount(Detached) == 2 && Detached->IsDetached());

		// Reload All Linked: the two linked groups of template B, not the detached one
		const xr_string NameBefore = FirstMember(Linked) ? FirstMember(Linked)->GetName() : "";
		const int Reloaded = GroupTool()->ReloadAllLinked();
		Step("a rebuilt member keeps its name", !NameBefore.empty() && FirstMember(Linked) && NameBefore == FirstMember(Linked)->GetName());
		Step("reload all linked", Reloaded >= 2 && FindGroup(GroupName) && MemberCount(FindGroup(GroupName)) == 1 &&
								  MemberCount(Detached) == 2 && Detached->IsDetached());
	}

	// A smart cover of the scene that has preview models (a description with loopholes), with the scene object
	// next to it: the thumbnail shows the models in place of the cover's shape. Kept with -template_check_keep.
	{
		CCustomObject* Described = nullptr;
		for (CCustomObject* Object : Scene->ListObj(OBJCLASS_SPAWNPOINT))
		{
			// (the first smart cover: one that was never drawn has not made its preview models yet, so they cannot be
			// asked for here; the thumbnail's own first shot makes them)
			CSpawnPoint* Spawn = smart_cast<CSpawnPoint*>(Object);
			LPCSTR Section = Spawn && Spawn->m_SpawnData.Valid() ? Spawn->m_SpawnData.GetEntity()->name() : nullptr;
			if (Section && !Spawn->GetOwner() && pSettings->section_exist(Section) && pSettings->line_exist(Section, "class") &&
				0 == xr_strcmp(pSettings->r_string(Section, "class"), "SMRT_C_S"))
			{
				Described = Spawn;
				break;
			}
		}
		CCustomObject* Near = nullptr;
		if (Described)
			for (CCustomObject* Object : Scene->ListObj(OBJCLASS_SCENEOBJECT))
				if (!Object->GetOwner() && !Object->Locked() && Object->Visible() &&
					(!Near || Object->GetPosition().distance_to_sqr(Described->GetPosition()) <
								 Near->GetPosition().distance_to_sqr(Described->GetPosition())))
					Near = Object;
		if (Described && Near)
		{
			const char* RefC = "_check\\template_check_c";
			xr_set<CCustomObject*> Had;
			for (CCustomObject* Object : Scene->ListObj(OBJCLASS_GROUP))
				Had.insert(Object);
			SelectOnly(Described, Near);
			GroupTool()->GroupObjects(false);
			CGroupObject* Preview = nullptr;
			for (CCustomObject* Object : Scene->ListObj(OBJCLASS_GROUP))
				if (!Had.contains(Object))
					Preview = smart_cast<CGroupObject*>(Object);
			SelectOnly(Preview);
			Step("a template with a smart cover of the scene", Preview && GroupTool()->SaveSelectedAsTemplate(true, RefC));
			Step("its thumbnail has the cover's preview models", !smart_cast<CSpawnPoint*>(Described)->m_SpawnData.m_VisualHelpers.empty());
			Msg("* -template_check: smart cover '%s' (%u preview models) with '%s', %.1f m away", Described->GetName(),
				u32(smart_cast<CSpawnPoint*>(Described)->m_SpawnData.m_VisualHelpers.size()), Near->GetName(),
				Near->GetPosition().distance_to(Described->GetPosition()));
			for (const char* Ext : { ".group", ".thm" })
			{
				string_path From, To;
				FS.update_path(From, _groups_, EFS.ChangeFileExt(RefC, Ext).c_str());
				if (strstr(Core.Params, "-template_check_keep"))
				{
					FS.update_path(To, _groups_, EFS.ChangeFileExt("_check\\template_check_kept_preview", Ext).c_str());
					FS.file_copy(From, To);
				}
				FS.file_delete(From);
			}
		}
		else
			Msg("* -template_check: the scene has no smart cover of its own; that step is left out");
	}

	for (const char* Ref : { RefA, RefB })
	{
		string_path File;
		FS.update_path(File, _groups_, EFS.ChangeFileExt(Ref, ".group").c_str());
		FS.file_delete(File);
		FS.update_path(File, _groups_, EFS.ChangeFileExt(Ref, ".thm").c_str());
		FS.file_delete(File);
	}
	Scene->SelectObjects(false);
	Msg("%s -template_check: %s", Failed ? "!" : "*", Failed ? "FAILED" : "all steps ok");
}
