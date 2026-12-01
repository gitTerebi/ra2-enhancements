#pragma once
#include <windows.h>
#include <string.h>
#include <intrin.h>
#include "patchguard.h"

namespace FastBlit
{
    static const DWORD kZBuffer = 0x00887644;
    static const DWORD kABuffer = 0x0087E8A4;

    struct RingBuffer
    {
        BYTE pad[0x1C];
        BYTE *end;
        DWORD size;
    };

    typedef void(__fastcall *RleFn)(BYTE *, void *, void *, const BYTE *, int, int, int, WORD *, WORD *, int, int,
                                     const signed char *);
    typedef void(__fastcall *LinearFn)(BYTE *, void *, WORD *, const BYTE *, int, int, WORD *, WORD *, int, int);

    static inline int Remaining(const BYTE *p, const BYTE *end)
    {
        return p < end ? (int)(((DWORD)(end - p) + 1) >> 1) : 0;
    }

    static inline const WORD *Shade(const BYTE *self, int aLvl)
    {
        int level = (int)((DWORD)(aLvl > 0 ? aLvl : 0) * 261u) >> 11;
        if (level > 0xFE)
            level = 0xFE;
        return (const WORD *)(*(BYTE *const *)(self + 8) + level * 0x200);
    }

    static inline const BYTE *SkipRuns(const BYTE *src, int &skip)
    {
        do
        {
            BYTE b = *src++;
            skip -= b ? 1 : *src++;
        } while (skip > 0);
        return src;
    }

    template <bool Alpha, class Px>
    static __forceinline void RleZ(WORD *dst, const BYTE *src, int length, int skip, int zMin, WORD *zBuf, WORD *aBuf,
                                   const signed char *zs, Px px)
    {
        const RingBuffer *zr = *(RingBuffer **)kZBuffer;
        const RingBuffer *ar = Alpha ? *(RingBuffer **)kABuffer : NULL;
        BYTE *zp = (BYTE *)zBuf;
        BYTE *ap = (BYTE *)aBuf;
        if (skip > 0)
        {
            src = SkipRuns(src, skip);
            int over = -skip;
            dst += over;
            length -= over;
            zp += over * 2;
            if (zp >= zr->end)
                zp -= zr->size;
            if (Alpha)
            {
                ap += over * 2;
                if (ap >= ar->end)
                    ap -= ar->size;
            }
        }
        const BYTE *zEnd = zr->end;
        const BYTE *aEnd = Alpha ? ar->end : NULL;
        int i = 0;
        while (i < length)
        {
            int room = Remaining(zp + i * 2, zEnd);
            if (Alpha)
            {
                int aRoom = Remaining(ap + i * 2, aEnd);
                if (aRoom < room)
                    room = aRoom;
            }
            int limit = i + room;
            if (limit > length)
                limit = length;
            WORD *z = (WORD *)zp;
            const WORD *a = (const WORD *)ap;
            do
            {
                BYTE b = *src++;
                if (!b)
                {
                    i += *src++;
                    continue;
                }
                int depth = zMin - zs[i];
                if (depth < (int)z[i])
                    px(dst + i, b, z + i, depth, a + i);
                ++i;
            } while (i < limit);
            if (zp + i * 2 >= zEnd)
                zp -= zr->size;
            if (Alpha && ap + i * 2 >= aEnd)
                ap -= ar->size;
        }
    }

    template <class Px>
    static __forceinline void Linear(WORD *dst, const BYTE *src, int length, int zMin, WORD *zBuf, WORD *aBuf, Px px)
    {
        const RingBuffer *zr = *(RingBuffer **)kZBuffer;
        const RingBuffer *ar = *(RingBuffer **)kABuffer;
        BYTE *zp = (BYTE *)zBuf;
        BYTE *ap = (BYTE *)aBuf;
        const BYTE *zEnd = zr->end;
        const BYTE *aEnd = ar->end;
        int i = 0;
        while (i < length)
        {
            int room = Remaining(zp + i * 2, zEnd);
            int aRoom = Remaining(ap + i * 2, aEnd);
            int limit = i + (aRoom < room ? aRoom : room);
            if (limit > length)
                limit = length;
            const WORD *z = (const WORD *)zp;
            const WORD *a = (const WORD *)ap;
            do
            {
                BYTE b = src[i];
                if (zMin < (int)z[i] && b)
                    px(dst + i, b, a + i);
                ++i;
            } while (i < limit);
            if (zp + i * 2 >= zEnd)
                zp -= zr->size;
            if (ap + i * 2 >= aEnd)
                ap -= ar->size;
        }
    }

