#include "stdafx.h"
#include "UIEditLibrary.h"
#include "imgui_internal.h"

#include "xrEUI/IconsFontAwesome6.h"

#include "xrECore/Editor/Library.h"
#include "xrECore/Editor/ExportObjectOGF.h"
#include "xrECore/Editor/ImageManager.h"
#include <thread>

static FS_FileSet modif_map;
UIEditLibrary* UIEditLibrary::Form = nullptr;

static void ViewportFocusCallback()
{
	LUI->EndEState(esEditScene);
	LUI->BeginEState(esEditLibrary);
}

UIEditLibrary::UIEditLibrary()
{
	m_ObjectList = new UIItemListForm();
	InitObjects();
	m_ObjectList->SetOnItemFocusedEvent({this, &UIEditLibrary::OnItemFocused});
	m_ObjectList->SetOnItemUnfocusedEvent({this, &UIEditLibrary::OnItemUnfocused});
	m_ObjectList->m_Flags.set(UIItemListForm::fMultiSelect, true);

	InternalProps = new UIPropertiesForm();
	PreviewProps = new UIPropertiesForm();
	PreviewProps->DisableSearch(true);

	m_Preview = ((CLevelPreferences*)(EPrefs))->PreviewRenderLibrary;
	m_SelectLods = false;
	m_RealTexture = nullptr;

	View.OnFocusCallback = (xr_delegate<void()>)ViewportFocusCallback;

	SearchList.SetOnItemFocusedEvent({this, &UIEditLibrary::OnItemFocused});
	SearchList.SetOnItemUnfocusedEvent({this, &UIEditLibrary::OnItemUnfocused});
}

void UIEditLibrary::OnItemFocused(ListItem* item)
{
	m_RealTexture = nullptr;
	PreviewProps->ClearProperties();
	m_Current = nullptr;

	if (item)
	{
		PropItemVec Info;

		m_Current = item->Key();
		EObjectThumbnail* m_Thm = (EObjectThumbnail*)ImageLib.CreateThumbnail(m_Current, EImageThumbnail::ETObject);

		if (m_Thm && m_Thm->_FaceCount() != 0 && m_Thm->_VertexCount() != 0)
		{
			IRHISurface* Surface = nullptr;
			m_Thm->Update(Surface);

			m_RealTexture = new CTexture();
			m_RealTexture->surface_set(Surface ? Surface->GetD3D() : nullptr);
			Surface->Release();

			m_Thm->FillInfo(Info);
			PreviewProps->AssignItems(Info);
		}
		else
		{
			PHelper().CreateCaption(Info, "Faces", "THM not found");
			PHelper().CreateCaption(Info, "Vertexes", "THM not found");
			PreviewProps->AssignItems(Info);
		}

		if (m_Preview)
		{
			FocusedItems = ActualItemList().m_SelectedItems;
			SelectionToReference(&FocusedItems);
		}

		if (bShowProps)
			OnPropertiesClick();
	}
	else
	{
		bShowProps = false;
	}

	UI->RedrawScene();
}

void UIEditLibrary::OnItemUnfocused(ListItem* item)
{
	if (!m_Preview)
		return;

	if (item != nullptr)
	{
		auto Iter = std::find(FocusedItems.begin(), FocusedItems.end(), item);
		
		if (Iter != FocusedItems.end())
		{
			FocusedItems.erase(Iter);
			SelectionToReference(&FocusedItems);
		}
	}
}

UIEditLibrary::~UIEditLibrary() 
{
	xr_delete(PreviewProps);
	xr_delete(InternalProps);
}

void UIEditLibrary::InitObjects()
{
	ListItemsVec items;
	FS_FileSet lst;

	if (Lib.GetObjects(lst))
	{
		for (const FS_File& File : lst)
		{
			LHelper().CreateItem(items, File.name.c_str(), 0, ListItem::flDrawThumbnail, 0);
		}
	}

	m_ObjectList->AssignItems(items);
}

void UIEditLibrary::Update()
{
	if (!Form)
		return;

	if (!Form->IsClosed())
		Form->Draw();
	else
		Close();
}

void UIEditLibrary::Show()
{
	UI->BeginEState(esEditLibrary);

	bool NeedToPush = false;

	if (!Form)
	{
		Form = new UIEditLibrary();
		NeedToPush = true;
	}
	else
	{
		NeedToPush = !Form->bOpen;
		Form->bOpen = true;
	}

	if (NeedToPush)
	{
		UI->Push(Form, false);
		modif_map.clear();
	}
}

void UIEditLibrary::MakeLODs(const SharedStrVec& Objects)
{
	Show();
	const bool Preview = Form->m_Preview;
	Form->m_Preview = true; // the LOD is rendered from the library's preview of the object
	Form->GenerateLODNow(Objects, true);
	Form->m_Preview = Preview;
	Close();
}

void UIEditLibrary::Close()
{
	UI->EndEState(esEditLibrary);
	Form->bOpen = false;
}

