#include <windows.h>
#include <stdio.h>
#include "gameprofile.h"
#include "smoothscroll.h"
#include "rightscroll.h"
#include "unitcache.h"
#include "framereuse.h"
#include "layerfilter.h"
#include "fastblit.h"
#include "waterfx.h"
#include "profiler.h"

static const GameProfile *g_game;
static bool g_scrollHooked;
static DWORD g_scrollResume;
static bool g_rendering;
static volatile DWORD g_frameStart;
static LONGLONG g_tickStart;
static LONGLONG g_tickDrawFrom;
static LONGLONG g_tickAfter;
static LONGLONG g_lastTickCost;
static bool g_tickMoved;
static FILE *g_camTrace;
static int g_camTraceLines;

static void OpenCamTrace()
{
    char path[MAX_PATH];
    if (!DdrawIniFlag("frametrace") || !BesideExe("camtrace.csv", path, sizeof(path)))
        return;
    g_camTrace = fopen(path, "w");
    if (!g_camTrace)
        return;
    setvbuf(g_camTrace, NULL, _IOFBF, 1 << 20);
    fprintf(g_camTrace, "source,start,end,x,y,moved,divisor,target,reuse\n");
}

static void CamTrace(int source, LONGLONG start, bool moved)
{
    if (!g_camTrace)
        return;
    BYTE *tac = *(BYTE **)g_game->tacticalInstance;
    if (!tac)
        return;
    LARGE_INTEGER end;
    QueryPerformanceCounter(&end);
    fprintf(g_camTrace, "%d,%lld,%lld,%d,%d,%d,%d,%lld,%d\n", source, start, end.QuadPart,
            *(int *)(tac + 0xD64), *(int *)(tac + 0xD68), moved ? 1 : 0,
            PresentClock::g_divisor, PresentClock::g_renderedTarget, FrameReuse::g_lastReason);
    FrameReuse::g_lastReason = -2;
    if (++g_camTraceLines % 1000 == 0)
        fflush(g_camTrace);
}

// Do not dispatch Map input here: that can consume commands or open modal dialogs.
static void DrawCameraFrame(LONGLONG start, LONGLONG target, bool fresh, bool midLogic)
{
    g_rendering = true;
    bool rightMoved = RightScroll::Sample(g_game->mapInstance, g_game->tacticalInstance);
    double drag[2];
    bool dragging = RightScroll::Wanted(g_game->mapInstance, drag);
    LONGLONG drawFrom = 0;
    if (!target)
        target = PresentClock::ShownTarget(start, fresh ? PresentClock::g_freshCost : PresentClock::g_reuseCost, drawFrom, true);
    SmoothScroll::Tick(g_game->tacticalInstance, g_game->setTacticalPos, g_game->inputLocked, target, drag, true);
    bool moved = SmoothScroll::g_moved || rightMoved;
    if (moved)
    {
        void *tactical = *(void **)g_game->tacticalInstance;
        void *map = (void *)g_game->mapInstance;
        typedef void (__thiscall *Method)(void *);
        LONGLONG waited = PresentClock::WaitToDraw(drawFrom);
        FrameReuse::g_scrollFrame = true;
        FrameReuse::g_midLogic = midLogic;
        g_frameStart = (DWORD)PresentClock::Now();
        BYTE *hover = FrameReuse::ShowHover();
        // Original idle-render sequence at RA2 540A61 / YR 55E261.
        (*(Method **)tactical)[0x5C / 4](tactical);
        // GScreenClass::DrawOnTop renders layers and presents the complete scene.
        (*(Method **)map)[0x3C / 4](map);
        FrameReuse::HideHover(hover);
        FrameReuse::g_scrollFrame = FrameReuse::g_midLogic = false;
        g_frameStart = 0;
        LONGLONG cost = PresentClock::Now() - start - waited;
        PresentClock::RecordCost(cost, start);
        if (FrameReuse::g_installed)
            PresentClock::AddCost(fresh ? PresentClock::g_freshCost : PresentClock::g_reuseCost, cost);
        if (fresh && g_lastTickCost)
            PresentClock::AddCost(PresentClock::g_tickFreshCost, g_lastTickCost + cost);
        g_lastTickCost = 0;
    }
    CamTrace(midLogic ? 4 : dragging || rightMoved ? 2 : 0, start, moved);
    g_rendering = false;
}

extern "C" __declspec(dllexport) void __cdecl RenderScrollFrame()
{
    if (!g_scrollHooked || g_rendering)
        return;
    DrawCameraFrame(PresentClock::Now(), 0, FrameReuse::g_installed && FrameReuse::Fresh(), false);
}

static bool g_midHooked;
static bool g_midArmed;
static LONGLONG g_midAt;
static LONGLONG g_loopLast;

