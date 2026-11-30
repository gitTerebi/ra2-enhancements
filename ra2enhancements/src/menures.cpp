#include "patch.h"
#include "features.h"

struct MenuResProfile
{
    const char *name;
    DWORD toggleReads[2];
    DWORD iniGetBool;
    DWORD startMode;
    DWORD startResume;
    DWORD startRetryPush;
    DWORD startRetryHeight;
    DWORD exitChecks[3];
    DWORD loadStartCall;
    DWORD loadStart;
    DWORD setVideoMode;
    DWORD modeWidth;
    DWORD modeHeight;
    DWORD gameWidth;
    DWORD gameHeight;
};

static const MenuResProfile kMenuRes[] = {
    {"game", {0x0068E9D4, 0x005D8E28}, 0x0050F410, 0x006901B1, 0x006901B8, 0x006902AC, 0x006902D2,
     {0x0065D934, 0x0065DF65, 0x0065E6DC}, 0x006568B1, 0x00659240, 0x005434E0, 0x00839648, 0x0083964C,
     0x00A40B38, 0x00A40B3C},
};

enum
{
    MENU_WIDTH = 800,
    MENU_HEIGHT = 600,
    EXIT_SET_MODE = 0x25,
    EXIT_RETRY_MODE = 0x38,
};

static const BYTE kStartMode[] = {0xBE, 0x90, 0x01, 0x00, 0x00, 0x56, 0x53};
static const BYTE kStartRetryPush[] = {0x68, 0xE0, 0x01, 0x00, 0x00};
static const BYTE kStartRetryHeight[] = {0xBE, 0xE0, 0x01, 0x00, 0x00};
static const BYTE kExitCheck[] = {0x81, 0x3D, 0x48, 0x96, 0x83, 0x00, 0x80, 0x02, 0x00, 0x00};
static const BYTE kExitSetMode[] = {0xBA, 0x90, 0x01, 0x00, 0x00, 0xB9, 0x80, 0x02, 0x00, 0x00};
static const BYTE kExitRetryMode[] = {0xBA, 0xE0, 0x01, 0x00, 0x00, 0xB9, 0x80, 0x02, 0x00, 0x00};

static const MenuResProfile *g_menuRes;

typedef bool(__fastcall *SetVideoModeFn)(int width, int height);

static void __cdecl LoadedGameMode()
{
    const MenuResProfile *p = g_menuRes;
    int width = *(const int *)p->gameWidth, height = *(const int *)p->gameHeight;
    if (*(const int *)p->modeWidth == width && *(const int *)p->modeHeight == height)
        return;
    SpeedLog("  menu resolution: loaded game switches to %dx%d", width, height);
    ((SetVideoModeFn)p->setVideoMode)(width, height);
}

static bool SitesMatch(const MenuResProfile *p)
{
    if (!CallGoesTo(p->loadStartCall, p->loadStart))
        return false;
    for (int i = 0; i < 2; ++i)
        if (!CallGoesTo(p->toggleReads[i], p->iniGetBool))
            return false;
    if (!BytesAt(p->startMode, kStartMode, sizeof(kStartMode)) ||
        !BytesAt(p->startRetryPush, kStartRetryPush, sizeof(kStartRetryPush)) ||
        !BytesAt(p->startRetryHeight, kStartRetryHeight, sizeof(kStartRetryHeight)))
        return false;
    for (int i = 0; i < 3; ++i)
    {
        DWORD at = p->exitChecks[i];
        if (!BytesAt(at, kExitCheck, sizeof(kExitCheck)) ||
            !BytesAt(at + EXIT_SET_MODE, kExitSetMode, sizeof(kExitSetMode)) ||
            !BytesAt(at + EXIT_RETRY_MODE, kExitRetryMode, sizeof(kExitRetryMode)))
            return false;
    }
    return true;
}

static void PutDword(BYTE *at, DWORD v)
{
    memcpy(at, &v, 4);
}

void InstallMenuResolution()
{
    const MenuResProfile *p = ForThisGame(kMenuRes);
    if (!p)
        return;
    if (!SitesMatch(p))
    {
        SpeedLog("  menu resolution: sites unexpected, skipped");
        return;
    }
    if (!ReserveStubs())
        return;

    BYTE *stub = StubCursor();
    BYTE start[] = {0xBE, 0, 0, 0, 0, 0xBB, 0, 0, 0, 0, 0x56, 0x53};
    PutDword(start + 1, MENU_HEIGHT);
    PutDword(start + 6, MENU_WIDTH);
    Emit(start, sizeof(start));
    EmitJmp(p->startResume);

    BYTE *loadStub = StubCursor();
    EmitByte(0x60);
    EmitByte(0x9C);
    EmitCallAbs(LoadedGameMode);
    EmitByte(0x9D);
    EmitByte(0x61);
    EmitJmp(p->loadStart);

    const BYTE forceToggle[] = {0x83, 0xC4, 0x0C, 0xB0, 0x01};
    for (int i = 0; i < 2; ++i)
        WriteBytes(p->toggleReads[i], forceToggle, sizeof(forceToggle));

    WriteJmp(p->startMode, stub, sizeof(kStartMode));
    WriteCall(p->loadStartCall, loadStub);
    g_menuRes = p;

    BYTE retryPush[sizeof(kStartRetryPush)];
    memcpy(retryPush, kStartRetryPush, sizeof(retryPush));
    PutDword(retryPush + 1, MENU_HEIGHT);
    WriteBytes(p->startRetryPush, retryPush, sizeof(retryPush));

    BYTE retryHeight[sizeof(kStartRetryHeight)];
    memcpy(retryHeight, kStartRetryHeight, sizeof(retryHeight));
    PutDword(retryHeight + 1, MENU_HEIGHT);
    WriteBytes(p->startRetryHeight, retryHeight, sizeof(retryHeight));

    BYTE check[sizeof(kExitCheck)];
    memcpy(check, kExitCheck, sizeof(check));
    PutDword(check + 6, MENU_WIDTH);

    BYTE setMode[sizeof(kExitSetMode)];
    memcpy(setMode, kExitSetMode, sizeof(setMode));
    PutDword(setMode + 1, MENU_HEIGHT);
    PutDword(setMode + 6, MENU_WIDTH);

    for (int i = 0; i < 3; ++i)
    {
        DWORD at = p->exitChecks[i];
        WriteBytes(at, check, sizeof(check));
        WriteBytes(at + EXIT_SET_MODE, setMode, sizeof(setMode));
        WriteBytes(at + EXIT_RETRY_MODE, setMode, sizeof(setMode));
    }

    SpeedLog("  menu resolution ready: menus at %dx%d, missions at the ini resolution", MENU_WIDTH, MENU_HEIGHT);
}
