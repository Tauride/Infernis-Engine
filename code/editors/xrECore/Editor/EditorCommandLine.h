#pragma once
#include "EditorInputScript.h"
// Reads the value after a command-line option ("-shot <file>", "-ogf <model>", "-fsltx <file>"): up to the next
// space, or between double quotes for values with spaces. Truncated to fit Out. Returns false when the option is not
// there.
inline bool ReadCommandLineValue(const char* CmdLine, const char* Option, char* Out, size_t OutSize)
{
    if (!OutSize)
        return false;
    Out[0] = 0;
    const char* Found = CmdLine ? strstr(CmdLine, Option) : nullptr;
    if (!Found)
        return false;
    const char* Value = Found + xr_strlen(Option);
    while (*Value == ' ')
        ++Value;
    const char End = (*Value == '"') ? '"' : ' ';
    if (End == '"')
        ++Value;
    size_t Length = 0;
    while (Value[Length] && Value[Length] != End)
        ++Length;
    if (Length >= OutSize)
        Length = OutSize - 1;
    std::memcpy(Out, Value, Length);
    Out[Length] = 0;
    return Length != 0;
}

template <size_t Size>
bool ReadCommandLineValue(const char* CmdLine, const char* Option, char (&Out)[Size])
{
    return ReadCommandLineValue(CmdLine, Option, Out, Size);
}

// True when the command line has Option as a whole word ("-save" or "\"-save\"", not "-saved" or "pre-save.png").
inline bool HasCommandLineOption(const char* CmdLine, const char* Option)
{
    const auto IsBoundary = [](char c) { return c == 0 || c == ' ' || c == '	' || c == '"'; };
    const size_t Length = xr_strlen(Option);
    for (const char* Found = CmdLine ? strstr(CmdLine, Option) : nullptr; Found; Found = strstr(Found + 1, Option))
    {
        const bool StartsWord = Found == CmdLine || IsBoundary(Found[-1]);
        const bool EndsWord = IsBoundary(Found[Length]);
        if (StartsWord && EndsWord)
            return true;
    }
    return false;
}

// Unattended checks shared by the editors' main loops (Infernis):
//   -frames <n>  close after n frames (drawn even with the pointer outside the window);
//   -shot <file> save the last frame (.png or .bmp);
//   -save        run the Save command on the last frame, without edits (open/save round trips);
//   -camera <x,y,z,h,p>  put the camera there before the first frame (heading and pitch in radians);
//   -camera_spin turn the camera 3 degrees a frame (what changes the view's cached data as a person moving does);
//   -camera_fly <m>  move the camera that many metres a frame along its heading (level, at its height);
//   -input <file>  play a script of mouse input (clicks and drags aimed at UI items by label: see
//                EditorInputScript.h). Starts after -input_after <n> frames (10). Without -frames the run closes a
//                few frames after the script's end; with it, at the frame limit as usual.
// A timed run shows no dialogs: they are logged and answered OK, or Cancel/No for questions (CLog::Unattended).
// Parse before the editor creates its tools and main form, so that dialogs during start-up are covered too.
struct CEditorCheckRun
{
    int FrameLimit = 0;
    int FrameCount = 0;
    string_path ShotPath = "";
    bool SaveAtEnd = false;
    bool CameraSet = false, CameraSpin = false;
    float CameraFly = 0.f;
    Fvector CameraPos = {}, CameraHPB = {};
    CEditorInputScript InputScript;
    string_path InputPath = "";
    int InputAfter = 10;
    bool InputOpenEnded = false; // no -frames: the script's end sets the limit

    void Parse(const char* CmdLine)
    {
        string32 Frames = "";
        if (ReadCommandLineValue(CmdLine, "-frames ", Frames))
            FrameLimit = atoi(Frames);
        ReadCommandLineValue(CmdLine, "-shot ", ShotPath);
        SaveAtEnd = FrameLimit > 0 && HasCommandLineOption(CmdLine, "-save");
        string128 Camera = "";
        if (ReadCommandLineValue(CmdLine, "-camera ", Camera))
            CameraSet = 5 == sscanf(Camera, "%f,%f,%f,%f,%f", &CameraPos.x, &CameraPos.y, &CameraPos.z,
                                    &CameraHPB.x, &CameraHPB.y);
        CameraSpin = HasCommandLineOption(CmdLine, "-camera_spin");
        string32 Fly = "";
        if (ReadCommandLineValue(CmdLine, "-camera_fly ", Fly))
            CameraFly = float(atof(Fly));
        if (ReadCommandLineValue(CmdLine, "-input ", InputPath))
        {
            string32 After = "";
            if (ReadCommandLineValue(CmdLine, "-input_after ", After))
                InputAfter = atoi(After);
            if (FrameLimit <= 0) // (the script is loaded on the first frame: the log and the file system are up then)
            {
                InputOpenEnded = true;
                FrameLimit = 1000000;
            }
        }
        ELog.Unattended = FrameLimit > 0; // dialogs are logged and answered OK/Cancel (ELog.h)
    }

    // Before each frame.
    void BeforeFrame()
    {
        if (FrameLimit <= 0)
            return;
        Device.b_is_Active = true; // the editors only draw while active
        UI->RedrawScene();         // and redraw the scene on request (not through rsRenderRealTime: the preferences save it)
        if (CameraSet && FrameCount == 0)
            UI->CurrentView().m_Camera.Set(CameraHPB, CameraPos);
        if (CameraSpin)
        {
            Fvector HPB = UI->CurrentView().m_Camera.GetHPB();
            HPB.x += PI / 60.f;
            UI->CurrentView().m_Camera.Set(HPB, UI->CurrentView().m_Camera.GetPosition());
        }
        if (CameraFly != 0.f)
        {
            const Fvector& HPB = UI->CurrentView().m_Camera.GetHPB();
            Fvector Pos = UI->CurrentView().m_Camera.GetPosition(), Dir;
            Dir.setHP(HPB.x, 0.f);
            Pos.mad(Dir, CameraFly);
            UI->CurrentView().m_Camera.Set(HPB, Pos);
        }
        if (InputPath[0])
        {
            if (FrameCount == 0 && !InputScript.Load(InputPath))
                InputPath[0] = 0;
            else if (FrameCount >= InputAfter && !InputScript.Update())
                InputPath[0] = 0; // over
            if (!InputPath[0] && InputOpenEnded)
                FrameLimit = FrameCount + 4;
        }
        if (ShotPath[0] && FrameCount == FrameLimit - 1)
            EDevice->RequestScreenshot(ShotPath);
    }

    // After each frame; true when the run is over.
    bool AfterFrame()
    {
        if (FrameLimit <= 0 || ++FrameCount < FrameLimit)
            return false;
        if (SaveAtEnd)
            Msg("* -save: %s", ExecCommand(COMMAND_SAVE) ? "saved" : "FAILED");
        if (EDevice->m_ScreenshotPath[0])
            Msg("! screenshot %s: not saved (no frame was drawn)", EDevice->m_ScreenshotPath);
        return true;
    }
};
