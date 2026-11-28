#include "stdafx.h"
#include "LevelInstall.h"

#include <mutex>

namespace fs = std::filesystem;

namespace
{
	CLevelPreferences& Prefs() { return *static_cast<CLevelPreferences*>(EPrefs); }

	fs::path AliasPath(LPCSTR Alias)
	{
		string_path Path;
		FS.update_path(Path, Alias, "");
		return fs::path(Path);
	}

	// A path as set in the settings: relative ones are to the SDK's root (the folder of fs.ltx)
	fs::path Resolve(const xr_string& Path)
	{
		fs::path Result(Path.c_str());
		if (Result.is_relative())
			Result = AliasPath("$fs_root$") / Result;
		return Result.lexically_normal();
	}

	// The install folder: a game's root (with fsgame.ltx) stands for its gamedata
	fs::path Target()
	{
		fs::path Result = Resolve(Prefs().InstallPath);
		std::error_code Error;
		if (fs::exists(Result / "fsgame.ltx", Error))
			Result /= "gamedata";
		return Result;
	}

	xr_vector<xr_string> SplitList(const xr_string& List)
	{
		xr_vector<xr_string> Result;
		size_t Start = 0;
		while (Start <= List.size())
		{
			size_t End = List.find(';', Start);
			if (End == xr_string::npos)
				End = List.size();
			xr_string Item = List.substr(Start, End - Start);
			const size_t First = Item.find_first_not_of(" \t");
			const size_t Last = Item.find_last_not_of(" \t");
			if (First != xr_string::npos)
				Result.push_back(Item.substr(First, Last - First + 1));
			Start = End + 1;
		}
		return Result;
	}

	// '*' and '?' masks, case-insensitive (Windows file names)
	bool MatchMask(const char* Mask, const char* Name)
	{
		if (!*Mask)
			return !*Name;
		if (*Mask == '*')
			return MatchMask(Mask + 1, Name) || (*Name && MatchMask(Mask, Name + 1));
		if (!*Name)
			return false;
		if (*Mask != '?' && tolower((unsigned char)*Mask) != tolower((unsigned char)*Name))
			return false;
		return MatchMask(Mask + 1, Name + 1);
	}

	bool IsInside(const fs::path& Path, const fs::path& Folder)
	{
		// (with one separator at the end: the FS aliases' paths end with one already)
		auto WithSeparator = [](const fs::path& Value)
		{
			xr_string S = Value.lexically_normal().string().c_str();
			while (!S.empty() && (S.back() == '\\' || S.back() == '/'))
				S.pop_back();
			return S + "\\";
		};
		const xr_string P = WithSeparator(Path);
		const xr_string F = WithSeparator(Folder);
		return P.size() >= F.size() && 0 == _strnicmp(P.c_str(), F.c_str(), F.size());
	}

	using FileList = xr_vector<std::pair<fs::path, fs::path>>; // from, to

	// Every file under From, to the same place under To; files matching a mask and the top-level folders named in
	// SkipFolders are left out
	void CollectFiles(const fs::path& From, const fs::path& To, const xr_vector<xr_string>& SkipMasks,
		const xr_vector<xr_string>& SkipFolders, FileList& Files)
	{
		std::error_code Error;
		for (fs::recursive_directory_iterator It(From, Error), End; !Error && It != End; It.increment(Error))
		{
			const fs::path Relative = It->path().lexically_relative(From);
			if (It->is_directory(Error))
			{
				for (const xr_string& Folder : SkipFolders)
					if (Relative == fs::path(Folder.c_str()))
						It.disable_recursion_pending();
				continue;
			}
			const xr_string Name = It->path().filename().string().c_str();
			bool Skip = false;
			for (const xr_string& Mask : SkipMasks)
				Skip |= MatchMask(Mask.c_str(), Name.c_str());
			if (!Skip)
				Files.emplace_back(It->path(), To / Relative);
		}
		if (Error)
			Msg("! Install: cannot list '%s': %s", From.string().c_str(), Error.message().c_str());
	}

	// Copies the files with a progress bar; logs each failure
	u32 CopyFiles(const FileList& Files, LPCSTR Title)
	{
		u32 Failed = 0;
		SPBItem* Progress = UI->ProgressStart(float(Files.size()), Title);
		for (const auto& [From, To] : Files)
		{
			std::error_code Error;
			fs::create_directories(To.parent_path(), Error);
			if (!Error)
				fs::copy_file(From, To, fs::copy_options::overwrite_existing, Error);
			if (Error)
			{
				Msg("! Install: %s -> %s: %s", From.string().c_str(), To.string().c_str(), Error.message().c_str());
				++Failed;
			}
			Progress->Inc();
		}
		UI->ProgressEnd(Progress);
		return Failed;
	}

