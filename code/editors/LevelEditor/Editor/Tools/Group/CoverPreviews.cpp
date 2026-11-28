#include "stdafx.h"

// -cover_previews <file> (with -level, and -frames for an unattended run): pictures of smart covers with the scene
// object they stand at, as a template of the two would look in the Templates window. For a survey of what a level
// pairs its smart covers with (which benches its "sit" covers are on), before templates are made of the pairs.
//
// The file has a line per picture:  <smart cover's name>|<scene object's name, or nothing>|<picture file (.bmp)>
// Each pair is grouped, saved as a template (groups\_check\cover_preview, removed at the end) for its thumbnail,
// which is also written to the picture file, and ungrouped again. Objects that are in a group already are left
// out, with a line in the log. The scene is not saved.
void CoverPreviews(const char* ListFile)
{
	FILE* File = fopen(ListFile, "rt");
	if (!File)
	{
		Msg("! -cover_previews: cannot open '%s'", ListFile);
		return;
	}
	ESceneGroupTool* GroupTool = smart_cast<ESceneGroupTool*>(Scene->GetTool(OBJCLASS_GROUP));
	const char* Ref = "_check\\cover_preview";
	u32 Done = 0, Skipped = 0;
	string1024 Line;
	while (fgets(Line, sizeof(Line), File))
	{
		if (size_t Length = strlen(Line); Length && Line[Length - 1] == char(10))
			Line[Length - 1] = 0;
		char* ObjectName = strchr(Line, '|');
		char* Picture = ObjectName ? strchr(ObjectName + 1, '|') : nullptr;
		if (!Picture)
			continue;
		*ObjectName++ = 0;
		*Picture++ = 0;

		CCustomObject* Cover = Scene->FindObjectByName(Line, OBJCLASS_SPAWNPOINT);
		CCustomObject* Object = ObjectName[0] ? Scene->FindObjectByName(ObjectName, OBJCLASS_SCENEOBJECT) : nullptr;
		if (!Cover || (ObjectName[0] && !Object) || Cover->GetOwner() || (Object && Object->GetOwner()))
		{
			Msg("! -cover_previews: '%s' with '%s': %s", Line, ObjectName,
				!Cover ? "no such smart cover" : ObjectName[0] && !Object ? "no such scene object" : "in a group already");
			++Skipped;
			continue;
		}

		xr_set<CCustomObject*> Had;
		for (CCustomObject* Group : Scene->ListObj(OBJCLASS_GROUP))
			Had.insert(Group);
		Scene->SelectObjects(false);
		Cover->Select(true);
		if (Object)
			Object->Select(true);
		GroupTool->GroupObjects(false);
		CGroupObject* Group = nullptr;
		for (CCustomObject* Candidate : Scene->ListObj(OBJCLASS_GROUP))
			if (!Had.contains(Candidate))
				Group = smart_cast<CGroupObject*>(Candidate);
		if (!Group)
		{
			Msg("! -cover_previews: '%s' with '%s': could not be grouped", Line, ObjectName);
			++Skipped;
			continue;
		}
		Scene->SelectObjects(false);
		Group->Select(true);
		ESceneGroupTool::s_ThumbnailPicture = Picture;
		const bool Saved = GroupTool->SaveSelectedAsTemplate(true, Ref);
		ESceneGroupTool::s_ThumbnailPicture = "";
		Msg("%s -cover_previews: '%s' with '%s' -> %s", Saved ? "*" : "!", Line, ObjectName, Picture);
		Saved ? ++Done : ++Skipped;

		Group->UngroupObjects();
		Scene->RemoveObject(Group, false, true);
		xr_delete(Group);
	}
	fclose(File);
	Scene->SelectObjects(false);

	for (const char* Ext : { ".group", ".thm" })
	{
		string_path Path;
		FS.update_path(Path, _groups_, EFS.ChangeFileExt(Ref, Ext).c_str());
		FS.file_delete(Path);
	}
	Msg("%s -cover_previews: %u pictures, %u left out", Skipped ? "!" : "*", Done, Skipped);
}