static void __cdecl MidLogicFrame()
{
    if (!g_midArmed || g_rendering)
        return;
    LONGLONG now = PresentClock::Now();
    g_loopLast = now;
    if (now < g_midAt)
        return;
    LONGLONG target = 0;
    LONGLONG due = PresentClock::MidFrameDue(now, target);
    if (due > now)
    {
        g_midAt = due;
        return;
    }
    if (!FrameReuse::MidLogicReusable())
    {
        g_midArmed = false;
        g_loopLast = 0;
        return;
    }
    PresentClock::g_renderedTarget = target;
    DrawCameraFrame(now, target, false, true);
}

static const DWORD kLogicLoopNext = 0x0055B613;

static __declspec(naked) void MidLogicStub()
{
    __asm {
        push ecx
        push edx
        call MidLogicFrame
        pop edx
        pop ecx
        mov eax, dword ptr [edi + 0x10]
        inc esi
        cmp esi, eax
        jge done
        push 0x0055B608
        ret
    done:
        push 0x0055B61B
        ret
    }
}

static void InstallMidLogic()
{
    static const BYTE loopNext[6] = {0x8B, 0x47, 0x10, 0x46, 0x3B, 0xF0};
    static const BYTE loopBack[2] = {0x7C, 0xED};
    if (BytesAt(kLogicLoopNext, loopNext, sizeof(loopNext)) && BytesAt(kLogicLoopNext + 6, loopBack, sizeof(loopBack)))
        WriteJmp(kLogicLoopNext, MidLogicStub, sizeof(loopNext));
}

static bool ScrollInputActive()
{
    if (!*(void **)g_game->tacticalInstance ||
        SmoothScroll::GameOwnsCamera(g_game->tacticalInstance, g_game->inputLocked))
        return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    if (pid != GetCurrentProcessId())
        return false;
    if (SmoothScroll::Coasting())
        return true;
    if (RightScroll::g_profile && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) &&
        *(BYTE *)(g_game->mapInstance + RightScroll::g_profile->captureOffset) == 1)
        return true;
    return ((GetAsyncKeyState('W') | GetAsyncKeyState('A') | GetAsyncKeyState('S') |
             GetAsyncKeyState('D')) & 0x8000) != 0;
}

extern "C" __declspec(dllexport) LONGLONG __cdecl ScrollRenderDue(LONGLONG now)
{
    if (g_loopLast)
    {
        PresentClock::AddCost(PresentClock::g_logicTailCost, now - g_loopLast);
        g_loopLast = 0;
    }
    FrameReuse::g_scrollInput = g_scrollHooked && ScrollInputActive();
    if (!FrameReuse::g_scrollInput)
        return MAXLONGLONG;
    bool fresh = FrameReuse::g_installed && FrameReuse::Fresh();
    return PresentClock::RenderDue(now, fresh ? PresentClock::g_freshCost.value : PresentClock::g_reuseCost.value);
}

extern "C" __declspec(dllexport) int __cdecl PresentSlot(LONGLONG now)
{
    return PresentClock::PresentSlot(now) ? 1 : 0;
}

extern "C" __declspec(dllexport) LONGLONG __cdecl ScrollTickAt(LONGLONG deadline)
{
    if (!g_scrollHooked || !FrameReuse::g_scrollInput)
        return deadline;
    return PresentClock::TickAt(deadline);
}

extern "C" __declspec(dllexport) LONGLONG __cdecl ScrollRenderCost()
{
    if (FrameReuse::g_installed && !FrameReuse::Fresh() && PresentClock::g_reuseCost.value)
        return PresentClock::g_reuseCost.value;
    return PresentClock::g_renderBudget;
}

static const DWORD kTickInputReturn = 0x0055D8B0;

extern "C" __declspec(noinline) void __cdecl ScrollTickC(void *map, DWORD caller)
{
    if (map == (void *)g_game->mapInstance)
    {
        DrawProfiler::StartOnThisThread(&g_frameStart);
        LONGLONG start = PresentClock::Now();
        bool tick = caller == kTickInputReturn;
        if (tick)
            FrameReuse::g_hoverObject = NULL;
        double drag[2];
        RightScroll::Wanted(g_game->mapInstance, drag);
        LONGLONG target = tick ? PresentClock::ShownTarget(start, PresentClock::g_tickCost, g_tickDrawFrom, true)
                               : PresentClock::CameraTarget(start);
        g_tickAfter = target - PresentClock::g_divisor * PresentClock::g_period;
        SmoothScroll::Tick(g_game->tacticalInstance, g_game->setTacticalPos, g_game->inputLocked, target, drag, false);
        g_tickStart = tick ? start : 0;
        g_tickMoved = SmoothScroll::g_moved;
        CamTrace(1, start, SmoothScroll::g_moved);
    }
}

static const DWORD kTickRenderCall = 0x0055D8F2;
static const DWORD kRender = 0x004F4480;

