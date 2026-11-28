#include "stdafx.h"
#include "xrServerEntities/xrServer_Object_Base.h" // the spawn entity (its section)

// Infernis: smart covers that stand off the AI map. A smart cover is taken by stalkers through the AI node it is on;
// one placed where the AI map has no node (a template dropped on a table top, past a wall, on a level whose AI map
// was not made there) is found out only when xrAI builds the spawn. This looks for them in the editor: a smart
// cover needs a node within a node's size of it horizontally, and within 1.5 m of its height.
// Returns the number of smart covers without a node, or -1 when the scene has no AI map; they are logged, and
// selected with bSelect.
int CheckSmartCoverNodes(bool bSelect)
{
	ESceneAIMapTool* AIMap = smart_cast<ESceneAIMapTool*>(Scene->GetTool(OBJCLASS_AIMAP));
	if (!AIMap || AIMap->Nodes().empty())
	{
		ELog.Msg(mtError, "Smart covers: the scene has no AI map to check them against.");
		return -1;
	}
	const float Size = AIMap->AIParams().fPatchSize > 0.f ? AIMap->AIParams().fPatchSize : 0.7f;
	const float MaxHeight = 1.5f;

	xr_vector<CCustomObject*> Covers;
	for (CCustomObject* Object : Scene->ListObj(OBJCLASS_SPAWNPOINT))
	{
		CSpawnPoint* Spawn = smart_cast<CSpawnPoint*>(Object);
		CSE_Abstract* Entity = Spawn ? Spawn->GetEntity() : nullptr;
		LPCSTR Section = Entity ? Entity->name() : nullptr;
		if (Section && pSettings->section_exist(Section) && pSettings->line_exist(Section, "class") &&
			0 == xr_strcmp(pSettings->r_string(Section, "class"), "SMRT_C_S"))
			Covers.push_back(Object);
	}
	if (Covers.empty())
	{
		ELog.Msg(mtInformation, "Smart covers: the scene has none.");
		return 0;
	}

	xr_vector<bool> HasNode(Covers.size(), false);
	for (SAINode* Node : AIMap->Nodes())
	{
		for (size_t i = 0; i < Covers.size(); ++i)
		{
			if (HasNode[i])
				continue;
			const Fvector& Pos = Covers[i]->GetPosition();
			if (fabsf(Node->Pos.x - Pos.x) <= Size && fabsf(Node->Pos.z - Pos.z) <= Size && fabsf(Node->Pos.y - Pos.y) <= MaxHeight)
				HasNode[i] = true;
		}
	}

	int Missing = 0;
	if (bSelect)
		Scene->SelectObjects(false);
	for (size_t i = 0; i < Covers.size(); ++i)
	{
		if (HasNode[i])
			continue;
		++Missing;
		const Fvector& Pos = Covers[i]->GetPosition();
		CCustomObject* Owner = Covers[i]->GetOwner();
		ELog.Msg(mtError, "Smart cover '%s'%s%s%s at %.2f, %.2f, %.2f has no AI node under it.", Covers[i]->GetName(),
				 Owner ? " (group '" : "", Owner ? Owner->GetName() : "", Owner ? "')" : "", Pos.x, Pos.y, Pos.z);
		if (bSelect)
			Covers[i]->Select(true);
	}
	ELog.Msg(Missing ? mtError : mtInformation, "Smart covers: %d of %d have no AI node under them.", Missing, int(Covers.size()));
	return Missing;
}
