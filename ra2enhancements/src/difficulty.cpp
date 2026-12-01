#include "patch.h"
#include "features.h"

struct DifficultyProfile
{
    const char *name;
    DWORD scenario;
    DWORD difficulty;
    DWORD gameMode;
    DWORD readScenarioCall;
    DWORD readScenario;
    DWORD afterLoad;
    DWORD afterLoadResume;
    DWORD manageMessagesCall;
    DWORD manageMessages;
};

static const DifficultyProfile kDifficulty[] = {
    {"gamemd", 0x00A8B230, 0x60C, 0x00A8B238, 0x00683D21, 0x00684620, 0x00559DCA, 0x00559DD0, 0x0055DDA5,
     0x005D4430},
};

static const BYTE kAfterLoad[] = {0x8B, 0x0D, 0x40, 0x76, 0x88, 0x00};

static const wchar_t *const kNames[] = {L"Easy", L"Normal", L"Hard"};

static const DifficultyProfile *g_diff;
static const char *g_pendingWhen;

static void ShowDifficulty(const char *when)
{
    const BYTE *scenario = *(const BYTE **)g_diff->scenario;
    if (!scenario || *(const int *)g_diff->gameMode != 0)
        return;
    int d = *(const int *)(scenario + g_diff->difficulty);
    wchar_t text[48];
    if (d >= 0 && d < _countof(kNames))
        wsprintfW(text, L"Difficulty: %s", kNames[d]);
    else
        wsprintfW(text, L"Difficulty: %d", d);
    ShowGameMessage(text);
    SpeedLog("  difficulty %d shown after %s", d, when);
}

typedef bool(__fastcall *ReadScenarioFn)(const char *file, int edx);

static bool __fastcall ReadScenarioShown(const char *file, int edx)
{
    bool ok = ((ReadScenarioFn)g_diff->readScenario)(file, edx);
    if (ok)
        g_pendingWhen = "mission start";
    return ok;
}

static void __cdecl LoadedShown(int ok)
{
    if (ok)
        g_pendingWhen = "load";
}

typedef void(__fastcall *ManageMessagesFn)(void *list);

static void __fastcall ManageMessagesShown(void *list)
{
    if (g_pendingWhen)
    {
        ShowDifficulty(g_pendingWhen);
        g_pendingWhen = NULL;
    }
    ((ManageMessagesFn)g_diff->manageMessages)(list);
}

void InstallDifficultyMessage()
{
    const DifficultyProfile *p = ForThisGame(kDifficulty);
    if (!p)
        return;
    if (!CallGoesTo(p->readScenarioCall, p->readScenario) || !BytesAt(p->afterLoad, kAfterLoad, sizeof(kAfterLoad)) ||
        !CallGoesTo(p->manageMessagesCall, p->manageMessages))
    {
        SpeedLog("  difficulty message: sites unexpected, skipped");
        return;
    }
    if (!ReserveStubs())
        return;

    BYTE *stub = StubCursor();
    EmitByte(0x60);
    EmitByte(0x9C);
    const BYTE pushResult[] = {0x0F, 0xB6, 0xC0, 0x50};
    Emit(pushResult, sizeof(pushResult));
    EmitCallAbs(LoadedShown);
    const BYTE pop[] = {0x83, 0xC4, 0x04};
    Emit(pop, sizeof(pop));
    EmitByte(0x9D);
    EmitByte(0x61);
    Emit(kAfterLoad, sizeof(kAfterLoad));
    EmitJmp(p->afterLoadResume);

    g_diff = p;
    WriteCall(p->readScenarioCall, ReadScenarioShown);
    WriteJmp(p->afterLoad, stub, sizeof(kAfterLoad));
    WriteCall(p->manageMessagesCall, ManageMessagesShown);
    SpeedLog("  difficulty message ready at %X, %X and %X", p->readScenarioCall, p->afterLoad, p->manageMessagesCall);
}
