#include "patch.h"
#include "features.h"
#include "escort.h"

enum { ACT_NONE = 0, ACT_MOVE = 1, ACT_NOMOVE = 2, ACT_ATTACK = 5, ACT_HEALER_GUARD = 0x3B };
enum { ABSFLAG_TECHNO = 0x01, ABSFLAG_FOOT = 0x04 };
enum { MISSION_AREA_GUARD = 11 };
enum { RTTI_UNIT = 1, RTTI_INFANTRY = 0x0F };
enum { VT_WHATAMI = 0x2C, VT_GETCOORDS = 0x48 };
enum { EVENT_PLANNING_COMMIT = 0x2B, HOUSE_ARRAY_INDEX = 0x30 };

typedef int (__thiscall *CombatDamageFn)(void *techno, int weaponIndex);
typedef bool (__thiscall *AssignMissionFn)(void *foot, int mission, void *target, void *dest,
                                           int unused);
typedef int (__thiscall *WhatAmIFn)(void *obj);
typedef int (__thiscall *CurrentMissionFn)(void *obj);
typedef int *(__thiscall *GetCoordsFn)(void *obj, int *out);
typedef void (__fastcall *PlanningEventFn)(char *event);
typedef void (__fastcall *ClearPathFn)(void *foot, void *event);

struct HealerProfile
{
    const char *name;
    DWORD orderEntry;
    DWORD orderSkipFlag;
    DWORD clickSlot;
    DWORD unitVtable;
    DWORD infantryVtable;
    DWORD cellSlot;
    DWORD combatDamage;
    DWORD assignMissionSlot;
    DWORD deactivatedOffset;
    void ***selectedItems;
    int *selectedCount;
    const bool *planningMode;
    DWORD planningEventSite;
    DWORD planningEvent;
    void **playerHouse;
    DWORD planningTokenOffset;
    DWORD samePathRefSite;
    DWORD planningTokenOf;
    DWORD samePathCompareSite;
    DWORD pathsMatch;
    DWORD clearPath;
    void ***footItems;
    int *footCount;
    DWORD ownerOffset;
    DWORD currentMissionSlot;
    DWORD guardAnchorOffset;
};

static const HealerProfile kHealers[] = {
    {"gamemd", 0x004AE750, 0x00A8ED6B, 0x144, 0x007F5C70, 0x007EB058, 0x140, 0x006F3970, 0x378, 0x298,
     (void ***)0x00A8ECBC, (int *)0x00A8ECC8, (const bool *)0x00AC4CF4, 0x004C6CE0, 0x00637E00,
     (void **)0x00A83D4C, 0x514, 0x00639096, 0x00705D20, 0x006390C0, 0x00639E30,
     0x006386E0, (void ***)0x00A8EC7C, (int *)0x00A8EC88, 0x21C, 0x184, 0x218},
    {"game", 0x0049E870, 0x00A40D13, 0x138, 0x007ADDF8, 0x007A3540, 0x134, 0x006C16F0, 0x320, 0,
     (void ***)0x00A40C64, (int *)0x00A40C70, (const bool *)0x00A767A4, 0x004B65F0, 0x00614BA0,
     (void **)0x00A35DB4, 0x408, 0x00615E36, 0x006D1430, 0x00615E60, 0x00616BD0,
     0x00615480, (void ***)0x00A40C24, (int *)0x00A40C30, 0x1B4, 0x16C, 0x1B0},
};

static const BYTE kCombatDamageSig[16] = {0x53, 0x8B, 0x5C, 0x24, 0x08, 0x56, 0x57, 0x33,
                                          0xFF, 0x83, 0xFB, 0xFF, 0x8B, 0xF1, 0x0F, 0x85};

static const HealerProfile *g_healer;

static bool IsGroundFoot(void *obj)
{
    if (!obj || !(*((const BYTE *)obj + 0x14) & ABSFLAG_FOOT))
        return false;
    int rtti = (*(WhatAmIFn **)obj)[VT_WHATAMI / 4](obj);
    return rtti == RTTI_UNIT || rtti == RTTI_INFANTRY;
}