    static void __fastcall RleXlatAlphaZRead(BYTE *self, void *, void *dst, const BYTE *src, int length, int skip,
                                             int zMin, WORD *zBuf, WORD *aBuf, int aLvl, int, const signed char *zs)
    {
        const WORD *shade = Shade(self, aLvl);
        const WORD *data = *(const WORD **)(self + 4);
        RleZ<true>((WORD *)dst, src, length, skip, zMin, zBuf, aBuf, zs,
                   [=](WORD *d, BYTE b, WORD *, int, const WORD *a) { *d = data[shade[*a] | b]; });
    }

    static void __fastcall RleXlatAlphaZReadWrite(BYTE *self, void *, void *dst, const BYTE *src, int length, int skip,
                                                  int zMin, WORD *zBuf, WORD *aBuf, int aLvl, int,
                                                  const signed char *zs)
    {
        const WORD *shade = Shade(self, aLvl);
        const WORD *data = *(const WORD **)(self + 4);
        RleZ<true>((WORD *)dst, src, length, skip, zMin, zBuf, aBuf, zs,
                   [=](WORD *d, BYTE b, WORD *z, int depth, const WORD *a) {
                       *d = data[shade[*a] | b];
                       *z = (WORD)depth;
                   });
    }

    static void __fastcall RleLucent25AlphaZRead(BYTE *self, void *, void *dst, const BYTE *src, int length, int skip,
                                                 int zMin, WORD *zBuf, WORD *aBuf, int aLvl, int,
                                                 const signed char *zs)
    {
        const WORD *shade = Shade(self, aLvl);
        const WORD *data = *(const WORD **)(self + 4);
        WORD mask = *(const WORD *)(self + 0xC);
        RleZ<true>((WORD *)dst, src, length, skip, zMin, zBuf, aBuf, zs,
                   [=](WORD *d, BYTE b, WORD *, int, const WORD *a) {
                       WORD s = data[shade[*a] | b];
                       *d = (WORD)(((s >> 2) & mask) * 3 + ((*d >> 2) & mask));
                   });
    }

    static void __fastcall RleLucent50AlphaZRead(BYTE *self, void *, void *dst, const BYTE *src, int length, int skip,
                                                 int zMin, WORD *zBuf, WORD *aBuf, int aLvl, int,
                                                 const signed char *zs)
    {
        const WORD *shade = Shade(self, aLvl);
        const WORD *data = *(const WORD **)(self + 4);
        WORD mask = *(const WORD *)(self + 0xC);
        RleZ<true>((WORD *)dst, src, length, skip, zMin, zBuf, aBuf, zs,
                   [=](WORD *d, BYTE b, WORD *, int, const WORD *a) {
                       WORD s = data[shade[*a] | b];
                       *d = (WORD)(((s >> 1) & mask) + ((*d >> 1) & mask));
                   });
    }

    static void __fastcall RleLucent25AlphaZReadRounded(BYTE *self, void *, void *dst, const BYTE *src, int length,
                                                        int skip, int zMin, WORD *zBuf, WORD *aBuf, int aLvl, int,
                                                        const signed char *zs)
    {
        const WORD *shade = Shade(self, aLvl);
        const WORD *data = *(const WORD **)(self + 4);
        RleZ<true>((WORD *)dst, src, length, skip, zMin, zBuf, aBuf, zs,
                   [=](WORD *d, BYTE b, WORD *, int depth, const WORD *a) {
                       DWORD s = *(const DWORD *)(data + (shade[*a] | b));
                       DWORD t = *(const DWORD *)d;
                       DWORD m = ((DWORD)depth & 0xFFFF0000u) | 0xF7DEu;
                       DWORD half = (s | t) - (((s ^ t) & m) >> 1);
                       DWORD c = s ^ half;
                       *d = (WORD)((half | c) - ((c & m) >> 1));
                   });
    }

