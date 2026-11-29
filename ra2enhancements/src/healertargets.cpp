#include "patch.h"
#include "features.h"

enum { HOUSE_TYPE = 0x34, HOUSETYPE_MULTIPLAY_PASSIVE = 0x1A6 };
enum { DAMAGE_SITE_LEN = 9, DAMAGE_CALL_AT = 4 };

typedef bool (__thiscall *HouseCheckFn)(const void *house);
typedef int (__thiscall *CombatDamageFn)(const void *techno, int weaponIndex);

struct HealerTargetProfile
{
    const char *name;
    DWORD damageSite;
    DWORD reject;
    DWORD owner;
    DWORD controlledByHuman;
    DWORD combatDamage;
};

static const HealerTargetProfile kHealerTargets[] = {
    {"gamemd", 0x006F7F36, 0x006F894F, 0x21C, 0x0050B730, 0x006F3970},
    {"game", 0x006C5783, 0x006C611A, 0x1B4, 0x004F52F0, 0x006C16F0},
};

static const BYTE kDamageArgs[DAMAGE_CALL_AT] = {0x6A, 0xFF, 0x8B, 0xCF};
static const BYTE kRejectExit[6] = {0x5F, 0x5E, 0x5D, 0x32, 0xC0, 0x5B};

static const HealerTargetProfile *g_ht;
static DWORD g_combatDamage;
static DWORD g_damageResume;
static DWORD g_reject;

static const BYTE *OwnerOf(const BYTE *techno)
{
    return *(const BYTE *const *)(techno + g_ht->owner);
}

static bool __cdecl SkipCivilianPatient(const BYTE *healer, const BYTE *patient)
{
    const BYTE *owner = OwnerOf(healer);
    const BYTE *patientOwner = OwnerOf(patient);
    if (!owner || !patientOwner || !((HouseCheckFn)g_ht->controlledByHuman)(owner) ||
        ((CombatDamageFn)g_ht->combatDamage)(healer, -1) >= 0)
        return false;
    const BYTE *patientHouseType = *(const BYTE *const *)(patientOwner + HOUSE_TYPE);
    return patientHouseType && patientHouseType[HOUSETYPE_MULTIPLAY_PASSIVE];
}

static __declspec(naked) void PatientCheck()
{
    __asm {
        push esi
        push edi
        call SkipCivilianPatient
        add esp, 8
        test al, al
        jnz skip
        push -1
        mov ecx, edi
        call dword ptr [g_combatDamage]
        jmp dword ptr [g_damageResume]
    skip:
        jmp dword ptr [g_reject]
    }
}

void InstallHealerTargets()
{
    const HealerTargetProfile *p = ForThisGame(kHealerTargets);
    if (!p)
        return;
    if (!BytesAt(p->damageSite, kDamageArgs, sizeof(kDamageArgs)) ||
        !CallGoesTo(p->damageSite + DAMAGE_CALL_AT, p->combatDamage) ||
        !BytesAt(p->reject, kRejectExit, sizeof(kRejectExit)))
    {
        SpeedLog("  healer targets: damage check site %X unexpected, skipped", p->damageSite);
        return;
    }
    g_ht = p;
    g_combatDamage = p->combatDamage;
    g_damageResume = p->damageSite + DAMAGE_SITE_LEN;
    g_reject = p->reject;
    WriteJmp(p->damageSite, PatientCheck, DAMAGE_SITE_LEN);
    SpeedLog("  healers skip civilian patients at %X", p->damageSite);
}
