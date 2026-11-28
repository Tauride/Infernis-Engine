#pragma once

enum ELECommand
{
	COMMAND_EXTFIRST_EXT = COMMAND_MAIN_LAST-1,

	COMMAND_CHANGE_TARGET,
	COMMAND_ENABLE_TARGET,
	COMMAND_READONLY_TARGET,
	COMMAND_SHOW_TARGET,

    COMMAND_MULTI_RENAME_OBJECTS = 64,

	COMMAND_REFRESH_SOUND_ENVS,
    COMMAND_REFRESH_SOUND_ENV_GEOMETRY,
    
	COMMAND_CLEAN_LIBRARY,
    COMMAND_LIBRARY_EDITOR,
    COMMAND_LANIM_EDITOR,
	COMMAND_CLEAR_DEBUG_DRAW,
    COMMAND_IMPORT_COMPILER_ERROR,
    COMMAND_IMPORT_AICOMPILER_ERROR,
    COMMAND_EXPORT_COMPILER_ERROR,
	COMMAND_VALIDATE_SCENE,
    COMMAND_RELOAD_OBJECTS,

	COMMAND_CUT,
	COMMAND_COPY,
	COMMAND_PASTE,
    COMMAND_DUPLICATE,
	COMMAND_LOAD_SELECTION,
	COMMAND_SAVE_SELECTION,
    COMMAND_LOAD_LEVEL_PART, 
    COMMAND_UNLOAD_LEVEL_PART,   
    
    COMMAND_CLEAR_SCENE_SUMMARY,
    COMMAND_COLLECT_SCENE_SUMMARY,
	COMMAND_SHOW_SCENE_SUMMARY,			
	COMMAND_EXPORT_SCENE_SUMMARY,
    COMMAND_SCENE_HIGHLIGHT_TEXTURE,

	COMMAND_OPTIONS,
	COMMAND_BUILD,

	COMMAND_MAKE_GAME,
	COMMAND_MAKE_PUDDLES,
    COMMAND_MAKE_DETAILS,
	COMMAND_MAKE_HOM,
    COMMAND_MAKE_SOM,
    COMMAND_MAKE_AIMAP,
    COMMAND_MAKE_AIMAP_LEGACY,

	COMMAND_INVERT_SELECTION_ALL = 100,
	COMMAND_SELECT_ALL,
	COMMAND_DESELECT_ALL,
	COMMAND_DELETE_SELECTION,
	COMMAND_HIDE_UNSEL,
	COMMAND_HIDE_SEL,
	COMMAND_HIDE_ALL,
    COMMAND_LOCK_ALL,
    COMMAND_LOCK_SEL,
    COMMAND_LOCK_UNSEL,

    COMMAND_SET_SNAP_OBJECTS,
    COMMAND_ADD_SEL_SNAP_OBJECTS,
	COMMAND_DEL_SEL_SNAP_OBJECTS,
    COMMAND_CLEAR_SNAP_OBJECTS,
	COMMAND_SELECT_SNAP_OBJECTS,

    COMMAND_LOAD_FIRSTRECENT = 116,

    COMMAND_SHOWCONTEXTMENU,
    COMMAND_SHOW_CLIP_EDITOR,

    COMMAND_CREATE_SHAPE_BOX,
    COMMAND_CREATE_SHAPE_SPHERE,

    COMMAND_LE_END
};

class CLevelMain: 
    public TUI
{
	typedef TUI inherited;
    
    virtual void 	RealUpdateScene			();
    virtual void 	RealQuit				();

    virtual void	BuildDefaultLayout		(unsigned int DockSpaceId) override; // Infernis

public:
    C3DCursor*   	m_Cursor;
    xr_task_group LoaderEvent;

    // Infernis: work that creates or releases Direct3D resources (the builds, Recalculate Portals) runs on the main
    // thread between frames. IX-Ray ran it on LoaderEvent's thread while the main thread drew the viewport; the
    // editor's D3D9 device is not multithreaded, and Make All (Compile\Build) died in its LOD and shader steps.
    // While a job runs, a window shows its progress (TUI::BusyBegin), titled with the job's name.
    xr_vector<std::pair<std::function<void()>, xr_string>> m_BetweenFrames;
    void			RunBetweenFrames		(std::function<void()> Job, const char* Title)
    {
        m_BetweenFrames.emplace_back(std::move(Job), Title);
    }
    void			RunPendingBetweenFrames	()
    {
        auto Jobs = std::move(m_BetweenFrames);
        m_BetweenFrames.clear();
        for (auto& [Job, Title] : Jobs)
        {
            BusyBegin(Title.c_str());
            Job();
            BusyEnd();
        }
    }

public:
    				CLevelMain 				();
    virtual 		~CLevelMain				();


    virtual LPSTR	GetCaption				();

    virtual void 	ResetStatus				();
    virtual void 	SetStatus				(const char* s, bool bOutLog=true);
    virtual void	ProgressDraw			();

    virtual const char*	EditorName				(){return "level";}
    virtual const char*	EditorDesc				(){return "Level Editor";}

    void 			ShowContextMenu			(int cls);
	bool 			PickGround				(Fvector& hitpoint, const Fvector& start, const Fvector& direction, int bSnap=1, Fvector* hitnormal=0);
	bool 			SelectionFrustum		(CFrustum& frustum);

    virtual bool 	ApplyShortCut			(DWORD Key, TShiftState Shift);
    virtual bool 	ApplyGlobalShortCut		(DWORD Key, TShiftState Shift);

    // commands
	virtual	void	RegisterCommands		(); 

    virtual void	SaveSettings			(nlohmann::json&);
    virtual void	LoadSettings			(nlohmann::json&);
    virtual Ivector2 GetRenderMousePosition()const;
    virtual void OnDrawUI();
    virtual bool  KeyDown(WORD Key, TShiftState Shift) override;
    virtual void	OnStats(CGameFont* font);

    virtual bool IsPlayInEditor();
private:
};    
extern CLevelMain*	LUI;