void UIEditLibrary::DrawObjects()
{
	ImGui::BeginChild("Object List");

	// Поиск
	string256 buf;
	xr_strcpy(buf, SearchQuery.c_str());
	ImGui::SetNextItemWidth(-1);
	if (ImGui::InputTextWithHint("##value", "Search...", buf, sizeof(buf)))
	{
		SearchQuery = buf;

		if (SearchQuery.empty())
		{
			SearchList.ClearList();
		}
		else
		{
			ListItemsVec Filtered;
			for (ListItem* Item : m_ObjectList->GetItems())
			{
				if (strstr(Item->Key(), SearchQuery.c_str()))
				{
					ListItem* CopyItem = new ListItem(Item->Type());
					*CopyItem = *Item;
					Filtered.push_back(CopyItem);
				}
			}
			SearchList.AssignItems(Filtered, nullptr, true, false);
		}
	}

	if (GUIManager->SearchIcon)
	{
		ImVec2 IconSize = { 12,12 };

		ImGui::SameLine();
		ImVec2 cursorPos = ImGui::GetCursorPos();
		ImGui::SetCursorPos(ImVec2(cursorPos.x - IconSize.x - 10.f, 1 + cursorPos.y + (IconSize.y / 4)));

		ImGui::Image(GUIManager->SearchIcon, IconSize);
	}
	ImGui::Separator();

	ActualItemList().Draw();

	ImGui::Separator();
	ImGui::EndChild();

	if (ImGui::IsItemHovered())
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
}

// The LOD texture's name of an object: lod_<its path with underscores>
static xr_string LODTextureName(CEditableObject* O)
{
	xr_string tex_name = EFS.ChangeFileExt(O->GetName(), "");
	string_path tmp;
	xr_strcpy(tmp, tex_name.c_str());
	_ChangeSymbol(tmp, '\\', '_');
	tex_name = xr_string("lod_") + tmp;
	return ImageLib.UpdateFileName(tex_name);
}

// Infernis: Make LOD in steps across frames, with a progress window on top. Each object: its eight views rendered on
// the main thread between frames (the library's preview), its normals and hemisphere ray-traced on a worker (in
// parallel inside), then its textures saved on the main thread; meanwhile the editor keeps drawing.
namespace
{
	struct LODJob
	{
		SharedStrVec Names;
		bool HighQuality = true;
		size_t Next = 0;					// the next object to start; the current one is Names[Next - 1]
		u32 Made = 0;
		CEditableObject* Object = nullptr;	// the object being traced (a library reference of the job's own)
		bool UsingLOD = false;
		xr_string TexName;
		std::unique_ptr<SLODBuild> Build;
		std::thread Worker;
		std::atomic<bool> Done{false};
		bool Cancelled = false;
		bool PreviewWas = false;
		bool PushedState = false;	// the job put the editor in the library's state (and takes it out at the end)
		CTimer Timer;

		~LODJob()
		{
			if (Worker.joinable()) // (the editor closed during a job)
			{
				Build->cancel = true;
				Worker.join();
			}
		}
	};
	std::unique_ptr<LODJob> GLODJob;

	class UILODProgressForm : public IEditorWnd
	{
	public:
		void Draw() override
		{
			ImGui::SetNextWindowSizeConstraints(ImVec2(460, 0), ImVec2(460, FLT_MAX)); // (the height fits the content)
			if (!GLODJob)
			{
				// the job ended: the modal leaves ImGui's popup stack too (it is not enough to stop drawing it)
				if (ImGui::BeginPopupModal("Making LODs", nullptr, ImGuiWindowFlags_AlwaysAutoResize, true))
				{
					ImGui::CloseCurrentPopup();
					ImGui::EndPopup();
				}
				bOpen = false;
				return;
			}
			LODJob& Job = *GLODJob;
			if (ImGui::BeginPopupModal("Making LODs", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize, true))
			{
				const u32 Count = u32(Job.Names.size());
				const u32 Current = std::max<u32>(1, u32(Job.Next));
				ImGui::Text("Object %u of %u", Current, Count);
				ImGui::TextUnformatted(Job.Names[Current - 1].c_str());
				const float ObjectDone = Job.Build && Job.Build->rows_total ?
					float(Job.Build->rows_done) / float(Job.Build->rows_total) : 0.f;
				ImGui::ProgressBar(ObjectDone, ImVec2(-1, 0));
				string64 Overlay;
				xr_sprintf(Overlay, "%u of %u objects, %.0f s", Current - 1, Count, Job.Timer.GetElapsed_sec());
				ImGui::ProgressBar((float(Current - 1) + ObjectDone) / float(Count), ImVec2(-1, 0), Overlay);
				if (Job.Cancelled)
					ImGui::TextUnformatted("Cancelling...");
				else if (ImGui::Button("Cancel", ImVec2(-1, 0)))
				{
					Job.Cancelled = true;
					if (Job.Build)
						Job.Build->cancel = true;
				}
				ImGui::EndPopup();
			}
		}
	};
}

bool UIEditLibrary::LODJobRunning() { return GLODJob != nullptr; }