static void __fastcall TickRender(void *map, void *)
{
    typedef void (__thiscall *Method)(void *);
    LONGLONG until = 0;
    if (g_tickStart && g_tickMoved)
    {
        LONGLONG planned = g_tickDrawFrom ? g_tickDrawFrom + PresentClock::Now() - g_tickStart : 0;
        until = planned > g_tickAfter ? planned : g_tickAfter;
    }
    LONGLONG waited = PresentClock::WaitToDraw(until);
    FrameReuse::g_scrollFrame = FrameReuse::g_installed && FrameReuse::g_hoverHooked && FrameReuse::g_scrollInput;
    g_frameStart = (DWORD)PresentClock::Now();
    BYTE *hover = FrameReuse::ShowHover();
    ((Method)kRender)(map);
    FrameReuse::HideHover(hover);
    g_frameStart = 0;
    FrameReuse::g_scrollFrame = false;
    g_midArmed = g_midHooked && FrameReuse::g_scrollInput;
    g_midAt = g_loopLast = 0;
    if (g_tickStart)
    {
        if (g_tickMoved)
        {
            g_lastTickCost = PresentClock::Now() - g_tickStart - waited;
            PresentClock::AddCost(PresentClock::g_tickCost, g_lastTickCost);
        }
        CamTrace(3, g_tickStart, g_tickMoved);
    }
    g_tickStart = 0;
}

static void InstallTickRender()
{
    if (CallGoesTo(kTickRenderCall, kRender))
        WriteCall(kTickRenderCall, TickRender);
}

static __declspec(naked) void ScrollStub()
{
    __asm {
        pushad
        pushfd
        // The tick uses floating point. Preserve the caller's x87/SSE state too.
        mov ebp, esp
        sub esp, 528
        and esp, -16
        fxsave [esp]
        push dword ptr [ebp + 36]
        push ecx
        call ScrollTickC
        add esp, 8
        fxrstor [esp]
        mov esp, ebp
        popfd
        popad
        // Replay the five displaced bytes of GetInputAndUpdate.
        sub esp, 8
        push ebp
        push esi
        jmp dword ptr [g_scrollResume]
    }
}

static void InstallScrollHook()
{
    static const BYTE signature[] = {0x83, 0xEC, 0x08, 0x55, 0x56, 0x57, 0x8B, 0xF9};
    if (!g_game || !BytesAt(g_game->scrollHook, signature, sizeof(signature)) ||
        !SmoothScroll::Available(g_game->setTacticalPos))
        return;
    g_scrollResume = g_game->scrollHook + 5;
    WriteJmp(g_game->scrollHook, ScrollStub);
}

static void InstallRightScroll()
{
    RightScroll::Install(strcmp(g_game->name, "gamemd") == 0);
}

static void InstallAll()
{
    static bool s_done;
    if (s_done || !HostIsGame())
        return;
    s_done = true;
    g_game = DetectGame();
    if (!InstallPatch("WASD scroll", InstallScrollHook))
        return;
    g_scrollHooked = true;
    OpenCamTrace();
    char ini[MAX_PATH];
    if (BesideExe("ddraw.ini", ini, sizeof(ini)))
        PresentClock::g_maxFps = GetPrivateProfileIntA("ddraw", "scrollfps", 0, ini);
    ScrollSpeed::g_rate = (const int *)(strcmp(g_game->name, "gamemd") == 0 ? 0xA8EB70 : 0xA40B24);
    if (!InstallPatch("right-drag scroll", InstallRightScroll))
        RightScroll::g_profile = NULL;
    SpeedLog("  WASD scroll ready at %X, right-drag scroll %s", g_game->scrollHook,
             RightScroll::g_profile ? "ready" : "off");
    if (strcmp(g_game->name, "gamemd") == 0)
    {
        bool tick = InstallPatch("tick camera lead", InstallTickRender);
        SpeedLog("  tick camera lead %s", tick ? "ready" : "off");
        bool reuse = InstallPatch("unit image reuse", UnitCache::Install);
        SpeedLog("  unit image reuse %s%s", reuse ? "ready" : "off", UnitCache::g_check ? ", checking only" : "");
        bool frames = InstallPatch("frame reuse", FrameReuse::Install);
        FrameReuse::g_installed = frames;
        SpeedLog("  frame reuse %s%s", frames ? "ready" : "off", FrameReuse::g_check ? ", checking only" : "");
        g_midHooked = frames && tick && InstallPatch("mid-logic frames", InstallMidLogic);
        SpeedLog("  mid-logic frames %s", g_midHooked ? "ready" : "off");
        bool filter = InstallPatch("tree and building filter", LayerFilter::Install);
        SpeedLog("  tree and building filter %s%s", filter ? "ready" : "off", LayerFilter::g_check ? ", checking only" : "");
        int blits = FastBlit::Install();
        SpeedLog("  fast blitters: %d of %d ready%s", blits, (int)_countof(FastBlit::g_entries),
                 FastBlit::g_check ? ", checking only" : "");
    }
    WaterFx::Install(strcmp(g_game->name, "gamemd") == 0);
}

EXPORT_FUNC(WasdScroll_Install)
{
    InstallAll();
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE mod, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(mod);
    return TRUE;
}