	bool CheckTarget()
	{
		if (Prefs().InstallPath.empty())
		{
			ELog.DlgMsg(mtError, "No install folder set: Compile\\Install\\Configure.");
			return false;
		}
		if (LTools->IsGameRunning())
		{
			ELog.DlgMsg(mtError, "The game is running: close it first (it keeps the level's files open).");
			return false;
		}
		const fs::path To = Target();
		if (IsInside(To, AliasPath("$game_levels$")) || IsInside(AliasPath("$game_levels$"), To) ||
			IsInside(To, AliasPath("$game_spawn$")))
		{
			ELog.DlgMsg(mtError, "The install folder '%s' holds the SDK's own output: set another one.", To.string().c_str());
			return false;
		}
		return true;
	}

	// the settings window's state
	struct ConfigureState
	{
		string_path Path = {};
		string128 SpawnName = {};
		string4096 Resources = {};
		string1024 Skip = {};
		std::mutex PickedLock;
		xr_string Picked;		// a folder chosen in SDL's dialog (on another thread)
		int PickedFor = 0;		// 1: the install folder, 2: a resource folder to add
	};
	ConfigureState* GConfigure = nullptr;

	void SDLCALL OnFolderPicked(void* User, const char* const* Files, int)
	{
		if (!Files || !Files[0] || !GConfigure)
			return;
		std::lock_guard<std::mutex> Lock(GConfigure->PickedLock);
		GConfigure->Picked = Files[0];
		GConfigure->PickedFor = int(size_t(User));
	}

	class UIInstallConfigureForm : public IEditorWnd
	{
	public:
		UIInstallConfigureForm()
		{
			GConfigure = xr_new<ConfigureState>();
			xr_strcpy(GConfigure->Path, Prefs().InstallPath.c_str());
			xr_strcpy(GConfigure->SpawnName, Prefs().InstallSpawnName.c_str());
			xr_strcpy(GConfigure->Resources, Prefs().InstallResources.c_str());
			xr_strcpy(GConfigure->Skip, Prefs().InstallSkip.c_str());
		}
		~UIInstallConfigureForm() override { xr_delete(GConfigure); }

		void Draw() override
		{
			ConfigureState& S = *GConfigure;
			{
				std::lock_guard<std::mutex> Lock(S.PickedLock);
				if (S.PickedFor == 1)
					xr_strcpy(S.Path, S.Picked.c_str());
				else if (S.PickedFor == 2)
				{
					xr_string List = S.Resources;
					if (!List.empty())
						List += ";";
					xr_strcpy(S.Resources, (List + S.Picked).c_str());
				}
				S.PickedFor = 0;
			}

			if (!ImGui::IsPopupOpen("Install Settings"))
				ImGui::OpenPopup("Install Settings");
			ImGui::SetNextWindowSize(ImVec2(UI->ScaleByDpi(720.f), 0), ImGuiCond_Always);
			if (!ImGui::BeginPopupModal("Install Settings", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize))
			{
				bOpen = false;
				return;
			}

			const float BrowseWidth = UI->ScaleByDpi(90.f);
			ImGui::TextUnformatted("Install folder: a game's gamedata folder, a game's root, or an addon pack");
			ImGui::SetNextItemWidth(-BrowseWidth - ImGui::GetStyle().ItemSpacing.x);
			ImGui::InputText("##path", S.Path, sizeof(S.Path));
			ImGui::SameLine();
			if (ImGui::Button("Browse...", ImVec2(BrowseWidth, 0)))
				SDL_ShowOpenFolderDialog(OnFolderPicked, (void*)size_t(1), g_AppInfo.Window, S.Path[0] ? S.Path : nullptr, false);

			ImGui::Spacing();
			ImGui::TextUnformatted("Game spawn name (Compile\\Spawn writes it; Install Game Spawn copies it)");
			ImGui::SetNextItemWidth(-1);
			ImGui::InputText("##spawn", S.SpawnName, sizeof(S.SpawnName));

			ImGui::Spacing();
			ImGui::TextUnformatted("Resource folders copied with the level, their contents into the install folder (';' between)");
			ImGui::SetNextItemWidth(-BrowseWidth - ImGui::GetStyle().ItemSpacing.x);
			ImGui::InputText("##resources", S.Resources, sizeof(S.Resources));
			ImGui::SameLine();
			if (ImGui::Button("Add...", ImVec2(BrowseWidth, 0)))
				SDL_ShowOpenFolderDialog(OnFolderPicked, (void*)size_t(2), g_AppInfo.Window, nullptr, false);

			ImGui::Spacing();
			ImGui::TextUnformatted("The level's files not copied (masks, ';' between)");
			ImGui::SetNextItemWidth(-1);
			ImGui::InputText("##skip", S.Skip, sizeof(S.Skip));

			// where things go, as the settings are now
			ImGui::Separator();
			ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
			if (S.Path[0])
			{
				fs::path To = Resolve(S.Path);
				std::error_code Error;
				if (fs::exists(To / "fsgame.ltx", Error))
					To /= "gamedata";
				const xr_string Level = Scene->m_LevelOp.m_FNLevelPath.size() ? Scene->m_LevelOp.m_FNLevelPath.c_str() : "<level>";
				ImGui::Text("Level: %s", (To / "levels" / Level.c_str()).string().c_str());
				ImGui::Text("Spawn: %s", (To / "spawns" / (xr_string(S.SpawnName) + ".spawn").c_str()).string().c_str());
				ImGui::TextUnformatted(fs::exists(To, Error) ? "" : "(the folder does not exist yet: it is created)");
			}
			else
				ImGui::TextUnformatted("No install folder set");
			ImGui::TextUnformatted("Relative paths are to the SDK's folder (that of fs.ltx).");
			ImGui::PopStyleColor();
			ImGui::Separator();

			const float ButtonWidth = UI->ScaleByDpi(120.f);
			ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 2 * ButtonWidth - ImGui::GetStyle().ItemSpacing.x - ImGui::GetStyle().WindowPadding.x);
			if (ImGui::Button("OK", ImVec2(ButtonWidth, 0)))
			{
				Prefs().InstallPath = S.Path;
				Prefs().InstallSpawnName = S.SpawnName;
				Prefs().InstallResources = S.Resources;
				Prefs().InstallSkip = S.Skip;
				EPrefs->SaveConfig();
				ImGui::CloseCurrentPopup();
				bOpen = false;
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel", ImVec2(ButtonWidth, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
			{
				ImGui::CloseCurrentPopup();
				bOpen = false;
			}
			ImGui::EndPopup();
		}
	};
}

