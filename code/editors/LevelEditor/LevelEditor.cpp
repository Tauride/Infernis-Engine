// Level Editor entry point.
#include "stdafx.h"

#include "Editor/Utils/ContentView.h"
#include "Editor/Scene/LEPhysics.h"
#include "Editor/Builder/Builder.h"
#include "UI/UIEditLibrary.h"
#include "Editor/LevelInstall.h"

#include "xrEngine/IGame_Persistent.h"
#include "xrEngine/XR_IOConsole.h"
#include "xrEngine/xr_input.h"
#include "Editor/Splash.h"
#include "UI/UITemplatesPanel.h"

ECORE_API extern bool bIsLevelEditor;
void DragDrop(const xr_string&, int);
void GroupTemplateCheck(); // -template_check (Editor/Tools/Group/GroupTemplateCheck.cpp)
void CoverPreviews(const char* ListFile); // -cover_previews (Editor/Tools/Group/CoverPreviews.cpp)

// -make_lods (with -level): the LOD textures (textures\lod\lod_*) of the scene's multiple usage objects, made by
// the object library's Make LOD (high quality); the build's validation needs them.
static void MakeSceneLODs(bool Async)
{
	xr_set<shared_str> Names;
	for (CCustomObject* Custom : Scene->ListObj(OBJCLASS_SCENEOBJECT))
	{
		CSceneObject* SceneObject = static_cast<CSceneObject*>(Custom);
		CEditableObject* Object = SceneObject->GetReference();
		if (Object && Object->IsMUStatic())
			Names.insert(SceneObject->RefName());
	}
	if (Async) // -make_lods_async: as the library's Make LOD button, in steps across frames with the progress window
	{
		UIEditLibrary::StartLODs(SharedStrVec(Names.begin(), Names.end()));
		Msg("* -make_lods_async: %u objects", (u32)Names.size());
		return;
	}
	UIEditLibrary::MakeLODs(SharedStrVec(Names.begin(), Names.end()));
	Msg("* -make_lods: %u objects", (u32)Names.size());
}

// -build (with -level): Compile\Build without its confirmation, on this thread: the static geometry for xrLC, the
// AI map, the game and spawn data, HOM, SOM and each tool's export, into $game_levels$\<level>.
static void BuildScene()
{
	UI->BusyBegin("Make All");
	const bool Done = Builder.Compile(false, false);
	UI->BusyEnd();
	Msg("* -build: %s", Done ? "done" : "FAILED");
}

// -make_game (with -level): Compile\Make Game: only the level's description, game and spawn data (level.ltx,
// level.game, level.spawn, with the breakables and ladders), without emptying the level folder as -build does.
// After a spawn or patrol path change it is followed by xrAI's spawn step alone; the compiled geometry stays.
static void MakeGame()
{
	UI->BusyBegin("Make Game");
	const bool Done = Builder.MakeGame();
	UI->BusyEnd();
	Msg("* -make_game: %s", Done ? "done" : "FAILED");
}

// -install (with -level): Compile\Install's Install Current Level and Install Game Spawn, after -build or
// -make_game, with the settings of Compile\Install\Configure.
static void InstallLevel()
{
	UI->BusyBegin("Install");
	const bool Done = LevelInstall::InstallLevel() && LevelInstall::InstallSpawn();
	UI->BusyEnd();
	Msg("* -install: %s", Done ? "done" : "FAILED");
}

// -undo_check (with -level): an undo step and its undo right away, the scene's sector, portal and group counts
// logged before and after. Undo reloads the scene from the binary form the undo stack keeps (SaveStream/LoadStream),
// which the .part files do not use: sectors failed there and were dropped.
static void UndoCheck()
{
	auto Counts = []() { return xr_string().append(std::to_string(Scene->ObjCount(OBJCLASS_SECTOR)).c_str()).append(" sectors, ")
		.append(std::to_string(Scene->ObjCount(OBJCLASS_PORTAL)).c_str()).append(" portals, ")
		.append(std::to_string(Scene->ObjCount(OBJCLASS_GROUP)).c_str()).append(" groups"); };
	const xr_string Before = Counts();
	Scene->UndoSave();
	Scene->UndoSave();
	Scene->Undo();
	const xr_string After = Counts();
	Msg("* -undo_check: %s before, %s after the undo: %s", Before.c_str(), After.c_str(), Before == After ? "same" : "DIFFERENT");
}