static bool IsHealer(void *obj)
{
    return IsGroundFoot(obj) && ((CombatDamageFn)g_healer->combatDamage)(obj, -1) < 0;
}

static void *PlanningToken(void *obj)
{
    return *(void *const *)((const BYTE *)obj + g_healer->planningTokenOffset);
}

static void **g_escortSelection;
static int g_escortSelected = -1;
static int g_escortHealerCount;
static void **g_escortHealers;
static void **g_escortTargets;

static void RebuildEscorts(void **items, int count, const int *targetPos)
{
    free(g_escortHealers);
    free(g_escortTargets);
    g_escortHealers = g_escortTargets = NULL;
    g_escortHealerCount = 0;
    g_escortSelected = -1;
    free(g_escortSelection);
    g_escortSelection = (void **)malloc(sizeof(void *) * (count > 0 ? count : 1));
    if (g_escortSelection)
    {
        memcpy(g_escortSelection, items, sizeof(void *) * count);
        g_escortSelected = count;
    }

    size_t n = count > 0 ? count : 1;
    void **healers = (void **)malloc(sizeof(void *) * n);
    void **armed = (void **)malloc(sizeof(void *) * n);
    void **targets = (void **)malloc(sizeof(void *) * n);
    int *healerPos = (int *)malloc(sizeof(int) * 3 * n);
    int *armedPos = (int *)malloc(sizeof(int) * 3 * n);
    int *assigned = (int *)malloc(sizeof(int) * n);
    int healerCount = 0, armedCount = 0;
    if (healers && armed && targets && healerPos && armedPos && assigned)
    {
        for (int i = 0; i < count; ++i)
        {
            void *obj = items[i];
            if (!IsGroundFoot(obj))
                continue;
            int damage = ((CombatDamageFn)g_healer->combatDamage)(obj, -1);
            if (damage < 0)
            {
                (*(GetCoordsFn **)obj)[VT_GETCOORDS / 4](obj, healerPos + healerCount * 3);
                healers[healerCount++] = obj;
            }
            else if (damage > 0)
            {
                (*(GetCoordsFn **)obj)[VT_GETCOORDS / 4](obj, armedPos + armedCount * 3);
                armed[armedCount++] = obj;
            }
        }
        if (AssignEscorts(healerPos, healerCount, armedPos, armedCount, targetPos, assigned))
        {
            for (int h = 0; h < healerCount; ++h)
                targets[h] = assigned[h] >= 0 ? armed[assigned[h]] : NULL;
            g_escortHealers = healers;
            g_escortTargets = targets;
            g_escortHealerCount = healerCount;
            healers = targets = NULL;
        }
    }
    free(healers);
    free(armed);
    free(targets);
    free(healerPos);
    free(armedPos);
    free(assigned);
}

static void *EscortFor(void *healer)
{
    for (int h = 0; h < g_escortHealerCount; ++h)
        if (g_escortHealers[h] == healer)
            return g_escortTargets[h];
    return NULL;
}

void ForgetEscorts()
{
    g_escortSelected = -1;
}

static bool g_newOrder;
static double g_escortDx, g_escortDy;

static void MarkNewOrderIfFirst(void *obj)
{
    if (*g_healer->selectedCount > 0 && (*g_healer->selectedItems)[0] == obj)
        g_newOrder = true;
}

static void OrderDirection(void **items, int count, const int *targetPos, double *dx,
                           double *dy)
{
    double cx = 0, cy = 0;
    int n = 0;
    for (int i = 0; i < count; ++i)
    {
        void *obj = items[i];
        if (!IsGroundFoot(obj) || !((CombatDamageFn)g_healer->combatDamage)(obj, -1))
            continue;
        int pos[3];
        (*(GetCoordsFn **)obj)[VT_GETCOORDS / 4](obj, pos);
        cx += pos[0];
        cy += pos[1];
        ++n;
    }
    if (n)
    {
        cx /= n;
        cy /= n;
    }
    *dx = targetPos[0] - cx;
    *dy = targetPos[1] - cy;
    if (*dx == 0 && *dy == 0)
        *dx = 1;
}

