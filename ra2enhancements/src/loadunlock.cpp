#include "patch.h"
#include "features.h"

struct UnlockProfile
{
    const char *name;
    DWORD loadGameCall;
    DWORD loadGame;
    DWORD scenario;
    DWORD inputLocked;
    DWORD triggerLocks;
};

static const UnlockProfile kUnlocks[] = {
    {"gamemd", 0x00559DC5, 0x0067E440, 0x00A8B230, 0x35A2, 0x62C},
    {"game", 0x0053C6E5, 0x00656890, 0x00A3D290, 0x2306, 0x62C},
};

static const UnlockProfile *g_unlock;

typedef bool(__fastcall *LoadGameFn)(const char *file, int edx);

static bool __fastcall LoadGameUnlocked(const char *file, int edx)
{
    bool ok = ((LoadGameFn)g_unlock->loadGame)(file, edx);
    BYTE *scenario = *(BYTE **)g_unlock->scenario;
    if (ok && scenario && scenario[g_unlock->inputLocked] && *(const int *)(scenario + g_unlock->triggerLocks) == 0)
    {
        scenario[g_unlock->inputLocked] = 0;
        SpeedLog("  load unlock: the save had input locked with no trigger holding it, unlocked");
    }
    return ok;
}

void InstallLoadUnlock()
{
    const UnlockProfile *u = ForThisGame(kUnlocks);
    if (!u)
        return;
    if (!CallGoesTo(u->loadGameCall, u->loadGame))
    {
        SpeedLog("  load unlock: site %X unexpected, skipped", u->loadGameCall);
        return;
    }
    g_unlock = u;
    if (WriteCall(u->loadGameCall, LoadGameUnlocked))
        SpeedLog("  load unlock ready at %X", u->loadGameCall);
}