xr_string LevelInstall::SpawnName()
{
	return Prefs().InstallSpawnName.empty() ? xr_string("all") : Prefs().InstallSpawnName;
}

bool LevelInstall::InstallLevel()
{
	const xr_string Level = Scene->m_LevelOp.m_FNLevelPath.c_str();
	if (Level.empty())
	{
		ELog.DlgMsg(mtError, "The scene has no level name (Scene\\Options: Level path).");
		return false;
	}
	if (!CheckTarget())
		return false;

	const fs::path From = AliasPath("$game_levels$") / Level.c_str();
	std::error_code Error;
	if (!fs::exists(From / "level", Error))
	{
		ELog.DlgMsg(mtError, "The level '%s' is not built: %s has no compiled level (Compile\\Compile\\Geometry & Light).",
			Level.c_str(), From.string().c_str());
		return false;
	}
	// (Make All empties the level's folder: the AI map is gone until xrAI makes it again, and the game needs it)
	if (!fs::exists(From / "level.ai", Error))
	{
		ELog.DlgMsg(mtError, "The level '%s' has no AI map (level.ai): Compile\\Compile\\AI-Map\\High, then install.",
			Level.c_str());
		return false;
	}
	const fs::path To = Target();
	const fs::path LevelTo = To / "levels" / Level.c_str();

	FileList Files;
	CollectFiles(From, LevelTo, SplitList(Prefs().InstallSkip), { "temp" }, Files);
	for (const xr_string& Folder : SplitList(Prefs().InstallResources))
	{
		const fs::path Resources = Resolve(Folder);
		if (!fs::is_directory(Resources, Error))
		{
			Msg("! Install: no resource folder '%s'", Resources.string().c_str());
			continue;
		}
		CollectFiles(Resources, To, {}, {}, Files);
	}

	// the level's folder is replaced: files the build no longer makes go too
	fs::remove_all(LevelTo, Error);
	if (Error)
	{
		ELog.DlgMsg(mtError, "Cannot empty %s: %s", LevelTo.string().c_str(), Error.message().c_str());
		return false;
	}

	const u32 Failed = CopyFiles(Files, ("Installing " + Level).c_str());
	if (Failed)
	{
		ELog.DlgMsg(mtError, "Installing '%s' into %s: %u of %u files failed (see the log).", Level.c_str(),
			To.string().c_str(), Failed, u32(Files.size()));
		return false;
	}
	ELog.DlgMsg(mtInformation, "Installed '%s' into %s (%u files).", Level.c_str(), To.string().c_str(), u32(Files.size()));
	return true;
}

bool LevelInstall::InstallSpawn()
{
	if (!CheckTarget())
		return false;

	const xr_string Name = SpawnName() + ".spawn";
	const fs::path From = AliasPath("$game_spawn$") / Name.c_str();
	std::error_code Error;
	if (!fs::exists(From, Error))
	{
		ELog.DlgMsg(mtError, "No game spawn %s: make it with Compile\\Compile\\Spawn.", From.string().c_str());
		return false;
	}
	const fs::path To = Target() / "spawns" / Name.c_str();
	if (CopyFiles({ { From, To } }, ("Installing " + Name).c_str()))
	{
		ELog.DlgMsg(mtError, "Installing %s failed (see the log).", Name.c_str());
		return false;
	}
	ELog.DlgMsg(mtInformation, "Installed %s into %s.", Name.c_str(), To.parent_path().string().c_str());
	return true;
}

void LevelInstall::ShowConfigure()
{
	if (!GConfigure)
		UI->Push(xr_new<UIInstallConfigureForm>(), true);
}