    static void __fastcall RleLucent50AlphaZReadRounded(BYTE *self, void *, void *dst, const BYTE *src, int length,
                                                        int skip, int zMin, WORD *zBuf, WORD *aBuf, int aLvl, int,
                                                        const signed char *zs)
    {
        const WORD *shade = Shade(self, aLvl);
        const WORD *data = *(const WORD **)(self + 4);
        RleZ<true>((WORD *)dst, src, length, skip, zMin, zBuf, aBuf, zs,
                   [=](WORD *d, BYTE b, WORD *, int, const WORD *a) {
                       WORD s = data[shade[*a] | b];
                       *d = (WORD)((s | *d) - (((s ^ *d) & 0xF7DE) >> 1));
                   });
    }

    static void __fastcall RleDarkenZRead(BYTE *self, void *, void *dst, const BYTE *src, int length, int skip,
                                          int zMin, WORD *zBuf, WORD *aBuf, int, int, const signed char *zs)
    {
        WORD mask = *(const WORD *)(self + 4);
        RleZ<false>((WORD *)dst, src, length, skip, zMin, zBuf, aBuf, zs,
                    [=](WORD *d, BYTE, WORD *, int, const WORD *) { *d = (WORD)((*d >> 1) & mask); });
    }

    static void __fastcall RleXlatByte(BYTE *self, void *, void *dest, const BYTE *src, int length, int skip, int,
                                       WORD *, WORD *, int, int, const signed char *)
    {
        BYTE *dst = (BYTE *)dest;
        if (skip > 0)
        {
            src = SkipRuns(src, skip);
            dst -= skip;
            length += skip;
        }
        const BYTE *table = *(const BYTE **)(self + 4);
        int i = 0;
        while (i < length)
        {
            BYTE b = *src++;
            if (!b)
            {
                i += *src++;
                continue;
            }
            dst[i++] = table[b];
        }
    }

    static void __fastcall XlatAlphaZRead(BYTE *self, void *, WORD *dst, const BYTE *src, int length, int zMin,
                                          WORD *zBuf, WORD *aBuf, int aLvl, int)
    {
        const WORD *shade = Shade(self, aLvl);
        const WORD *data = *(const WORD **)(self + 4);
        Linear(dst, src, length, zMin, zBuf, aBuf,
               [=](WORD *d, BYTE b, const WORD *a) { *d = data[shade[*a] | b]; });
    }

    static void __fastcall Lucent25AlphaZRead(BYTE *self, void *, WORD *dst, const BYTE *src, int length, int zMin,
                                              WORD *zBuf, WORD *aBuf, int aLvl, int)
    {
        const WORD *shade = Shade(self, aLvl);
        const WORD *data = *(const WORD **)(self + 4);
        WORD mask = *(const WORD *)(self + 0xC);
        Linear(dst, src, length, zMin, zBuf, aBuf, [=](WORD *d, BYTE b, const WORD *a) {
            WORD s = data[shade[*a] | b];
            *d = (WORD)(((s >> 2) & mask) * 3 + ((*d >> 2) & mask));
        });
    }

    struct Site
    {
        DWORD at;
        DWORD n;
        const BYTE *bytes;
    };

    struct Variant
    {
        void *fast;
        const Site *sites;
        int count;
    };

