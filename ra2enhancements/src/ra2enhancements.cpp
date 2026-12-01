#include <windows.h>
#include "patch.h"
#include "features.h"

static void InstallAll()
{
    static bool s_done;
    if (s_done || !HostIsGame())
        return;
    s_done = true;
    InstallPatch("game speed", InstallCampaignSpeed);
    InstallPatch("shift queue", InstallQueueBatch);
    InstallPatch("select voice", InstallSelectVoice);
    InstallPatch("healer escort", InstallHealerEscort);
    InstallPatch("healer targets", InstallHealerTargets);
    InstallPatch("ranged guard", InstallRangedGuard);
    InstallRangedGuardDiag();
    InstallPatch("quick save", InstallQuickSave);
    InstallPatch("mission start save name", InstallMissionSaveName);
    InstallPatch("load unlock", InstallLoadUnlock);
    InstallPatch("attack move", InstallAttackMove);
    InstallPatch("hotkey commands", InstallCommands);
    InstallPatch("menu resolution", InstallMenuResolution);
    InstallPatch("difficulty message", InstallDifficultyMessage);
}

EXPORT_FUNC(RA2Enhancements_Install)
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
