#pragma once

class ESceneGroupTool: public ESceneCustomOTool, public pureDrawUI
{
	typedef ESceneCustomOTool inherited;
    xr_string			m_CurrentObject;
    xr_vector<bool>		m_stored_state;
    ObjectIt m_ChooseIt;
    int m_ChooseCnt;
    virtual void OnDrawUI();
protected:
    // controls
    virtual void 		CreateControls			();
	virtual void 		RemoveControls			();
public:
				ESceneGroupTool		        ():ESceneCustomOTool(OBJCLASS_GROUP){;}
	// definition
    IC const char*			ClassName			(){return "group";}
    IC const char*			ClassDesc			(){return "Group";}
    IC int			RenderPriority			(){return 1;}

    virtual void		Clear				(bool bSpecific=false){inherited::Clear(bSpecific);}
    // IO
    virtual int			SaveFileCount		   () const {return 2;}
    virtual bool   		IsNeedSave			(){return inherited::IsNeedSave();}
    virtual bool   		LoadStream           (IReader&);
    virtual bool   		LoadLTX            	 (CInifile&);
    virtual void   		SaveStream           (IWriter&);
	virtual void   		SaveLTX            	 (CInifile&, int id);
    virtual bool		LoadSelection      	 (IReader&);
    virtual void		SaveSelection      	 (IWriter&);

    virtual void 		OnActivate			 ();

    // group function
    void			 UngroupObjects			(bool bUndo=true);
    void 			 GroupObjects			(bool bUndo=true);

    void 			 CenterToGroup			();
    void 			 AlignToObject			();

    void 			 MakeThumbnail			();
    bool 			 MakeTemplateThumbnail	(CGroupObject* group); // Infernis: false when nothing was drawn or saved
    // When set, the next thumbnails are also written there as a picture (.bmp, 512x512): -cover_previews.
    static xr_string s_ThumbnailPicture;

    void 			 SaveSelectedObject		();
    void 			 ReloadRefsSelectedObject();
    // Infernis: templates (group files) and the link of the groups placed from them (CGroupObject::m_Detached)
    CGroupObject*	 SingleSelectedGroup	(bool bMsg);
    void 			 DetachSelected			();
    void 			 RevertSelected			(bool bConfirm=true);
    void 			 AddSelectedToGroup		();
    // The selected group as a template: a new file (bNew, asked for) or its own, then the scene's other linked
    // groups of that template are reloaded. ref_name skips the file dialog and the question (checks).
    bool 			 SaveSelectedAsTemplate	(bool bNew, const char* ref_name=nullptr);
    void 			 ReloadGroups			(ObjectList& groups);
    // Every linked group of the scene is rebuilt from its template (templates changed on disk, by another scene).
    int 			 ReloadAllLinked		();
    int 			 CountLinkedGroups		(const char* ref_name, CGroupObject* except); // of that template, in the scene
    void 			 SetCurrentObject		(const char* nm);

    const char*			 GetCurrentObject		(){return m_CurrentObject.c_str();}

    virtual CCustomObject*      CreateObject			(LPVOID data, const char* name);
    virtual bool 		_RemoveObject			(CCustomObject* object);

};