    static const BYTE kPhobos25Blend[] = {
        0x66, 0xBE, 0xDE, 0xF7, 0x66, 0x8B, 0x0A, 0x31, 0xC0, 0x66, 0x8B, 0x44, 0x4D, 0x00, 0x8B, 0x4C, 0x24, 0x18,
        0x81, 0xE1, 0xFF, 0x00, 0x00, 0x00, 0x8B, 0x6C, 0x24, 0x2C, 0x09, 0xC8, 0x8B, 0x4C, 0x24, 0x10, 0x8B, 0x49,
        0x04, 0x8B, 0x04, 0x41, 0x89, 0xC1, 0x33, 0x0F, 0x21, 0xF1, 0xD1, 0xE9, 0x50, 0x0B, 0x07, 0x29, 0xC8, 0x59,
        0x31, 0xC1, 0x09, 0xC8, 0x21, 0xF1, 0xD1, 0xE9, 0x29, 0xC8, 0x66, 0x89, 0x07, 0x47, 0x47};
    static const BYTE kPhobos50Mask[] = {0x66, 0xBA, 0xDE, 0xF7};
    static const BYTE kPhobos50Blend[] = {0x8B, 0x04, 0x41, 0x89, 0xC1, 0x33, 0x0B, 0x21, 0xD1, 0xD1,
                                          0xE9, 0x0B, 0x03, 0x29, 0xC8, 0x90, 0x90, 0x90, 0x90};
    static const Site kPhobos25Sites[] = {{0x004989EE, sizeof(kPhobos25Blend), kPhobos25Blend}};
    static const Site kPhobos50Sites[] = {{0x004987F7, sizeof(kPhobos50Mask), kPhobos50Mask},
                                          {0x00498817, sizeof(kPhobos50Blend), kPhobos50Blend}};
    static const Variant kPhobos25 = {(void *)RleLucent25AlphaZReadRounded, kPhobos25Sites, _countof(kPhobos25Sites)};
    static const Variant kPhobos50 = {(void *)RleLucent50AlphaZReadRounded, kPhobos50Sites, _countof(kPhobos50Sites)};

    struct Entry
    {
        const char *name;
        DWORD slot;
        DWORD stock;
        DWORD size;
        void *fast;
        const Variant *phobos;
        bool rle;
        int dstBytes;
        bool zWrite;
        bool picked;
        long calls, mismatched, unchecked;
        unsigned __int64 stockCycles, fastCycles, pixels;
    };

    static Entry g_entries[] = {
        {"RLE xlat alpha zread", 0x007E5424, 0x00497FD0, 0x17D, (void *)RleXlatAlphaZRead, NULL, true, 2, false},
        {"RLE xlat alpha zread zwrite", 0x007E53A4, 0x004990E0, 0x19F, (void *)RleXlatAlphaZReadWrite, NULL, true, 2,
         true},
        {"lucent25 alpha zread", 0x007E5694, 0x00495250, 0x10B, (void *)Lucent25AlphaZRead, NULL, false, 2, false},
        {"xlat alpha zread", 0x007E56F4, 0x00494B60, 0xDA, (void *)XlatAlphaZRead, NULL, false, 2, false},
        {"RLE xlat 8-bit", 0x007E5B04, 0x00491820, 0x7E, (void *)RleXlatByte, NULL, true, 1, false},
        {"RLE lucent25 alpha zread", 0x007E53E4, 0x004988C0, 0x1BB, (void *)RleLucent25AlphaZRead, &kPhobos25, true,
         2, false},
        {"RLE darken zread", 0x007E5544, 0x00496820, 0xCB, (void *)RleDarkenZRead, NULL, true, 2, false},
        {"RLE lucent50 alpha zread", 0x007E53F4, 0x004986D0, 0x1AC, (void *)RleLucent50AlphaZRead, &kPhobos50, true,
         2, false},
    };

    static DWORD FirstChange(DWORD start, DWORD size, const Site *sites, int count)
    {
        const BYTE *orig = OriginalBytes(start, size);
        if (!orig || IsBadReadPtr((const void *)start, size))
            return start;
        const BYTE *mem = (const BYTE *)start;
        for (DWORD i = 0; i < size; ++i)
        {
            BYTE want = orig[i];
            for (int s = 0; s < count; ++s)
                if (start + i - sites[s].at < sites[s].n)
                    want = sites[s].bytes[start + i - sites[s].at];
            if (mem[i] != want)
                return start + i;
        }
        return 0;
    }

