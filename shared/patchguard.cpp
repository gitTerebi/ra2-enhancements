#include <string.h>
#include "patchguard.h"
#include "hookbounds.h"

bool BesideExe(const char *name, char *out, size_t outSize)
{
    DWORD n = GetModuleFileNameA(NULL, out, (DWORD)outSize);
    if (!n || n >= outSize)
        return false;
    char *slash = strrchr(out, '\\');
    if (!slash || strlen(name) >= outSize - (slash + 1 - out))
        return false;
    strcpy(slash + 1, name);
    return true;
}

bool DdrawIniFlag(const char *key)
{
    char ini[MAX_PATH], value[16];
    if (!BesideExe("ddraw.ini", ini, sizeof(ini)))
        return false;
    GetPrivateProfileStringA("ddraw", key, "", value, sizeof(value), ini);
    return lstrcmpiA(value, "true") == 0 || lstrcmpA(value, "1") == 0;
}

bool BytesAt(DWORD at, const BYTE *sig, size_t n)
{
    return !IsBadReadPtr((const void *)at, n) && memcmp((const void *)at, sig, n) == 0;
}

static const BYTE *OriginalBytes(DWORD at, size_t n);

bool OtherModJumpAt(DWORD at, const BYTE *sig, size_t n)
{
    const BYTE *orig = OriginalBytes(at, n);
    return orig && memcmp(orig, sig, n) == 0 && !IsBadReadPtr((const void *)at, 5) &&
           *(const BYTE *)at == 0xE9;
}

bool CallGoesTo(DWORD at, DWORD target)
{
    const BYTE *p = (const BYTE *)at;
    if (IsBadReadPtr(p, 5) || p[0] != 0xE8)
        return false;
    return (DWORD)(at + 5 + *(const int *)(p + 1)) == target;
}

void SpeedLog(const char *fmt, ...)
{
    char path[MAX_PATH];
    if (!BesideExe("campaignspeed.log", path, sizeof(path)))
        return;

    char line[512];
    va_list ap;
    va_start(ap, fmt);
    int len = wvsprintfA(line, fmt, ap);
    va_end(ap);

    HANDLE h = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    DWORD wrote = 0;
    WriteFile(h, line, len, &wrote, NULL);
    WriteFile(h, "\r\n", 2, &wrote, NULL);
    CloseHandle(h);
}

static const IMAGE_NT_HEADERS32 *ExeHeaders()
{
    const BYTE *exe = (const BYTE *)GetModuleHandleA(NULL);
    return (const IMAGE_NT_HEADERS32 *)(exe + ((const IMAGE_DOS_HEADER *)exe)->e_lfanew);
}

static bool InExeCode(DWORD at)
{
    const IMAGE_NT_HEADERS32 *nt = ExeHeaders();
    const IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    DWORD rva = at - nt->OptionalHeader.ImageBase;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        if ((sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) &&
            rva - sec[i].VirtualAddress < sec[i].Misc.VirtualSize)
            return true;
    return false;
}

struct CodeWrite
{
    DWORD at;
    DWORD n;
};

static CodeWrite g_codeWrites[512];
static int g_codeWriteCount;

extern "C" __declspec(dllexport) BOOL __cdecl PatchGuard_Wrote(DWORD at)
{
    for (int i = 0; i < g_codeWriteCount; ++i)
        if (at - g_codeWrites[i].at < g_codeWrites[i].n)
            return TRUE;
    return FALSE;
}

static void RecordCodeWrite(DWORD at, size_t n)
{
    if (!InExeCode(at))
        return;
    if (g_codeWriteCount == _countof(g_codeWrites))
    {
        SpeedLog("  patch guard: too many code writes to track, %X is not excluded from the scan", at);
        return;
    }
    g_codeWrites[g_codeWriteCount].at = at;
    g_codeWrites[g_codeWriteCount].n = (DWORD)n;
    ++g_codeWriteCount;
}

static bool Poke(DWORD at, const BYTE *bytes, size_t n)
{
    DWORD old = 0;
    if (!VirtualProtect((void *)at, n, PAGE_EXECUTE_READWRITE, &old))
        return false;
    memcpy((void *)at, bytes, n);
    VirtualProtect((void *)at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, n);
    RecordCodeWrite(at, n);
    return true;
}

