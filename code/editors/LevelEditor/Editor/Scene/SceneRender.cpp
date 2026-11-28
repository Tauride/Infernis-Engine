#include "stdafx.h"


#define RENDER_OBJECT(P,B)\
{\
    (N->val)->Render(P,B);\
}
    
void  object_Normal_0(EScene::mapObject_Node *N)	 {RENDER_OBJECT(0,false); }
void  object_Normal_1(EScene::mapObject_Node *N)	 {RENDER_OBJECT(1,false); }
void  object_Normal_2(EScene::mapObject_Node *N)	 {RENDER_OBJECT(2,false); }
void  object_Normal_3(EScene::mapObject_Node *N)	 {RENDER_OBJECT(3,false); }
void  object_StrictB2F_0(EScene::mapObject_Node *N){RENDER_OBJECT(0,true);}
void  object_StrictB2F_1(EScene::mapObject_Node *N){RENDER_OBJECT(1,true);}
void  object_StrictB2F_2(EScene::mapObject_Node *N){RENDER_OBJECT(2,true);}
void  object_StrictB2F_3(EScene::mapObject_Node *N){RENDER_OBJECT(3,true);}

// Infernis: a tool's render error is logged with its exception code, address and stack (the first few times): the
// filter runs before the stack unwinds, so the stack shows where it happened. IX-Ray's catch (...) gave only the
// tool's name. The editor keeps running, as before.
static LONG LogToolRenderError(EXCEPTION_POINTERS* E, const char* Tool)
{
	static int Logged = 0;
	if (Logged < 3)
	{
		++Logged;
		Msg("! Render error in tool '%s': exception 0x%08X at 0x%p", Tool, E->ExceptionRecord->ExceptionCode,
			E->ExceptionRecord->ExceptionAddress);
		LogStackTrace("! stack of the render error:");
	}
	return EXCEPTION_EXECUTE_HANDLER;
}

static bool RenderToolRoot(ESceneToolBase* Tool, int Priority, bool StrictB2F)
{
	__try
	{
		Tool->OnRenderRoot(Priority, StrictB2F);
		return true;
	}
	__except (LogToolRenderError(GetExceptionInformation(), Tool->ClassName()))
	{
		return false;
	}
}

struct tools_rp_pred
{
    IC bool operator()(ESceneToolBase* x, ESceneToolBase* y) const
    {	return x->RenderPriority()<y->RenderPriority();	}
};

#define DEFINE_MSET_PRED(T,N,I,P)	typedef xr_multiset< T, P > N;		typedef N::iterator I;

DEFINE_MSET_PRED(ESceneToolBase*,SceneMToolsSet,SceneMToolsIt,tools_rp_pred);
DEFINE_MSET_PRED(ESceneCustomOTool*,SceneOToolsSet,SceneOToolsIt,tools_rp_pred);


void EScene::Render( const Fmatrix& camera )
{
	if( !valid() )	return;

//	if( locked() )	return;

    // extract and sort object tools
    SceneOToolsSet object_tools;
    SceneMToolsSet scene_tools;
    {
        SceneToolsMapPairIt t_it 	= m_SceneTools.begin();
        SceneToolsMapPairIt t_end 	= m_SceneTools.end();
        for (; t_it!=t_end; t_it++)
            if (t_it->second){
            	// before render
            	t_it->second->BeforeRender(); 
                // sort tools
                ESceneCustomOTool* mt = smart_cast<ESceneCustomOTool*>(t_it->second);
                if (mt)           	
                    object_tools.insert(mt);
                scene_tools.insert	(t_it->second);
            }
    }

    // insert objects
    for (auto SceneTool : object_tools)
    {
        if (!SceneTool->IsLoaded || !SceneTool->IsVisible())
            continue;

        ObjectList& lst = SceneTool->GetObjects();

        for (CCustomObject* Obj : lst)
        {
            if (Obj->Visible() && Obj->IsRender())
            {
                float distSQ = EDevice->vCameraPosition.distance_to_sqr(Obj->FPosition);
                mapRenderObjects.insertInAnyWay(distSQ, Obj);
            }
        }
    }

	auto RENDER_SCENE_TOOLS = [scene_tools](int P, bool B)
	{
		SceneMToolsIt s_it = scene_tools.begin();
		SceneMToolsIt s_end = scene_tools.end();
		for (; s_it != s_end; s_it++) 
        {
			EDevice->SetShader(B ? EDevice->m_SelectionShader : EDevice->m_WireShader);
			RCache.set_xform_world(Fidentity);
			// Infernis: an unattended run (-frames) lets the error through to the crash handler; otherwise it is
			// logged with its stack (RenderToolRoot)
			if (ELog.Unattended)
			{
				(*s_it)->OnRenderRoot(P, B);
				continue;
			}
			if (!RenderToolRoot(*s_it, P, B))
				ELog.DlgMsg(mtError, "Please notify AlexMX!!! Critical error has occured in render routine!!! [Type B] - Tools: '%s'", (*s_it)->ClassName());
		}
	};;

// priority #0
    // normal
    mapRenderObjects.traverseLR		(object_Normal_0);
    RENDER_SCENE_TOOLS				(0,false);
    FlushDU();
    // alpha
    mapRenderObjects.traverseRL		(object_StrictB2F_0);
    RENDER_SCENE_TOOLS				(0,true);
    FlushDU();

// priority #1
    // normal
    mapRenderObjects.traverseLR		(object_Normal_1);
    RENDER_SCENE_TOOLS				(1,false);
    FlushDU();
    // alpha
    mapRenderObjects.traverseRL		(object_StrictB2F_1);
    RENDER_SCENE_TOOLS				(1,true);
    FlushDU();
// priority #2
    // normal
    mapRenderObjects.traverseLR		(object_Normal_2);
    RENDER_SCENE_TOOLS				(2,false);
    FlushDU();
    // alpha
    mapRenderObjects.traverseRL		(object_StrictB2F_2);
    RENDER_SCENE_TOOLS				(2,true);
    FlushDU();
// priority #3
    // normal
    mapRenderObjects.traverseLR		(object_Normal_3);
    RENDER_SCENE_TOOLS				(3,false);
    FlushDU();
    // alpha
    mapRenderObjects.traverseRL		(object_StrictB2F_3);
    RENDER_SCENE_TOOLS				(3,true);
    FlushDU();

    // render snap
    RenderSnapList			();

    // clear
    mapRenderObjects.clear			();


    SceneMToolsIt s_it 	= scene_tools.begin();
    SceneMToolsIt s_end	= scene_tools.end();
    for (; s_it!=s_end; s_it++) (*s_it)->AfterRender();
}

 