    static bool g_check;

    static void Pick(Entry &e)
    {
        e.picked = true;
        DWORD changed = FirstChange(e.stock, e.size, NULL, 0);
        if (!changed)
            return;
        if (e.phobos && !FirstChange(e.stock, e.size, e.phobos->sites, e.phobos->count))
        {
            e.fast = e.phobos->fast;
            SpeedLog("  fast blitter, %s uses Phobos rounding", e.name);
            return;
        }
        e.fast = (void *)e.stock;
        SpeedLog("  fast blitter, %s off, because another mod changed its code at %X", e.name, changed);
    }

    static void PointSlot(const Entry &e)
    {
        DWORD old = 0;
        if (VirtualProtect((void *)e.slot, sizeof(DWORD), PAGE_READWRITE, &old))
        {
            *(void **)e.slot = e.fast;
            VirtualProtect((void *)e.slot, sizeof(DWORD), old, &old);
        }
    }

    static BYTE g_dstBefore[16384], g_dstFirst[16384];
    static WORD g_zBefore[8192], g_zFirst[8192];

    static inline WORD *ZAt(WORD *zBuf, int k)
    {
        const RingBuffer *zr = *(RingBuffer **)kZBuffer;
        BYTE *p = (BYTE *)zBuf + k * 2;
        if (p >= zr->end)
            p -= zr->size;
        return (WORD *)p;
    }

    static void CopyZ(WORD *zBuf, int length, WORD *to)
    {
        for (int k = 0; k < length; ++k)
            to[k] = *ZAt(zBuf, k);
    }

    static void RestoreZ(WORD *zBuf, int length, const WORD *from)
    {
        for (int k = 0; k < length; ++k)
            *ZAt(zBuf, k) = from[k];
    }

    static bool Checkable(const Entry &e, int length, WORD *zBuf)
    {
        if (length <= 0 || length > _countof(g_zBefore))
            return false;
        if (!e.zWrite)
            return true;
        const RingBuffer *zr = *(RingBuffer **)kZBuffer;
        BYTE *p = (BYTE *)zBuf;
        return p < zr->end && p >= zr->end - zr->size && (DWORD)length * 2 < zr->size;
    }

    template <class Run>
    static void Compare(Entry &e, void *dst, int length, WORD *zBuf, Run run)
    {
        ++e.calls;
        if (!Checkable(e, length, zBuf))
        {
            ++e.unchecked;
            run(false);
            return;
        }
        size_t bytes = (size_t)length * e.dstBytes;
        memcpy(g_dstBefore, dst, bytes);
        if (e.zWrite)
            CopyZ(zBuf, length, g_zBefore);
        bool fastFirst = (e.calls & 1) != 0;
        unsigned __int64 t0 = __rdtsc();
        run(fastFirst);
        unsigned __int64 t1 = __rdtsc();
        memcpy(g_dstFirst, dst, bytes);
        memcpy(dst, g_dstBefore, bytes);
        if (e.zWrite)
        {
            CopyZ(zBuf, length, g_zFirst);
            RestoreZ(zBuf, length, g_zBefore);
        }
        unsigned __int64 t2 = __rdtsc();
        run(!fastFirst);
        unsigned __int64 t3 = __rdtsc();
        (fastFirst ? e.fastCycles : e.stockCycles) += t1 - t0;
        (fastFirst ? e.stockCycles : e.fastCycles) += t3 - t2;
        e.pixels += length;
        bool same = memcmp(g_dstFirst, dst, bytes) == 0;
        if (e.zWrite)
            for (int k = 0; same && k < length; ++k)
                same = *ZAt(zBuf, k) == g_zFirst[k];
        if (!same)
        {
            ++e.mismatched;
            if (!fastFirst)
            {
                memcpy(dst, g_dstFirst, bytes);
                if (e.zWrite)
                    RestoreZ(zBuf, length, g_zFirst);
            }
        }
        if (e.calls % 200000 == 0)
            SpeedLog("  fast blitter check, %s: %ld calls, %ld mismatched, %ld unchecked, %lu px, fast/stock %lu%%",
                     e.name, e.calls, e.mismatched, e.unchecked, (DWORD)e.pixels,
                     (DWORD)(e.fastCycles * 100 / (e.stockCycles ? e.stockCycles : 1)));
    }