static const BYTE *OriginalBytes(DWORD at, size_t n)
{
    static bool s_mapped;
    static const BYTE *s_view;
    static DWORD s_size;
    if (!s_mapped)
    {
        s_mapped = true;
        char path[MAX_PATH];
        DWORD len = GetModuleFileNameA(NULL, path, sizeof(path));
        HANDLE file = len && len < sizeof(path) ? CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                                                              OPEN_EXISTING, 0, NULL)
                                                : INVALID_HANDLE_VALUE;
        if (file != INVALID_HANDLE_VALUE)
        {
            s_size = GetFileSize(file, NULL);
            HANDLE map = CreateFileMappingA(file, NULL, PAGE_READONLY, 0, 0, NULL);
            if (map)
            {
                s_view = (const BYTE *)MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
                CloseHandle(map);
            }
            CloseHandle(file);
        }
        if (!s_view)
            SpeedLog("  patch guard: cannot read the game exe, no patches applied");
    }
    if (!s_view || s_size < sizeof(IMAGE_DOS_HEADER))
        return NULL;
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)s_view;
    if ((DWORD)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS32) > s_size)
        return NULL;
    const IMAGE_NT_HEADERS32 *nt = (const IMAGE_NT_HEADERS32 *)(s_view + dos->e_lfanew);
    const IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    if ((const BYTE *)(sec + nt->FileHeader.NumberOfSections) > s_view + s_size)
        return NULL;
    DWORD rva = at - nt->OptionalHeader.ImageBase;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i)
    {
        if (rva < sec[i].VirtualAddress || rva + n > sec[i].VirtualAddress + sec[i].SizeOfRawData)
            continue;
        DWORD off = sec[i].PointerToRawData + (rva - sec[i].VirtualAddress);
        return off + n <= s_size ? s_view + off : NULL;
    }
    return NULL;
}

static bool SiteIsOurs(DWORD at, const BYTE *bytes, size_t n)
{
    const BYTE *orig = OriginalBytes(at, n);
    if (!orig || IsBadReadPtr((const void *)at, n))
        return false;
    return memcmp((const void *)at, orig, n) == 0 || memcmp(bytes, orig, n) == 0;
}

struct PendingWrite
{
    DWORD at;
    size_t n;
    BYTE bytes[32];
};

static PendingWrite g_pending[16];
static int g_pendingCount;
static bool g_collecting;
static bool g_collectFailed;

bool WriteBytes(DWORD at, const BYTE *bytes, size_t n)
{
    if (!SiteIsOurs(at, bytes, n))
    {
        SpeedLog("  site %X was already changed by another mod, left alone", at);
        g_collectFailed = true;
        return false;
    }
    if (!g_collecting)
        return Poke(at, bytes, n);
    if (g_pendingCount >= _countof(g_pending) || n > sizeof(g_pending[0].bytes))
    {
        SpeedLog("  site %X: too many writes in one patch", at);
        g_collectFailed = true;
        return false;
    }
    PendingWrite &w = g_pending[g_pendingCount++];
    w.at = at;
    w.n = n;
    memcpy(w.bytes, bytes, n);
    return true;
}

static bool WriteBranch(BYTE opcode, DWORD at, const void *target, size_t len)
{
    BYTE patch[32];
    if (len < 5 || len > sizeof(patch))
        return false;
    patch[0] = opcode;
    *(DWORD *)(patch + 1) = (DWORD)target - (at + 5);
    memset(patch + 5, 0x90, len - 5);
    return WriteBytes(at, patch, len);
}

bool WriteCall(DWORD at, const void *target, size_t len)
{
    return WriteBranch(0xE8, at, target, len);
}

bool WriteJmp(DWORD at, const void *target, size_t len)
{
    return WriteBranch(0xE9, at, target, len);
}

static const HookBounds *BoundsFor(DWORD at)
{
    DWORD stamp = ExeHeaders()->FileHeader.TimeDateStamp;
    for (int i = 0; i < _countof(kHookBounds); ++i)
        if (kHookBounds[i].stamp == stamp && at - kHookBounds[i].start < kHookBounds[i].end - kHookBounds[i].start)
            return &kHookBounds[i];
    return NULL;
}

typedef BOOL(__cdecl *WroteFn)(DWORD at);