void UIEditLibrary::LODJobStop()
{
	if (!GLODJob)
		return;
	GLODJob->Cancelled = true;
	if (GLODJob->Build)
		GLODJob->Build->cancel = true;
	while (GLODJob)
	{
		if (GLODJob->Object && !GLODJob->Done)
			std::this_thread::yield();
		else
			LODJobUpdate(); // (the cancelled job releases its object and ends)
	}
}

void UIEditLibrary::StartLODs(const SharedStrVec& Objects)
{
	Show();
	Form->GenerateLOD(Objects, true);
}

void UIEditLibrary::GenerateLOD(const SharedStrVec& props, bool bHighQuality)
{
	if (GLODJob)
	{
		ELog.Msg(mtError, "! Making LODs: a job is already running (%u objects not started).", u32(props.size()));
		return;
	}
	if (props.empty())
		return;
	GLODJob = std::make_unique<LODJob>();
	GLODJob->Names = props;
	GLODJob->HighQuality = bHighQuality;
	GLODJob->PreviewWas = m_Preview;
	GLODJob->Timer.Start();
	m_Preview = true; // the views are rendered from the library's preview of the object
	UI->Push(xr_new<UILODProgressForm>(), true);
}

void UIEditLibrary::LODJobUpdate()
{
	if (!GLODJob)
		return;
	LODJob& Job = *GLODJob;

	// The object being traced: done?
	if (Job.Object)
	{
		if (!Job.Done)
			return;
		Job.Worker.join();
		if (!Job.Cancelled)
		{
			ImageLib.SaveLODTexture(*Job.Build, Job.TexName.c_str(), xr_chrono_to_time_t(std::chrono::system_clock::now()));
			ELog.Msg(mtInformation, "+ LOD for object '%s' successfully created (%.1f s).", Job.Object->GetName(), Job.Build->seconds);
			Job.Made++;
		}
		Job.Object->UnlockCFModels();
		Job.Object->OnDeviceDestroy();
		Job.Object->m_objectFlags.set(CEditableObject::eoUsingLOD, Job.UsingLOD);
		Lib.RemoveEditObject(Job.Object);
		Job.Build.reset();
	}

	// All done, or cancelled
	if (Job.Cancelled || Job.Next >= Job.Names.size())
	{
		if (Job.Cancelled)
			ELog.Msg(mtInformation, "Making LODs cancelled: %u of %u made.", Job.Made, u32(Job.Names.size()));
		else
			ELog.Msg(mtInformation, "+ '%u' LOD's successfully created (%.0f s).", Job.Made, Job.Timer.GetElapsed_sec());
		if (Form)
			Form->m_Preview = Job.PreviewWas;
		if (Job.PushedState)
			UI->EndEState(esEditLibrary);
		GLODJob.reset(); // (the progress window closes on its next frame)
		return;
	}

	// The next object: its views here (between frames), its tracing on a worker
	const shared_str Name = Job.Names[Job.Next++];
	if (!Form || !Form->bOpen)
		Show();
	if (UI->GetEState() != esEditLibrary && !Job.PushedState)
	{
		UI->BeginEState(esEditLibrary);
		Job.PushedState = true;
	}
	Form->ChangeReference(SharedStrVec{Name});
	CEditableObject* O = Form->m_pEditObjects.size() == 1 ? Form->m_pEditObjects[0]->GetReference() : nullptr;
	if (!O || !O->IsMUStatic())
	{
		ELog.Msg(mtError, "! Can't create LOD texture from non 'Multiple Usage' object '%s'.", Name.c_str());
		return;
	}
	Job.Object = Lib.CreateEditObject(Name.c_str()); // held while traced: the library may not unload it meanwhile
	Job.UsingLOD = Job.Object->m_objectFlags.is(CEditableObject::eoUsingLOD);
	Job.Object->m_objectFlags.set(CEditableObject::eoUsingLOD, false);
	Job.TexName = LODTextureName(Job.Object);

	Job.Build = std::make_unique<SLODBuild>();
	Job.Build->object = Job.Object;
	Job.Build->quality = Job.HighQuality ? 4 /*7*/ : 1;
	ImageLib.CreateLODCapture(*Job.Build);
	Job.Object->LockCFModels(); // (an eviction meanwhile must leave the models the worker traces)
	Job.Done = false;
	Job.Worker = std::thread([&Job]()
	{
		ImageLib.CreateLODCompute(*Job.Build);
		Job.Done = true;
	});
}