// Units drift sideways while they move, which reorders the flank ranking on every click, so
// the pairing is only rebuilt when the order turns more than 45 degrees.
static bool SameDirection(double dx, double dy)
{
    double dot = dx * g_escortDx + dy * g_escortDy;
    return dot > 0 && 2 * dot * dot >= (dx * dx + dy * dy) *
                                            (g_escortDx * g_escortDx + g_escortDy * g_escortDy);
}

static bool SameSelection(void *const *items, int count)
{
    return count == g_escortSelected &&
           memcmp(items, g_escortSelection, sizeof(void *) * count) == 0;
}

static bool AlreadyEscorting(void *obj, void *anchor)
{
    int mission = (*(CurrentMissionFn **)obj)[g_healer->currentMissionSlot / 4](obj);
    return mission == MISSION_AREA_GUARD &&
           *(void *const *)((const BYTE *)obj + g_healer->guardAnchorOffset) == anchor;
}

static bool Escort(void *obj, const int *targetPos, bool needEscort)
{
    void **items = *g_healer->selectedItems;
    int count = *g_healer->selectedCount;
    bool rebuild = !SameSelection(items, count);
    double dx = 0, dy = 0;
    if (rebuild || g_newOrder)
        OrderDirection(items, count, targetPos, &dx, &dy);
    if (!rebuild && g_newOrder)
        rebuild = !SameDirection(dx, dy);
    g_newOrder = false;
    if (rebuild)
    {
        RebuildEscorts(items, count, targetPos);
        g_escortDx = dx;
        g_escortDy = dy;
    }

    void *escort = EscortFor(obj);
    if (!escort && needEscort)
        return false;
    DWORD off = g_healer->deactivatedOffset;
    if (off && *((const BYTE *)obj + off))
        return true;
    void *anchor = escort ? escort : obj;
    if (AlreadyEscorting(obj, anchor))
        return true;
    AssignMissionFn assign = (*(AssignMissionFn **)obj)[g_healer->assignMissionSlot / 4];
    assign(obj, MISSION_AREA_GUARD, anchor, NULL, 0);
    return true;
}

static int g_planningTarget[3];

static bool __cdecl HealerObjectClick(void *obj, int action, void *target, int groupAction)
{
    MarkNewOrderIfFirst(obj);
    if (!target)
        return false;
    if (*g_healer->planningMode)
    {
        (*(GetCoordsFn **)target)[VT_GETCOORDS / 4](target, g_planningTarget);
        return false;
    }
    if (!IsHealer(obj))
        return false;
    if (groupAction != ACT_ATTACK && action != ACT_NONE && action != ACT_MOVE &&
        action != ACT_NOMOVE && action != ACT_HEALER_GUARD)
        return false;
    int targetPos[3];
    (*(GetCoordsFn **)target)[VT_GETCOORDS / 4](target, targetPos);
    return Escort(obj, targetPos, false);
}

static bool __cdecl HealerCellClick(void *obj, const short *cell, int groupAction)
{
    MarkNewOrderIfFirst(obj);
    if (!cell)
        return false;
    int targetPos[3] = {cell[0] * 256 + 128, cell[1] * 256 + 128, 0};
    if (*g_healer->planningMode)
    {
        memcpy(g_planningTarget, targetPos, sizeof(targetPos));
        return false;
    }
    if ((groupAction != ACT_ATTACK && groupAction != ACT_MOVE) || !IsHealer(obj))
        return false;
    return Escort(obj, targetPos, groupAction == ACT_MOVE);
}

static int PlannedNodes(void *foot)
{
    const BYTE *token = (const BYTE *)PlanningToken(foot);
    return token ? *(const int *)(token + 0x14) : 0;
}

static int HouseIndex(const void *house)
{
    return *(const int *)((const BYTE *)house + HOUSE_ARRAY_INDEX);
}

static bool OwnedBy(void *foot, int house)
{
    const void *owner = *(void *const *)((const BYTE *)foot + g_healer->ownerOffset);
    return owner && HouseIndex(owner) == house;
}