struct OurWriters
{
    WroteFn fn[8];
    int count;
};

static void FindOurWriters(OurWriters *w)
{
    w->count = 0;
    w->fn[w->count++] = PatchGuard_Wrote;
    HMODULE self = NULL;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)&FindOurWriters, &self);
    for (int i = 0; i < _countof(kSidecars) && w->count < _countof(w->fn); ++i)
    {
        HMODULE mod = GetModuleHandleA(kSidecars[i]);
        WroteFn fn = !mod || mod == self ? NULL : (WroteFn)GetProcAddress(mod, "PatchGuard_Wrote");
        if (fn)
            w->fn[w->count++] = fn;
    }
}

static bool WeWrote(const OurWriters *w, DWORD at)
{
    for (int i = 0; i < w->count; ++i)
        if (w->fn[i](at))
            return true;
    return false;
}

static void ModuleName(DWORD at, char *out, size_t size)
{
    HMODULE mod = NULL;
    char path[MAX_PATH];
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)at, &mod) ||
        !GetModuleFileNameA(mod, path, sizeof(path)))
    {
        lstrcpynA(out, "no module", (int)size);
        return;
    }
    const char *file = strrchr(path, '\\');
    lstrcpynA(out, file ? file + 1 : path, (int)size);
}

static void ReportChange(const char *name, const HookBounds *b, DWORD at, DWORD n)
{
    const BYTE *p = (const BYTE *)at;
    const char *guessed = b->guessed ? ", bounds guessed" : "";
    if (n >= 5 && (p[0] == 0xE8 || p[0] == 0xE9))
    {
        DWORD target = at + 5 + *(const int *)(p + 1);
        char module[64];
        ModuleName(target, module, sizeof(module));
        SpeedLog("  %s: another mod changed %d bytes at %X in function %X-%X%s, a %s to %X in %s", name, n, at,
                 b->start, b->end, guessed, p[0] == 0xE8 ? "call" : "jump", target, module);
    }
    else
        SpeedLog("  %s: another mod changed %d bytes at %X in function %X-%X%s", name, n, at, b->start, b->end,
                 guessed);
}

static void ScanFunction(const char *name, const HookBounds *b, const OurWriters *w)
{
    DWORD len = b->end - b->start;
    const BYTE *orig = OriginalBytes(b->start, len);
    if (!orig || IsBadReadPtr((const void *)b->start, len))
        return;
    const BYTE *mem = (const BYTE *)b->start;
    for (DWORD i = 0; i < len;)
    {
        if (mem[i] == orig[i] || WeWrote(w, b->start + i))
        {
            ++i;
            continue;
        }
        DWORD run = i;
        DWORD branchEnd = mem[i] == 0xE8 || mem[i] == 0xE9 ? i + 5 : i;
        while (i < len && (i < branchEnd || (mem[i] != orig[i] && !WeWrote(w, b->start + i))))
            ++i;
        ReportChange(name, b, b->start + run, i - run);
    }
}

static void ScanHookedFunctions(const char *name)
{
    OurWriters w;
    FindOurWriters(&w);
    const HookBounds *scanned[_countof(g_pending)];
    int scannedCount = 0;
    for (int i = 0; i < g_pendingCount; ++i)
    {
        DWORD at = g_pending[i].at;
        if (!InExeCode(at))
            continue;
        const HookBounds *b = BoundsFor(at);
        if (!b)
        {
            SpeedLog("  %s: no function bounds for %X, not scanned for other mods", name, at);
            continue;
        }
        bool seen = b->start == at;
        for (int j = 0; j < scannedCount && !seen; ++j)
            seen = scanned[j] == b;
        if (seen)
            continue;
        scanned[scannedCount++] = b;
        ScanFunction(name, b, &w);
    }
}

bool InstallPatch(const char *name, void (*install)())
{
    g_collecting = true;
    g_collectFailed = false;
    g_pendingCount = 0;
    install();
    g_collecting = false;
    if (g_collectFailed)
    {
        SpeedLog("  %s off, because another mod changed its code first", name);
        return false;
    }
    for (int i = 0; i < g_pendingCount; ++i)
        Poke(g_pending[i].at, g_pending[i].bytes, g_pending[i].n);
    ScanHookedFunctions(name);
    return g_pendingCount > 0;
}