// Make LOD on this thread, the editor waiting (the unattended -make_lods, which the build after it needs done)
void UIEditLibrary::GenerateLODNow(const SharedStrVec& props, bool bHighQuality)
{
	u32 lodsCnt = 0;
	SPBItem* pb = UI->ProgressStart(props.size(), "Making LOD");

	for (const shared_str& str : props)
	{
		SharedStrVec reference;
		reference.push_back(str);
		ChangeReference(reference);   // select item

		R_ASSERT(m_pEditObjects.size() == 1);
		CSceneObject* SO = m_pEditObjects[0];
		CEditableObject* O = SO->GetReference();

		if (O && O->IsMUStatic())
		{
			pb->Inc(O->GetName());
			bool bLod = O->m_objectFlags.is(CEditableObject::eoUsingLOD);
			O->m_objectFlags.set(CEditableObject::eoUsingLOD, false);
			const xr_string tex_name = LODTextureName(O);
			ImageLib.CreateLODTexture(O, tex_name.c_str(), LOD_IMAGE_SIZE, LOD_IMAGE_SIZE, LOD_SAMPLE_COUNT, xr_chrono_to_time_t(std::chrono::system_clock::now()), bHighQuality ? 4 /*7*/ : 1);
			O->OnDeviceDestroy();
			O->m_objectFlags.set(CEditableObject::eoUsingLOD, bLod);
			ELog.Msg(mtInformation, "+ LOD for object '%s' successfully created.", O->GetName());
			lodsCnt++;
		}
		else
		{
			ELog.Msg(mtError, "! Can't create LOD texture from non 'Multiple Usage' object '%s'.", SO->RefName());
		}

		if (UI->NeedAbort())
			break;
	}

	UI->ProgressEnd(pb);

	if (lodsCnt)
		ELog.DlgMsg(mtInformation, "+ '%u' LOD's succesfully created.", lodsCnt);
}

bool UIEditLibrary::MakeObjectThumbnail(const shared_str& Name)
{
	ChangeReference(SharedStrVec{ Name });
	CSceneObject* SO = m_pEditObjects.size() == 1 ? m_pEditObjects[0] : nullptr;
	CEditableObject* O = SO ? SO->GetReference() : nullptr;
	if (!O || !O->GetBox().is_valid())
	{
		Msg("! Thumbnail: cannot load object '%s'", Name.c_str());
		return false;
	}
	// (the object's own box, where the preview puts it: the scene object's box is empty until it has run a frame)
	Fbox Box = O->GetBox();
	Box.xform(SO->_Transform());

	// a camera in front, to the right and above, framing the object's bounding sphere (60 degrees)
	Fvector Center, Dir, Up, Pos;
	Box.getcenter(Center);
	const float Radius = std::max(Box.getradius(), 0.05f);
	const float Fov = deg2rad(60.f);
	const float Distance = Radius / std::sin(Fov * 0.5f) * 1.05f;
	Dir.setHP(deg2rad(-135.f), deg2rad(-25.f));
	Up.set(0.f, 1.f, 0.f);
	Pos.mad(Center, Dir, -Distance);
	Fmatrix View, Project;
	View.build_camera_dir(Pos, Dir, Up);
	Project.build_projection(Fov, 1.f, std::max(Distance - Radius * 1.5f, 0.02f), Distance + Radius * 1.5f);

	Fmatrix SaveProject = EDevice->mProject, SaveView = EDevice->mView, SaveFull = EDevice->mFullTransform;
	// unlit, as Make LOD renders its views (CreateLODSamples): the scene's lights are not the object's (and with no
	// level there are none: the object came out black on black), on a grey background
	const Flags32 SaveFlags = psDeviceFlags;
	const u32 SaveFill = EDevice->dwFillMode, SaveShade = EDevice->dwShadeMode, SaveClear = EPrefs->scene_clear_color;
	psDeviceFlags.zero();
	psDeviceFlags.set(rsFilterLinear, true);
	EDevice->dwFillMode = D3DFILL_SOLID;
	EDevice->dwShadeMode = D3DSHADE_GOURAUD;
	EPrefs->scene_clear_color = 0x00505050;
	RCache.set_xform_project(Project);
	RCache.set_xform_view(View);
	EDevice->mFullTransform.mul(Project, View);

	U32Vec Pixels;
	const u32 Size = 256;
	const bool Made = EDevice->MakeScreenshot(Pixels, Size, Size);

	psDeviceFlags = SaveFlags;
	EDevice->dwFillMode = SaveFill;
	EDevice->dwShadeMode = SaveShade;
	EPrefs->scene_clear_color = SaveClear;
	RCache.set_xform_view(SaveView);
	RCache.set_xform_project(SaveProject);
	EDevice->mFullTransform = SaveFull;
	::Render->ViewBase.CreateFromMatrix(SaveFull, FRUSTUM_P_ALL);

	if (!Made)
	{
		Msg("! Thumbnail: cannot render object '%s'", Name.c_str());
		return false;
	}
	// opaque: the capture keeps the clear colour's alpha (0), and the browser draws thumbnails with their alpha
	u32 Drawn = 0;
	for (u32& Pixel : Pixels)
	{
		Drawn += (Pixel & 0x00ffffff) != (Pixels[0] & 0x00ffffff);
		Pixel |= 0xff000000;
	}
	if (!Drawn)
		Msg("! Thumbnail: object '%s' rendered nothing (its thumbnail is the background alone)", Name.c_str());
	string_path ObjectFile, ThmFile;
	FS.update_path(ObjectFile, _objects_, ChangeFileExt(Name.c_str(), ".object").c_str());
	FS.update_path(ThmFile, _objects_, ChangeFileExt(Name.c_str(), ".thm").c_str()); // (Save takes it as it is)
	EObjectThumbnail Thumbnail(ThmFile, false);
	Thumbnail.CreateFromData(Pixels.data(), Size, Size, O->GetFaceCount(), O->GetVertexCount());
	Thumbnail.Save(FS.get_file_age(ObjectFile));
	O->OnDeviceDestroy(); // (its textures and buffers: the next objects need the memory)
	return true;
}