static void **g_clearedHealers;
static int g_clearedCount;

// Runs on every client from synced state. The stock commit would start each healer on its own
// shorter path, and that order beats the escort, so the healer paths are cleared first with the
// same call a normal order makes.
static void ClearPlannedHealerPaths(int house)
{
    g_clearedCount = 0;
    void **feet = *g_healer->footItems;
    int count = *g_healer->footCount;
    bool armedPlanned = false;
    for (int i = 0; i < count && !armedPlanned; ++i)
        armedPlanned = OwnedBy(feet[i], house) && PlannedNodes(feet[i]) > 0 && !IsHealer(feet[i]);
    if (!armedPlanned)
        return;

    free(g_clearedHealers);
    g_clearedHealers = (void **)malloc(sizeof(void *) * (count > 0 ? count : 1));
    if (!g_clearedHealers)
        return;
    for (int i = 0; i < count; ++i)
    {
        void *foot = feet[i];
        if (OwnedBy(foot, house) && PlannedNodes(foot) > 0 && IsHealer(foot))
        {
            ((ClearPathFn)g_healer->clearPath)(foot, NULL);
            g_clearedHealers[g_clearedCount++] = foot;
        }
    }
}

static bool WasCleared(void *foot)
{
    for (int i = 0; i < g_clearedCount; ++i)
        if (g_clearedHealers[i] == foot)
            return true;
    return false;
}

static void EscortClearedHealers(int house)
{
    void *player = *g_healer->playerHouse;
    if (!g_clearedCount || !player || HouseIndex(player) != house)
        return;
    ForgetEscorts();
    void **items = *g_healer->selectedItems;
    int count = *g_healer->selectedCount;
    for (int i = 0; i < count; ++i)
        if (WasCleared(items[i]))
            Escort(items[i], g_planningTarget, true);
    g_clearedCount = 0;
}

static void __fastcall HealerPlanningEvent(char *event)
{
    bool commit = event[0] == EVENT_PLANNING_COMMIT;
    if (commit)
        ClearPlannedHealerPaths(event[2]);
    ((PlanningEventFn)g_healer->planningEvent)(event);
    if (commit)
        EscortClearedHealers(event[2]);
}

// A healer cannot attack, so the stock click gives it its own waypoint node and the same-path
// check would reject the next waypoint. The check now compares only armed units.
static void *__fastcall SamePathReference(void *first)
{
    void **items = *g_healer->selectedItems;
    int count = *g_healer->selectedCount;
    for (int i = 0; i < count; ++i)
    {
        void *obj = items[i];
        if (obj && (*((const BYTE *)obj + 0x14) & ABSFLAG_TECHNO) && !IsHealer(obj))
            return PlanningToken(obj);
    }
    return PlanningToken(first);
}

static bool __cdecl SkipInSamePathCheck(int index)
{
    return IsHealer((*g_healer->selectedItems)[index]);
}

static DWORD g_pathsMatch;

static __declspec(naked) void SamePathCompare()
{
    __asm {
        push ecx
        push edx
        push esi
        call SkipInSamePathCheck
        add esp, 4
        pop edx
        pop ecx
        test al, al
        jz compare
        mov al, 1
        ret
    compare:
        jmp dword ptr [g_pathsMatch]
    }
}


typedef void (__stdcall *OrderFn)(void *target, DWORD cell, int groupAction);
typedef bool (__thiscall *ObjectClickedFn)(void *foot, int action, void *target, bool flag);
typedef bool (__thiscall *CellClickedFn)(void *foot, int action, const short *cell,
                                         const short *cell2, bool flag);

struct ClickSlots
{
    ObjectClickedFn object;
    CellClickedFn cell;
};

static OrderFn g_order;
static bool g_inOrder;
static int g_orderAction;
static ClickSlots g_unitSlots;
static ClickSlots g_infantrySlots;

static void __stdcall HealerOrder(void *target, DWORD cell, int groupAction)
{
    bool outerInOrder = g_inOrder;
    int outerAction = g_orderAction;
    g_inOrder = true;
    g_orderAction = groupAction;
    g_order(target, cell, groupAction);
    g_inOrder = outerInOrder;
    g_orderAction = outerAction;
}

