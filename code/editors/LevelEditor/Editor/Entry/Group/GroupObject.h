#pragma once


class CGroupObject: public CCustomObject
{
    typedef CCustomObject inherited;

    struct SGroupObjectItem
    {
    	CCustomObject*	pObject;
        SGroupObjectItem():pObject(NULL){}

        bool operator == (const CCustomObject* obj){return obj==pObject;}
    };
    typedef xr_list<SGroupObjectItem> ObjectsInGroup;
    ObjectsInGroup		m_ObjectsInGroup;


    bool			LL_AppendObject		(CCustomObject* object);
    bool			AppendObjectLoadCB	(CCustomObject* object);
    shared_str		m_ReferenceName_;
    // Infernis: an open group of an SoC scene (GSC's version 0x0011) names its members, which live in the parts
    // of their own tools; they are attached once the whole scene is loaded (ResolveOpenMembers).
    xr_vector<shared_str> m_OpenMemberNames;
    // Infernis: the link of a group placed from a group file (a template, m_ReferenceName_). A linked group's members
    // are the file's: not editable, and rebuilt from it by a reload. A detached group keeps the reference but is left
    // alone by reloads, and its members can be edited, deleted and added to; Revert rebuilds it from the file.
    bool			m_Detached = false;
	void 			ReferenceChange		(PropValue* sender);
	void   OnFreezeAllClick	(ButtonValue* sender, bool& bModif, bool& bSafe);
    void			ClearInternal			(ObjectsInGroup& v);
public:
    void			Clear1				(){ClearInternal(m_ObjectsInGroup);};
	bool 			UpdateReference		(bool bForceReload);
public:
					CGroupObject	(LPVOID data, const char* name);
	void 			Construct		(LPVOID data);
	virtual 		~CGroupObject	();
    bool			CanUngroup		(bool bMsg);
    void			GroupObjects	(ObjectList& lst);
    void			UngroupObjects	();
    u32				GetObjects		(ObjectList& lst);
    IC int			ObjectInGroupCount(){return m_ObjectsInGroup.size();}
    bool			HasOpenMembers	() const {return !m_OpenMemberNames.empty();}

    // Infernis: the template link (see m_Detached)
    bool			HasReference	() const {return m_ReferenceName_.size()!=0;}
    bool			IsDetached		() const {return m_Detached;}
    void			Detach			();
    bool			Revert			(); // back to the template: members rebuilt from the file, transform kept
    bool			AppendToDetached(CCustomObject* object); // a detached group takes one more member
    // Writes the group as the template file of ref_name (under $groups$, no extension) and links the group to it.
    bool			SaveAsTemplate	(const char* ref_name);
    u32				ResolveOpenMembers();

    bool			SetReference	(const char* nm);
	virtual const char*  RefName			(){return m_ReferenceName_.size()?m_ReferenceName_.c_str():"group";}
	// Infernis: without case, as the files are found (IX-Ray: an exact comparison, which took 'Covers\Bench' and
	// 'covers\bench' for two templates)
	bool    		RefCompare		(const char* nm){return nm && 0==_stricmp(m_ReferenceName_.size()?m_ReferenceName_.c_str():"", nm);}
	void 			SetRefName		(const char* nm);
	void			UpdatePivot		(const char* nm, bool center);
	virtual bool 	GetBox			(Fbox& box) ;
    virtual bool	CanAttach		() {return false;}

    virtual void 	NumSetPosition	(const Fvector& pos);
	virtual void 	NumSetRotation	(const Fvector& rot);
    virtual void 	NumSetScale		(const Fvector& scale);
	virtual void 	MoveTo			(const Fvector& pos, const Fvector& up);
	virtual void 	Move			(Fvector& amount);
	virtual void 	RotateParent	(Fvector& axis, float angle );
	virtual void 	RotateLocal		(Fvector& axis, float angle );
	virtual void 	Scale			(Fvector& amount );

	virtual void 	Render			(int priority, bool strictB2F);

	virtual bool 	RayPick			(float& dist, const Fvector& start,const Fvector& dir, SRayPickInfo* pinf=NULL);
    virtual bool 	FrustumPick		(const CFrustum& frustum);

    virtual void 	OnUpdateTransform();
	virtual void 	OnFrame			();
	virtual void 	Select			(int  flag);

  	virtual bool 		LoadStream			(IReader&);
  	virtual bool 		LoadLTX				(CInifile& ini, const char* sect_name);
	virtual void 		SaveStream			(IWriter&);
  	virtual void 		SaveLTX				(CInifile& ini, const char* sect_name);

    virtual bool	ExportGame		(SExportStreams* data);

    // device dependent routine
	virtual void 	OnDeviceCreate 	();
	virtual void 	OnDeviceDestroy	();

    virtual void    OnShowHint      (AStringVec& dest);
    virtual void 	OnObjectRemove	(const CCustomObject* object);
	virtual void 	OnSceneUpdate	();

	virtual void	FillProp		(const char* pref, PropItemVec& items);
};