void UIEditLibrary::MakeMissingThumbnails()
{
	FS_FileSet Objects;
	SharedStrVec Missing;
	if (Lib.GetObjects(Objects))
	{
		for (const FS_File& File : Objects)
		{
			string_path Thm;
			FS.update_path(Thm, _objects_, ChangeFileExt(File.name.c_str(), ".thm").c_str());
			if (!FS.TryLoad(Thm))
				Missing.push_back(File.name.c_str());
		}
	}
	if (Missing.empty())
	{
		ELog.DlgMsg(mtInformation, "Every object has a thumbnail.");
		return;
	}

	// (the library as it was: started from its own button, it stays open with the objects it previewed)
	const bool WasOpen = Form && Form->bOpen;
	SharedStrVec Previewed;
	if (WasOpen)
		for (CSceneObject* Object : Form->m_pEditObjects)
			Previewed.push_back(Object->RefName());
	Show();
	const bool Preview = Form->m_Preview;
	Form->m_Preview = true; // rendered from the library's preview of the object
	u32 Made = 0;
	SPBItem* Progress = UI->ProgressStart(float(Missing.size()), "Making thumbnails");
	for (const shared_str& Name : Missing)
	{
		Progress->Inc(Name.c_str());
		Made += Form->MakeObjectThumbnail(Name) ? 1 : 0;
		if (UI->NeedAbort())
			break;
	}
	UI->ProgressEnd(Progress);
	Form->ChangeReference(Previewed);
	Form->m_Preview = Preview;
	if (WasOpen)
		UI->EndEState(esEditLibrary); // (Show's state only: the window stays)
	else
		Close();
	ELog.DlgMsg(Made == Missing.size() ? mtInformation : mtError, "Thumbnails made: %u of %u objects without one%s",
		Made, u32(Missing.size()), Made == Missing.size() ? "." : " (see the log).");
}

static xr_task_group LODTask;
void UIEditLibrary::MakeLOD(bool bHighQuality)
{
	int res = ELog.DlgMsg(mtConfirmation, TMsgDlgButtons() | mbYes | mbNo | mbCancel, "Do you want to select multiple objects?");

	if (res == mrCancel)
		return;

	if (res == mrNo)
	{
		SharedStrVec sel_items;
		for (ListItem* ListItem : ActualItemList().m_SelectedItems)
		{
			sel_items.push_back(ListItem->Key());
		}

		//LODTask.wait();
		//LODTask.run
		//(
		//	[this, sel_items, bHighQuality]()
			{
				GenerateLOD(sel_items, bHighQuality);
			}
		//);

		return;
	}

	UIChooseForm::SelectItem(smObject, 512, 0);
	m_SelectLods = true;
	m_HighQualityLod = true;
}

void UIEditLibrary::OnMakeThmClick()
{
	for (ListItem* item : ActualItemList().m_SelectedItems)
	{
		CEditableObject* obj = Lib.CreateEditObject(item->Key());

		if (obj && m_Preview)
		{
			string_path fn;
			FS.update_path(fn, _objects_, ChangeFileExt(obj->GetName(), ".thm").c_str());

			if (ImageLib.CreateOBJThumbnail(fn, obj, obj->Version()))
				ELog.Msg(mtInformation, "+ Thumbnail successfully created.");
		}
		else
		{
			ELog.DlgMsg(mtError, "& Can't create thumbnail. Set preview mode.");
		}

		Lib.RemoveEditObject(obj);
	}
}

void UIEditLibrary::OnPropertiesClick()
{
	GetPropertyWnd()->ClearProperties();
	PropItemVec Info;
	bShowProps = true;

	const xr_string InitTex = "texture_";
	for (ListItem* ListItem : ActualItemList().m_SelectedItems)
	{
		CSceneObject* SO = new CSceneObject(nullptr, nullptr);
		SO->SetReference(ListItem->Key());
		CEditableObject* NE = SO->GetReference();

		NE->FillBasicProps("", Info);

		for (SurfaceIt it = NE->m_Surfaces.begin(); it != NE->m_Surfaces.end(); it++)
		{
			AnsiString	pref = AnsiString("Surfaces\\") + (*it)->_Name();
			PropValue* V = PHelper().CreateCaption(Info, pref.c_str(), "");
			V->tag = (int)*it;
			NE->FillSurfaceProps(*it, pref.c_str(), Info);
		}

		xr_delete(SO);
	}

	GetPropertyWnd()->AssignItems(Info);
	GetPropertyWnd()->SetModifiedEvent(OnModified);
}