    template <int N>
    static void __fastcall CheckedRle(BYTE *self, void *, void *dst, const BYTE *src, int length, int skip, int zMin,
                                      WORD *zBuf, WORD *aBuf, int aLvl, int warp, const signed char *zs)
    {
        Entry &e = g_entries[N];
        if (!e.picked)
            Pick(e);
        Compare(e, dst, length, zBuf, [&](bool fast) {
            ((RleFn)(fast ? (DWORD)e.fast : e.stock))(self, NULL, dst, src, length, skip, zMin, zBuf, aBuf, aLvl,
                                                       warp, zs);
        });
    }

    template <int N>
    static void __fastcall CheckedLinear(BYTE *self, void *, WORD *dst, const BYTE *src, int length, int zMin,
                                         WORD *zBuf, WORD *aBuf, int aLvl, int warp)
    {
        Entry &e = g_entries[N];
        if (!e.picked)
            Pick(e);
        Compare(e, dst, length, zBuf, [&](bool fast) {
            ((LinearFn)(fast ? (DWORD)e.fast : e.stock))(self, NULL, dst, src, length, zMin, zBuf, aBuf, aLvl, warp);
        });
    }

    template <int N>
    static void __fastcall FirstRle(BYTE *self, void *, void *dst, const BYTE *src, int length, int skip, int zMin,
                                    WORD *zBuf, WORD *aBuf, int aLvl, int warp, const signed char *zs)
    {
        Entry &e = g_entries[N];
        Pick(e);
        PointSlot(e);
        ((RleFn)e.fast)(self, NULL, dst, src, length, skip, zMin, zBuf, aBuf, aLvl, warp, zs);
    }

    template <int N>
    static void __fastcall FirstLinear(BYTE *self, void *, WORD *dst, const BYTE *src, int length, int zMin,
                                       WORD *zBuf, WORD *aBuf, int aLvl, int warp)
    {
        Entry &e = g_entries[N];
        Pick(e);
        PointSlot(e);
        ((LinearFn)e.fast)(self, NULL, dst, src, length, zMin, zBuf, aBuf, aLvl, warp);
    }

    template <int N>
    static void InstallOne()
    {
        const Entry &e = g_entries[N];
        DWORD target = (DWORD)(g_check  ? (e.rle ? (void *)CheckedRle<N> : (void *)CheckedLinear<N>)
                               : e.rle ? (void *)FirstRle<N>
                                       : (void *)FirstLinear<N>);
        WriteBytes(e.slot, (const BYTE *)&target, sizeof(target));
    }

    inline int Install()
    {
        g_check = DdrawIniFlag("fastblitcheck");
        int ready = 0;
        ready += InstallPatch("fast blitter, RLE xlat alpha zread", InstallOne<0>);
        ready += InstallPatch("fast blitter, RLE xlat alpha zread zwrite", InstallOne<1>);
        ready += InstallPatch("fast blitter, lucent25 alpha zread", InstallOne<2>);
        ready += InstallPatch("fast blitter, xlat alpha zread", InstallOne<3>);
        ready += InstallPatch("fast blitter, RLE xlat 8-bit", InstallOne<4>);
        ready += InstallPatch("fast blitter, RLE lucent25 alpha zread", InstallOne<5>);
        ready += InstallPatch("fast blitter, RLE darken zread", InstallOne<6>);
        ready += InstallPatch("fast blitter, RLE lucent50 alpha zread", InstallOne<7>);
        return ready;
    }
}