static bool TakeOrder(int *groupAction)
{
    if (!g_inOrder)
        return false;
    g_inOrder = false;
    *groupAction = g_orderAction;
    return true;
}

template <ClickSlots *slots>
static bool __fastcall ObjectClicked(void *foot, void *, int action, void *target, bool flag)
{
    int group;
    if (!TakeOrder(&group))
        return slots->object(foot, action, target, flag);
    bool done = HealerObjectClick(foot, action, target, group) ||
                slots->object(foot, action, target, flag);
    g_inOrder = true;
    return done;
}

template <ClickSlots *slots>
static bool __fastcall CellClicked(void *foot, void *, int action, const short *cell,
                                   const short *cell2, bool flag)
{
    int group;
    if (!TakeOrder(&group))
        return slots->cell(foot, action, cell, cell2, flag);
    bool done = (group != ACT_NOMOVE && HealerCellClick(foot, cell, group)) ||
                slots->cell(foot, action, cell, cell2, flag);
    g_inOrder = true;
    return done;
}

static void HookSlot(DWORD vtable, DWORD slot, void *original, const void *hook)
{
    *(DWORD *)original = *(const DWORD *)(vtable + slot);
    WriteBytes(vtable + slot, (const BYTE *)&hook, sizeof(hook));
}

static void HookClickSlots(const HealerProfile *h, DWORD vtable, ClickSlots *slots,
                           const void *object, const void *cell)
{
    HookSlot(vtable, h->clickSlot, &slots->object, object);
    HookSlot(vtable, h->cellSlot, &slots->cell, cell);
}

void InstallHealerEscort()
{
    const HealerProfile *h = ForThisGame(kHealers);
    if (!h)
        return;
    BYTE entry[8] = {0x83, 0xEC, 0x10, 0xA0};
    *(DWORD *)(entry + 4) = h->orderSkipFlag;
    if (!BytesAt(h->orderEntry, entry, sizeof(entry)) ||
        !BytesAt(h->combatDamage, kCombatDamageSig, sizeof(kCombatDamageSig)))
    {
        SpeedLog("  healer escort: order entry %X unexpected, skipped", h->orderEntry);
        return;
    }
    if (!ReserveStubs())
        return;
    g_healer = h;
    g_order = (OrderFn)StubCursor();
    Emit(entry, sizeof(entry));
    EmitJmp(h->orderEntry + sizeof(entry));
    WriteJmp(h->orderEntry, HealerOrder, sizeof(entry));
    HookClickSlots(h, h->unitVtable, &g_unitSlots, ObjectClicked<&g_unitSlots>,
                   CellClicked<&g_unitSlots>);
    HookClickSlots(h, h->infantryVtable, &g_infantrySlots, ObjectClicked<&g_infantrySlots>,
                   CellClicked<&g_infantrySlots>);
    SpeedLog("  healer escort ready at %X with unit and infantry click slots %X and %X",
             h->orderEntry, h->clickSlot, h->cellSlot);

    if (CallGoesTo(h->samePathRefSite, h->planningTokenOf) &&
        CallGoesTo(h->samePathCompareSite, h->pathsMatch))
    {
        g_pathsMatch = h->pathsMatch;
        WriteCall(h->samePathRefSite, SamePathReference);
        WriteCall(h->samePathCompareSite, SamePathCompare);
        SpeedLog("  waypoint same-path check skips healers at %X and %X", h->samePathRefSite,
                 h->samePathCompareSite);
    }
    else
        SpeedLog("  waypoint same-path check sites %X/%X unexpected, skipped", h->samePathRefSite,
                 h->samePathCompareSite);

    if (!CallGoesTo(h->planningEventSite, h->planningEvent))
    {
        SpeedLog("  healer escort: planning commit site %X unexpected, skipped",
                 h->planningEventSite);
        return;
    }
    WriteCall(h->planningEventSite, HealerPlanningEvent);
    SpeedLog("  healer escort after waypoint mode ready at %X", h->planningEventSite);
}