void UIEditLibrary::DrawRightBar()
{
	if (ImGui::BeginChild("Right", ImVec2(0, 0)))
	{
		ImGui::Image(m_RealTexture ? m_RealTexture->get_surface_noref() : EDevice->texture_null->get_surface_noref(), ImVec2(200, 200));

		PreviewProps->Draw();

		shared_str IconEye = UseWorldPropWnd ? ICON_FA_EYE"##" : ICON_FA_EYE_SLASH"##";

		if (ImGui::Button(*IconEye, ImVec2(25, 0)))
		{
			UseWorldPropWnd = !UseWorldPropWnd;

			if (UseWorldPropWnd)
			{
				OnPropertiesClick();
			}
		}
		if (UseWorldPropWnd)
		{
			bShowProps = true;
		}

		if (ImGui::IsItemHovered())
		{
			ImGui::SetTooltip
			(
				UseWorldPropWnd
				? "Currently using the shared properties window\nClick to switch to the internal properties window"
				: "Currently using the internal properties window\nClick to switch to the shared properties window"
			);
		}
		ImGui::SameLine();

		if (ImGui::Button("Properties", ImVec2(-1, 0)))
		{
			OnPropertiesClick();
		}

		if (ImGui::IsItemHovered())
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

		// Make Thumbnail & Lod
		{
			bool enableMakeThumbnailAndLod = !ActualItemList().m_SelectedItems.empty() && m_Preview;

			if (!enableMakeThumbnailAndLod)
			{
				ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
				ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
			}

			if (ImGui::Button("Make Thumbnail", ImVec2(-1, 0)))
			{
				UI->RedrawScene(false);

				UI->CommandList[TUI::ECommandListID::CurrentFrame].push_back([this]
				{
					UI->ViewID = View.ViewportID;
					View.OnFocusCallback();
				});
				
				UI->CommandList[TUI::ECommandListID::NextFrame].push_back([this]
				{
					OnMakeThmClick();

					for (auto Item : ActualItemList().m_SelectedItems)
					{
						OnItemFocused(Item);
					}
				});
			}
			if (ImGui::IsItemHovered())
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

			ImGui::Text("Make LOD:");
			ImGui::SameLine();

			if (ImGui::Button("HQ", ImVec2(25, 0)))
				MakeLOD(true);
			if (ImGui::IsItemHovered())
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

			ImGui::SameLine();

			if (ImGui::Button("LQ", ImVec2(25, 0)))
				MakeLOD(false);
			if (ImGui::IsItemHovered())
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

			if (!enableMakeThumbnailAndLod)
			{
				ImGui::PopItemFlag();
				ImGui::PopStyleVar();
			}
		}

		// Infernis: every object without a thumbnail, between frames with the progress window
		if (ImGui::Button("Make Missing Thumbnails", ImVec2(-1, 0)))
			LUI->RunBetweenFrames([]() { UIEditLibrary::MakeMissingThumbnails(); }, "Make Missing Thumbnails");
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("A thumbnail for every library object that has none (the content browser's previews)");

		if (ImGui::Checkbox("Preview", &m_Preview))
		{
			((CLevelPreferences*)(EPrefs))->PreviewRenderLibrary = m_Preview;
			OnPreviewClick();
		}

		ImGui::SameLine();

		if (ImGui::Checkbox("Dropper", &m_Dropper))
			PickSurface();

		if (ImGui::IsItemHovered())
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		if (ImGui::Button("Remove Object", ImVec2(-1, 0)))
		{
			ActualItemList().RemoveSelectItem();
		}
		
		if (ImGui::IsItemHovered())
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		if (ImGui::Button("Import Object", ImVec2(-1, 0)))
		{
			ImportClick();
		}

		if (ImGui::IsItemHovered())
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		if (ImGui::Button("Export OBJ", ImVec2(-1, 0)))
		{
			ExportObj();
		}

		if (!IsModify)
		{
			ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
			ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
			RenderSaveButton();
			ImGui::PopItemFlag();
			ImGui::PopStyleVar();
		}
		else
		{
			RenderSaveButton();
		}

		if (ImGui::IsItemHovered())
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

		if (ImGui::Button("Close", ImVec2(-1, 0)))
			Close();
		if (ImGui::IsItemHovered())
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
	}
	ImGui::EndChild();

	if (m_SelectLods)
	{
		bool Changed = false;
		SStringVec lst;

		if (UIChooseForm::GetResult(Changed, lst))
		{
			if (Changed)
			{
				SharedStrVec selItems;

				for (const xr_string& xrStr : lst)
					selItems.push_back(xrStr.c_str());

				GenerateLOD(selItems, m_HighQualityLod);
			}

			m_SelectLods = false;
		}

		UIChooseForm::Update();
	}
}

