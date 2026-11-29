#pragma once
#include "../../Entry/Puddles/puddle.h"
#include "WetMask.h"

class EScenePuddlesTool: 
	public ESceneCustomOTool
{
	typedef ESceneCustomOTool inherited;
	friend class SceneBuilder;

protected:
	// light control
	int					lcontrol_last_idx;
	RTokenVec			lcontrols;
	void   	OnControlAppendClick		(ButtonValue* sender, bool& bDataModified, bool& bSafe);
	void   	OnControlRenameRemoveClick	(ButtonValue* sender, bool& bDataModified, bool& bSafe);
protected:

	// controls
	virtual void 		CreateControls			();
	virtual void 		RemoveControls			();
public:
						EScenePuddlesTool 	   	();
	virtual        	 	~EScenePuddlesTool		();

	virtual void		Clear					(bool bSpecific=false);

	// definition
	IC const char*			ClassName				(){return "puddles";}
	IC const char*			ClassDesc				(){return "Puddles";}
	IC int				RenderPriority			(){return 11;}

	// IO
	virtual bool   		IsNeedSave				(){return true;}
	// Infernis: the wet mask is saved with the tool
	virtual bool   		LoadStream            	(IReader&);
	virtual bool   		LoadLTX            		(CInifile&);
	virtual void   		SaveStream            	(IWriter&);
	virtual void   		SaveLTX            		(CInifile&, int id);
	//virtual bool		LoadSelection      		(IReader&);
	//virtual void		SaveSelection      		(IWriter&);

	// utils
	virtual bool		Validate				(bool full_build);
	
	virtual void		BeforeRender			();
	virtual void		OnRender				(int priority, bool strictB2F);
	virtual void		AfterRender				();

	// Infernis: the wet mask
	virtual void		OnFrame					();
	virtual void		OnDeviceCreate			();
	virtual void		OnDeviceDestroy			();
	virtual void		OnObjectRemove			(CCustomObject* O, bool bDeleting);
	CWetMask			m_WetMask;

	virtual void 		FillProp				(const char* pref, PropItemVec& items);

	virtual CCustomObject* CreateObject			(LPVOID data, const char* name);
private:
	virtual void OnDrawUI();

	void				OnWetMaskButtonClick	(ButtonValue* sender, bool& bDataModified, bool& bSafe);
	void				OnWetMaskPreviewChange	(PropValue* sender);
};