#pragma once

// Infernis: Compile\Install. Copies the compiled level and the game spawn from the SDK's output ($game_levels$,
// $game_spawn$) into a game: its gamedata folder or an addon pack, which get levels\<level>\ and spawns\<name>.spawn.
// The settings (CLevelPreferences::Install*) are set in Compile\Install\Configure.
namespace LevelInstall
{
	// The current level's compiled files (without the compilers' intermediate files, InstallSkip) into
	// <path>\levels\<level>, which is emptied first, then the resource folders (InstallResources) into <path>.
	bool InstallLevel();
	// $game_spawn$\<InstallSpawnName>.spawn into <path>\spawns.
	bool InstallSpawn();
	// The settings window.
	void ShowConfigure();
	// The game spawn's name: Compile\Spawn's output (xrAI -out).
	xr_string SpawnName();
}