void UIEditLibrary::RenderSaveButton()
{
	if (ImGui::Button("Save", ImVec2(-1, 0)))
	{
		SharedStrVec sel_strings;
		ChangeReference(sel_strings);
		Lib.Save(&modif_map);
		modif_map.clear();
		RefreshSelected();
		IsModify = false;
	}
}

void UIEditLibrary::OnPreviewClick()
{
	RefreshSelected();
}

void UIEditLibrary::RefreshSelected()
{
	bool mt = false;

	if (m_Preview)
	{
		if (!ActualItemList().m_SelectedItems.empty())
		{
			ListItemsVec vec;
			for (ListItem* ListItem : ActualItemList().m_SelectedItems)
			{
				vec.push_back(ListItem);
			}
			mt = SelectionToReference(&vec);
		}
		else
			mt = SelectionToReference(nullptr);
	}

	UI->RedrawScene();
}

void UIEditLibrary::PickSurface()
{
	if (m_Dropper)
	{
		View.OnClickCallback.bind(this, &UIEditLibrary::PickCallback);
		return;
	}

	View.OnClickCallback.clear();
}

void UIEditLibrary::PickCallback()
{
	Fvector StartDir;
	Fvector StartPos;

	UIPropertiesItem* Itm = GetPropertyWnd()->FindPropItem(PrevClick.c_str());
	if (Itm != nullptr)
	{
		Itm->SetUnselect();
	}

	UI->CurrentView().m_Camera.MouseRayFromPoint(StartPos, StartDir, View.GetMousePos());

	for (CSceneObject* Obj : m_pEditObjects)
	{
		float dis = UI->ZFar();
		SRayPickInfo pinf;
		pinf.IsForcePickup = true;

		Obj->RayPick(dis, StartPos, StartDir, &pinf);

		if (pinf.e_mesh == nullptr)
			continue;

		CSurface* surf = pinf.e_mesh->GetSurfaceByFaceID(pinf.inf.id);
		PrevClick = AnsiString("Surfaces\\") + AnsiString(surf->_Name());

		UIPropertiesItem* Itm = GetPropertyWnd()->FindPropItem(PrevClick.c_str());
		
		if (Itm == nullptr)
			continue;
		
		Itm->SetSelect();
	}
}

bool UIEditLibrary::SelectionToReference(ListItemsVec* props)
{
	SharedStrVec sel_strings;
	ListItemsVec sel_items;

	if (props)
	{
		sel_items = *props;
	}

	ListItemsIt it = sel_items.begin();
	ListItemsIt it_e = sel_items.end();

	for (; it != it_e; ++it)
	{
		ListItem* item = *it;
		sel_strings.push_back(item->Key());
	}
	ChangeReference(sel_strings);
	return sel_strings.size() > 0;
}

void UIEditLibrary::ExportOneOBJ(CEditableObject* EO)
{
	string_path			fn;
	FS.update_path(fn, _import_, EO->m_LibName.c_str());
	CExportObjectOGF 	E(EO);
	CMemoryWriter 		F;
	if (E.ExportAsWavefrontOBJ(F, fn))
	{
		strcat(fn, ".obj");
		F.save_to(fn);
	}
}

void UIEditLibrary::ExportObj()
{
	if (!m_Preview)
	{
		SPBItem* pb = UI->ProgressStart(m_pEditObjects.size(), "Expotring to OBJ");
		CSceneObject* SO = new CSceneObject((LPVOID)0, (LPSTR)0);

		for (ListItem* item : ActualItemList().m_SelectedItems)
		{
			pb->Inc(item->Key());
			SO->SetReference(item->Key());
			CEditableObject* NE = SO->GetReference();
			SO->UpdateTransform();
			if (NE)
			{
				SO->FPosition = NE->t_vPosition;
				SO->FScale = NE->t_vScale;
				SO->FRotation = NE->t_vRotate;

				ExportOneOBJ(NE);
			}
		}

		if (UI->NeedAbort())
			xr_delete(SO);

		UI->ProgressEnd(pb);
	}
	else
	{
		SPBItem* pb = UI->ProgressStart(m_pEditObjects.size(), "Expotring to OBJ");
		for (CSceneObject* SO : m_pEditObjects)
		{
			CEditableObject* O = SO->GetReference();
			pb->Inc(O->GetName());

			if (O)
			{
				ExportOneOBJ(O);
			}

			if (UI->NeedAbort())
				break;
		}
		UI->ProgressEnd(pb);
	}
	ELog.DlgMsg(mtInformation, "Done.");
}

UIPropertiesForm* UIEditLibrary::GetPropertyWnd()
{
	return UseWorldPropWnd ? LTools->GetProperties() : InternalProps;
}

void UIEditLibrary::OnModified()
{
	if (!Form)
		return;

	Form->IsModify = true;

	for (ListItem* Item : Form->ActualItemList().m_SelectedItems)
	{
		CSceneObject* SO = new CSceneObject(nullptr, nullptr);
		SO->SetReference(Item->Key());
		CEditableObject* E = SO->GetReference();
		if (E)
		{
			modif_map.insert(FS_File(E->GetName()));
			E->Modified();
			SO->UpdateTransform();
		}
	}
	UI->RedrawScene();
}