// Infernis: written like the other ported editors' entry points. IX-Ray's also loads the game DLL (xrGame) for the
// game persistent object and play in editor (EDITOR_PLAY_IN_EDITOR), and counts FPS with its own counter; the editor
// core (xrECore) gives the editors their game persistent object here.
int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, char* pCmdLine, int nCmdShow)
{
	bIsLevelEditor = true;

	if (!SDL_Init(SDL_INIT_AUDIO | SDL_INIT_VIDEO | SDL_INIT_EVENTS))
	{
		Msg("! SDL_Init Error: %s", SDL_GetError());
		return 0;
	}

	splash::Start(splash::EEditor::Level, pCmdLine);
	splash::SetProgressStatus(5, "Initializing Debugger");
	Debug._initialize();

	const char* FSName = "fs.ltx";
	string_path fsgame = "";
	ReadCommandLineValue(pCmdLine, "-fsltx ", fsgame); // Infernis: bounded, quotes allowed (IX-Ray: sscanf)

	CoInitialize(nullptr);

	splash::SetProgressStatus(10, "Initializing Core System");
	Core._initialize("Level", ELogCallback, true, fsgame[0] ? fsgame : FSName);

	// Infernis: unattended checks (-frames, -shot, -save; see EditorCommandLine.h), before the tools and the main
	// form are created, so that dialogs during start-up are covered.
	CEditorCheckRun CheckRun;
	CheckRun.Parse(pCmdLine);

	psDeviceFlags.set(rsFullscreen, false);

	splash::SetProgressStatus(20, "Initializing Level Tools");
	Tools = new CLevelTool();
	LTools = static_cast<CLevelTool*>(Tools);

	splash::SetProgressStatus(25, "Registering UI Commands");
	UI = new CLevelMain();
	UI->RegisterCommands();
	UI->GeneralTabs.push_back({ "Scene View", nullptr });

	LUI = static_cast<CLevelMain*>(UI);

	splash::SetProgressStatus(30, "Creating Editor Scene");
	Scene = new EScene();

	splash::SetProgressStatus(35, "Initializing Content View");
	GContentView = new CContentView;

	splash::SetProgressStatus(40, "Creating Main UI Form");
	UIMainForm* MainForm = new UIMainForm();

	// The server entity factory, Infernis's built for the editors (xrSE_Factory_Editor)
	splash::SetProgressStatus(55, "Loading Server Entities");
	g_SEFactoryManager = new XrSEFactoryManager();

	splash::SetProgressStatus(65, "Loading Game Materials");
	PGMLib->Load();

	splash::SetProgressStatus(75, "Performing Final UI Setup");
	::MainForm = MainForm;
	UI->Push(MainForm, false);

	MainForm->GetRenderForm()->DragFunctor = DragDrop;

	splash::SetProgressStatus(85, "Initializing Content Browser");
	GContentView->Init();
	UI->PushBegin(GContentView);

	// A level named on the command line: -level <name>, a scene under $maps$ without the extension (e.g.
	// "jupiter" or "!FinalSP\jupiter"), or a full path to a .level file. The load command takes a full path.
	string_path LevelName = "";
	splash::SetProgressStatus(95, "Loading Level"); // (when one is named)
	bool PendingThumbnails = HasCommandLineOption(pCmdLine, "-make_thumbnails"); // (with or without -level)
	bool PendingMakeLods = false, PendingBuild = false, AsyncMakeLods = false, PendingMakeGame = false, PendingInstall = false,
		PendingUndoCheck = false, PendingTemplateCheck = false;
	string_path CoverPreviewsList = "";
	if (ReadCommandLineValue(pCmdLine, "-level ", LevelName))
	{
		string_path LevelPath;
		if (FS.exist(LevelName))
			xr_strcpy(LevelPath, LevelName);
		else
			FS.update_path(LevelPath, _maps_, EFS.ChangeFileExt(LevelName, ".level").c_str());
		if (!FS.exist(LevelPath))
			Msg("! -level: no scene '%s' (%s)", LevelName, LevelPath);
		else if (ExecCommand(COMMAND_LOAD, xr_string(LevelPath)))
		{
			PendingMakeLods = HasCommandLineOption(pCmdLine, "-make_lods");
			AsyncMakeLods = HasCommandLineOption(pCmdLine, "-make_lods_async");
			PendingMakeLods |= AsyncMakeLods;
			PendingBuild = HasCommandLineOption(pCmdLine, "-build");
			PendingMakeGame = HasCommandLineOption(pCmdLine, "-make_game") && !PendingBuild; // (-build does it too)
			PendingInstall = HasCommandLineOption(pCmdLine, "-install");
			PendingUndoCheck = HasCommandLineOption(pCmdLine, "-undo_check");
			PendingTemplateCheck = HasCommandLineOption(pCmdLine, "-template_check");
			ReadCommandLineValue(pCmdLine, "-cover_previews ", CoverPreviewsList);
		}
	}
	// -make_lods and -build run after a few frames, as for someone using the editor: objects update their
	// transforms (and other state) on frames, not when they are loaded
	if (HasCommandLineOption(pCmdLine, "-templates_panel")) // the Templates window, open from the start (checks)
		UITemplatesPanel::Show();
	u32 FramesBeforeActions = 5;

	splash::SetProgressStatus(100, "Finalizing");
	splash::Close();

	bool NeedExit = false;
	while (!NeedExit)
	{
		SDL_Event Event;
		while (SDL_PollEvent(&Event))
		{
			switch (Event.type)
			{
			case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			{
				SDL_WindowID MainWndID = SDL_GetWindowID(g_AppInfo.Window);
				if (Event.window.windowID == MainWndID)
				{
					UIEditLibrary::LODJobStop();
					GContentView->Destroy();
					NeedExit = true;
				}

				break;
			}
			case SDL_EVENT_WINDOW_RESIZED:
			{
				SDL_WindowID MainWndID = SDL_GetWindowID(g_AppInfo.Window);
				if (UI && REDevice && Event.window.windowID == MainWndID)
				{
					// Infernis: the device takes the window's size in pixels (the event's size is in points)
					int PixelsW = 0, PixelsH = 0;
					SDL_GetWindowSizeInPixels(g_AppInfo.Window, &PixelsW, &PixelsH);
					UI->Resize(PixelsW, PixelsH, true);
					EPrefs->SaveConfig();
				}
				break;
			}
			case SDL_EVENT_WINDOW_SHOWN:
			case SDL_EVENT_WINDOW_MOUSE_ENTER:
				Device.b_is_Active = true;
				break;
			case SDL_EVENT_WINDOW_HIDDEN:
			case SDL_EVENT_WINDOW_MOUSE_LEAVE:
				Device.b_is_Active = false;
				break;

			case SDL_EVENT_KEY_DOWN:
				// (not during Make LOD's job: shortcuts could build, load or reload what its worker traces)
				if (UI && !UIEditLibrary::LODJobRunning())
				{
					UI->KeyDown(Event.key.scancode, UI->GetShiftState());
					UI->ApplyShortCutInput(Event.key.scancode);
				}
				break;
			case SDL_EVENT_KEY_UP:
				if (UI) // (always: a key held down when a job started is released)
					UI->KeyUp(Event.key.scancode, UI->GetShiftState());
				break;

			// Infernis: the mouse reaches the viewport through the engine's DirectInput device (CInput polls it each
			// frame, as in GSC's editors); IX-Ray fed SDL mouse events into its own CInput instead.
			}

			if (!UI->ProcessEvent(&Event))
				break;
		}

		CheckRun.BeforeFrame();
		MainForm->Frame();
		UIEditLibrary::LODJobUpdate(); // (between frames: it renders the objects' views)
		LUI->RunPendingBetweenFrames(); // the menu's builds (CLevelMain::RunBetweenFrames)

		// (on the check run's last frame at the latest: a -frames limit below 5 must not skip them)
		const bool LastCheckFrame = CheckRun.FrameLimit > 0 && CheckRun.FrameCount + 1 >= CheckRun.FrameLimit;
		if ((PendingUndoCheck || PendingTemplateCheck || CoverPreviewsList[0] || PendingThumbnails || PendingMakeLods || PendingBuild || PendingMakeGame || PendingInstall) &&
			(FramesBeforeActions == 0 || --FramesBeforeActions == 0 || LastCheckFrame))
		{
			if (PendingUndoCheck)
			{
				UndoCheck();
				PendingUndoCheck = false;
			}
			if (PendingTemplateCheck)
			{
				GroupTemplateCheck();
				PendingTemplateCheck = false;
			}
			if (CoverPreviewsList[0])
			{
				CoverPreviews(CoverPreviewsList);
				CoverPreviewsList[0] = 0;
			}
			if (PendingThumbnails) // -make_thumbnails: UIEditLibrary::MakeMissingThumbnails
			{
				UI->BusyBegin("Make Missing Thumbnails");
				UIEditLibrary::MakeMissingThumbnails();
				UI->BusyEnd();
				Msg("* -make_thumbnails: done");
				PendingThumbnails = false;
			}
			if (PendingMakeLods)
				MakeSceneLODs(AsyncMakeLods);
			PendingMakeLods = false;
			// (after -make_lods_async's job: it makes the LOD textures the build takes)
			if (PendingBuild && !UIEditLibrary::LODJobRunning())
			{
				BuildScene();
				PendingBuild = false;
			}
			if (PendingMakeGame)
			{
				MakeGame();
				PendingMakeGame = false;
			}
			if (PendingInstall && !PendingBuild)
			{
				InstallLevel();
				PendingInstall = false;
			}
		}

		if (CheckRun.AfterFrame())
		{
			UIEditLibrary::LODJobStop();
			GContentView->Destroy();
			NeedExit = true;
		}
	}

	UIEditLibrary::LODJobStop(); // (its worker traces library objects that the shutdown frees)
	UITemplatesPanel::Destroy(); // (its thumbnails are textures)
	g_scene_physics.DestroyAll();
	g_scene_physics.DestroyObjectSpace();

	xr_delete(MainForm);
	xr_delete(g_SEFactoryManager);
	Core._destroy();
	return 0;
}
