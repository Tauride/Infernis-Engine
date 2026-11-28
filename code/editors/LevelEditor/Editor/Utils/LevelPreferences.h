#pragma once

class CLevelPreferences : 
	public CCustomPreferences
{
	using inherited = CCustomPreferences;

	void OnEnabledChange(PropValue* prop);
	void OnReadonlyChange(PropValue* prop);

protected:
	virtual void Load();
	virtual void Save();

public:
	virtual void FillProp(PropItemVec& items);

public:

	bool PIEArtSpawnPos = false;
	bool OpenObjectList;
	bool OpenProperties;
	bool OpenWorldProperties;
	bool OpenSnapList;
	bool OpenLightAnim;
	bool PreviewRenderLibrary = false;

	// Infernis: Compile\Install (LevelInstall.h), set in Compile\Install\Configure
	xr_string InstallPath;						// a game's gamedata or an addon pack: gets levels\, spawns\, ...
	xr_string InstallSpawnName = "all";			// the game spawn: Compile\Spawn's output and what Install Game Spawn copies
	xr_string InstallResources;					// folders copied into InstallPath with the level, ';'-separated
	xr_string InstallSkip = "build.*;*.err;level.prj"; // the level's files not copied, ';'-separated masks
};