void UIEditLibrary::ChangeReference(const SharedStrVec& items)
{
	for (CSceneObject* Obj : m_pEditObjects)
	{
		xr_delete(Obj);
	}

	m_pEditObjects.clear();

	for (const shared_str& String : items)
	{
		CSceneObject* SO = new CSceneObject((LPVOID)0, (LPSTR)0);
		m_pEditObjects.push_back(SO);
		SO->SetReference(*String);

		CEditableObject* NE = SO->GetReference();
		if (NE)
		{
			SO->FPosition = NE->t_vPosition;
			SO->FScale = NE->t_vScale;
			SO->FRotation = NE->t_vRotate;
		}
		// update transformation
		SO->UpdateTransform();
	}

	ExecCommand(COMMAND_EVICT_OBJECTS);
	ExecCommand(COMMAND_EVICT_TEXTURES);
}

void UIEditLibrary::OnRender()
{
	if (!Form || !Form->bOpen)
	{
		if (UI->GetEState() == EEditorState::esEditLibrary)
		{
			UI->EndEState(EEditorState::esEditLibrary);
		}
		return;
	}
	else if (UI->GetEState() != EEditorState::esEditLibrary)
	{
		UI->BeginEState(EEditorState::esEditLibrary);
	}

	if (!Form->m_Preview)
		return;

	for (auto& it : Form->m_pEditObjects)
	{
		CSceneObject* SO = it;
		CSceneObject* S = SO;

		CEditableObject* O = SO->GetReference();
		if (O)
		{
			S->m_RT_Flags.set(S->flRT_Visible, true);

			if (!S->FPosition.similar(O->t_vPosition))
				S->FPosition = O->t_vPosition;

			if (!S->FRotation.similar(O->t_vRotate))
				S->FRotation = O->t_vRotate;

			if (!S->FScale.similar(O->t_vScale))
				S->FScale = O->t_vScale;

			SO->OnFrame();
			SO->RenderSingle();
		}
	}
}

void UIEditLibrary::Draw()
{
	ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(550, 650));

	// Render child windows
	if (bOpen)
	{
		if (m_Preview)
		{
			View.Draw();
		}

		if (bShowProps && !UseWorldPropWnd)
		{
			if (ImGui::Begin("Objects properties", &bShowProps))
			{
				GetPropertyWnd()->Draw();
			}
			ImGui::End();
		}
	}

	if (!ImGui::Begin("Object Library", &bOpen))
	{
		ImGui::PopStyleVar(1);
		ImGui::End();
		return;
	}

	{
		ImGui::BeginGroup();

		if (ImGui::BeginChild("Left", ImVec2(-220, -ImGui::GetFrameHeight() - 4), true))
			DrawObjects();

		ImGui::EndChild();
		ImGui::SetNextItemWidth(-200);
		ImGui::Text(" Items count: %u", ActualItemList().m_Items.size());
		ImGui::EndGroup();
	}

	ImGui::SameLine();
	DrawRightBar();

	ImGui::PopStyleVar(1);
	ImGui::End();
}

void UIEditLibrary::ImportClick()
{
	xr_string open_nm, save_nm, nm;
	if (EFS.GetOpenName(_import_, open_nm, true))
	{
		// remove selected object
		AStringVec lst;
		_SequenceToList(lst, open_nm.c_str());
		bool bNeedUpdate = false;

		AnsiString folder;
		xr_string m_LastSelection;

		for (AStringIt it = lst.begin(); it != lst.end(); ++it)
		{
			nm = ChangeFileExt(EFS.ExtractFileName((*it).c_str()), "").c_str();
			CEditableObject* O = new CEditableObject(nm.c_str());
			FS.TryLoad((*it).c_str());
			if (O->Load(it->c_str()))
			{
				save_nm = xr_string(FS.get_path(_objects_)->m_Path) + folder.c_str() + EFS.ChangeFileExt(nm, ".object");

				if (FS.exist(save_nm.c_str()))
				{
					if (mrNo == ELog.DlgMsg(mtConfirmation, (mbYes | mbNo), "Object '%s' already exist. Owerwrite it?", nm.c_str()))
					{
						xr_delete(O);
						break;
					}
				}

				O->Save(save_nm.c_str());
				EFS.MarkFile(it->c_str(), true);
				bNeedUpdate = true;
			}
			else
			{
				ELog.DlgMsg(mtError, "Can't load file '%s'.", it->c_str());
			}

			xr_delete(O);

			const char* p = FS.get_path(_objects_)->m_Path;
			if (xr_string_contains(folder, p))
			{
				m_LastSelection = xr_string(folder.c_str() + strlen(p)) + nm;
				xr_strlwr(m_LastSelection);
			}
			else
			{
				m_LastSelection = xr_string(folder.c_str()) + nm;
			}
		}
		if (bNeedUpdate)
		{
			Lib.CleanLibrary();
			InitObjects();
		}
	}
}