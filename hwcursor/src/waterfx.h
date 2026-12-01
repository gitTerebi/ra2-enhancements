#pragma once
#include <windows.h>
#include <math.h>
#include <string.h>
#include <emmintrin.h>
#include "patchguard.h"

namespace WaterFx
{
    struct Profile
    {
        DWORD tempSurface, viewBounds, tactical, tilePassCall, tilePass, cellDrawCalls[3], cellDraw;
        DWORD isTileWater, waterSetStart, mapInstance, getCellAt, invalidCell, registerDirty, passesUnlock;
        DWORD coordsToClient, technoItems, technoCount;
        BYTE passesUnlockBytes[11];
        int isOnMap, inLimbo, onBridge, isAlive, location, cloak;
    };
    static const Profile kRA2 = {
        0x0083995C, 0x00839630, 0x0083996C, 0x006A4D26, 0x006A3670, {0x006A7E3F, 0x006A860E, 0x006A8856}, 0x00475680,
        0x0047A270, 0x00A52580, 0x008324E0, 0x00548070, 0x00A6F9F8, 0x006A3020, 0x006A4DDF,
        0x006A29D0, 0x00A40C24, 0x00A40C30,
        {0x8B, 0x0D, 0x5C, 0x99, 0x83, 0x00, 0x8B, 0x11, 0xFF, 0x52, 0x60},
        0x74, 0x76, 0x79, 0x7D, 0x88, 0x1B8
    };
    static const Profile kYR = {
        0x00887314, 0x00886FA0, 0x00887324, 0x006D449D, 0x006D2DE0, {0x006D77FF, 0x006D7FCE, 0x006D8216}, 0x00480350,
        0x00485060, 0x00AA0738, 0x0087F7E8, 0x005657A0, 0x00ABDC50, 0x006D2790, 0x006D4556,
        0x006D2140, 0x00A8EC7C, 0x00A8EC88,
        {0x8B, 0x0D, 0x14, 0x73, 0x88, 0x00, 0x8B, 0x11, 0xFF, 0x52, 0x60},
        0x74, 0x81, 0x8C, 0x90, 0x9C, 0x220
    };
    static const Profile *g_p;
    static const WORD kUnwritten = 0xF81F;
    static const int kTileW = 60, kTileH = 30;
    static const float kFadeCells = 0.5f;
    static const signed char kNeighbours[8][2] = {{0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};
    static const int kLearnPad = 8;
    static const int kLearnW = kTileW + 2 * kLearnPad, kLearnH = kTileH + 2 * kLearnPad;
    static const int kLearnCells = 32;
    static const int kScrollPad = 64;
    static const int kMap = 256, kMask = kMap - 1;
    static const int kWaves = 14;
    static const int kLevelLeptons = 104;
    static const int kSamples = 2048;
    static const int kTracks = 128;
    static const int kStamps = kSamples * 3;
    static const int kBuckets = 1024;
    static const int kCellTable = 4096;
    static const double kWakeLife = 2.6;
    static const double kSampleGap = 0.07;
    static const int kBands = 4;
    static const double kBandGap = 1.0 / 30;

    typedef void (__thiscall *PassFn)(void *, int, int, int);
    typedef void (__thiscall *CellDrawFn)(void *, int *, int *, int);
    typedef char (__thiscall *IsWaterFn)(void *);
    typedef void *(__thiscall *GetCellAtFn)(void *, const short *);
    typedef void (__thiscall *RegisterDirtyFn)(void *, int, int, int, int, char);
    typedef BYTE *(__thiscall *LockFn)(void *, int, int);
    typedef void (__thiscall *UnlockFn)(void *);
    typedef int (__thiscall *IntFn)(void *);
    typedef bool (__thiscall *CoordsToClientFn)(void *, const int *, int *);

    struct Span
    {
        int x0, x1;
    };

    static bool g_inPass;
    static int g_learned;
    static BYTE g_learnHits[kLearnW * kLearnH];
    static long g_learnOutside;
    static bool g_ready;
    static Span g_rows[kTileH];
    static BYTE g_fade[256][kTileW * kTileH];
    struct Slope
    {
        signed char x, y;
    };

    struct Sample
    {
        float x, y, px, py;
        double t;
    };

    struct Track
    {
        void *obj;
        float x, y;
        double sampled, seen;
    };

    struct Stamp
    {
        int x, y, r2, rx, k, next;
    };

    struct CellLevel
    {
        DWORD key;
        int level;
    };

    static Slope g_swell[kMap * kMap], g_chop[kMap * kMap];
    static BYTE g_cloud[kMap * kMap];
    static short g_shadow[256];
    static const int kLitBias = 7 * 2 * 120;
    static short g_litF[2 * kLitBias + 1], g_litSpec[2 * kLitBias + 1];
    static Sample g_samples[kSamples];
    static int g_sampleHead;
    static Track g_tracks[kTracks];
    struct Phase
    {
        double t;
        int off[2][2];
        int cloudX, cloudY;
        unsigned glitter, foam;
        int stampCount;
        int buckets[kBuckets];
        Stamp stamps[kStamps];
    };

    struct Box
    {
        bool any;
        int x0, y0, x1, y1;
    };

    static Phase g_phase[kBands];
    static int g_band = -1, g_nextBand;
    static double g_nextRefresh;
    static Box g_seen, g_seenBefore;
    static CellLevel g_cellTables[2][kCellTable];
    static int g_cellWrite;
    static int g_foam[kTileW * kTileH];
    static bool g_cellFoam;
    static double g_now;
    static int g_ox, g_oy;
    static LARGE_INTEGER g_freq;

    static void WorldOrigin(int &ox, int &oy)
    {
        BYTE *tac = *(BYTE **)g_p->tactical;
        const int *view = (const int *)g_p->viewBounds;
        ox = tac ? *(int *)(tac + 0xB0) - view[0] : 0;
        oy = tac ? *(int *)(tac + 0xB4) - view[1] : 0;
    }

    static unsigned NextRandom(unsigned &seed)
    {
        seed = seed * 1103515245 + 12345;
        return seed >> 8;
    }

    static void BuildSlopes(Slope *map, unsigned seed, int minK, int maxK, int waves)
    {
        static float gx[kMap * kMap], gy[kMap * kMap];
        memset(gx, 0, sizeof(gx));
        memset(gy, 0, sizeof(gy));
        for (int w = 0; w < waves;)
        {
            int kx = (int)(NextRandom(seed) % (2 * maxK + 1)) - maxK;
            int ky = (int)(NextRandom(seed) % (2 * maxK + 1)) - maxK;
            int k2 = kx * kx + ky * ky;
            if (k2 < minK * minK || k2 > maxK * maxK)
                continue;
            ++w;
            float phase = NextRandom(seed) % 6283 / 1000.0f;
            float amp = 1.0f / sqrtf((float)k2);
            for (int y = 0; y < kMap; ++y)
                for (int x = 0; x < kMap; ++x)
                {
                    float c = cosf((kx * x + ky * y) * 6.2831853f / kMap + phase) * amp;
                    gx[y * kMap + x] += c * kx;
                    gy[y * kMap + x] += c * ky;
                }
        }
        float peak = 0;
        for (int i = 0; i < kMap * kMap; ++i)
            peak = max(peak, max(fabsf(gx[i]), fabsf(gy[i])));
        for (int i = 0; i < kMap * kMap; ++i)
        {
            map[i].x = (signed char)(gx[i] * 120 / peak);
            map[i].y = (signed char)(gy[i] * 120 / peak);
        }
    }

    static void BuildClouds(unsigned seed)
    {
        static float h[kMap * kMap];
        memset(h, 0, sizeof(h));
        for (int w = 0; w < 10;)
        {
            int kx = (int)(NextRandom(seed) % 7) - 3;
            int ky = (int)(NextRandom(seed) % 7) - 3;
            if (kx == 0 && ky == 0)
                continue;
            ++w;
            float phase = NextRandom(seed) % 6283 / 1000.0f;
            float amp = 1.0f / sqrtf((float)(kx * kx + ky * ky));
            for (int y = 0; y < kMap; ++y)
                for (int x = 0; x < kMap; ++x)
                    h[y * kMap + x] += cosf((kx * x + ky * y) * 6.2831853f / kMap + phase) * amp;
        }
        float lo = h[0], hi = h[0];
        for (int i = 0; i < kMap * kMap; ++i)
        {
            lo = min(lo, h[i]);
            hi = max(hi, h[i]);
        }
        for (int i = 0; i < kMap * kMap; ++i)
            g_cloud[i] = (BYTE)((h[i] - lo) * 255 / (hi - lo));
    }

    static unsigned Hash(int x, int y, unsigned slot)
    {
        unsigned h = (unsigned)x * 73856093u ^ (unsigned)y * 19349663u ^ slot * 83492791u;
        h ^= h >> 13;
        h *= 0x5BD1E995u;
        return h ^ h >> 15;
    }

    static DWORD CellKey(int cx, int cy)
    {
        return (DWORD)(cx & 0xFFFF) | (DWORD)(cy & 0xFFFF) << 16 | 0x80000000u;
    }

    static void RecordWaterCell(void *cell)
    {
        BYTE *c = (BYTE *)cell;
        DWORD key = CellKey(*(short *)(c + 0x24), *(short *)(c + 0x26));
        CellLevel *table = g_cellTables[g_cellWrite];
        for (DWORD i = key * 2654435761u >> 20, n = 0; n < kCellTable; ++n, i = (i + 1) & (kCellTable - 1))
            if (table[i].key == key || !table[i].key)
            {
                table[i].key = key;
                table[i].level = *(char *)(c + 0x11B);
                return;
            }
    }

    static bool WaterLevelAt(int cx, int cy, int &level)
    {
        DWORD key = CellKey(cx, cy);
        const CellLevel *table = g_cellTables[g_cellWrite ^ 1];
        for (DWORD i = key * 2654435761u >> 20, n = 0; n < kCellTable; ++n, i = (i + 1) & (kCellTable - 1))
        {
            if (!table[i].key)
                return false;
            if (table[i].key == key)
            {
                level = table[i].level;
                return true;
            }
        }
        return false;
    }

    static Track *TrackFor(void *obj)
    {
        Track *free = NULL;
        for (int i = 0; i < kTracks; ++i)
        {
            if (g_tracks[i].obj == obj)
                return &g_tracks[i];
            if (!free && (!g_tracks[i].obj || g_now - g_tracks[i].seen > 1.0))
                free = &g_tracks[i];
        }
        if (free)
            free->obj = NULL;
        return free;
    }

    static void UpdateWakes(void *tactical)
    {
        BYTE **items = *(BYTE ***)g_p->technoItems;
        int count = *(int *)g_p->technoCount;
        BYTE *tac = (BYTE *)tactical;
        for (int i = 0; items && i < count; ++i)
        {
            BYTE *o = items[i];
            if (!o || !o[g_p->isAlive] || o[g_p->inLimbo] || !o[g_p->isOnMap] || o[g_p->onBridge])
                continue;
            int cloak = *(int *)(o + g_p->cloak);
            if (cloak == 1 || cloak == 2)
                continue;
            const int *crd = (const int *)(o + g_p->location);
            int level;
            if (!WaterLevelAt(crd[0] >> 8, crd[1] >> 8, level) || crd[2] > level * kLevelLeptons + 80)
                continue;
            int client[2];
            ((CoordsToClientFn)g_p->coordsToClient)(tactical, crd, client);
            float wx = (float)(client[0] + *(int *)(tac + 0xB0)), wy = (float)(client[1] + *(int *)(tac + 0xB4));
            Track *t = TrackFor(o);
            if (!t)
                continue;
            if (!t->obj)
            {
                t->obj = o;
                t->x = wx;
                t->y = wy;
                t->sampled = g_now;
            }
            t->seen = g_now;
            if (g_now - t->sampled < kSampleGap)
                continue;
            float gx = wx - t->x, gy = (wy - t->y) * 2;
            float len = sqrtf(gx * gx + gy * gy);
            t->sampled = g_now;
            if (len < 1.5f)
                continue;
            Sample &s = g_samples[g_sampleHead];
            g_sampleHead = (g_sampleHead + 1) % kSamples;
            s.x = wx;
            s.y = wy;
            s.px = -gy / len;
            s.py = gx / len * 0.5f;
            s.t = g_now;
            t->x = wx;
            t->y = wy;
        }
    }

    static void AddStamp(Phase &p, float x, float y, float r, int strength)
    {
        if (p.stampCount >= kStamps || strength <= 0)
            return;
        Stamp &s = p.stamps[p.stampCount];
        s.x = (int)x;
        s.y = (int)y;
        s.r2 = max(1, (int)(r * r));
        s.rx = (int)r + 1;
        s.k = (strength << 12) / s.r2;
        unsigned b = ((unsigned)(s.x >> 6) * 31 + (unsigned)(s.y >> 5) * 17) & (kBuckets - 1);
        s.next = p.buckets[b];
        p.buckets[b] = p.stampCount++;
    }

    static void SetPhase(Phase &p, double t)
    {
        static const float kDrift[2][2] = {{-3, 5}, {9, 14}};
        p.t = t;
        for (int i = 0; i < 2; ++i)
        {
            p.off[i][0] = (int)(t * kDrift[i][0]);
            p.off[i][1] = (int)(t * kDrift[i][1]);
        }
        p.cloudX = (int)(t * 1.5);
        p.cloudY = (int)(t * 0.8);
        p.glitter = (unsigned)(t * 12);
        p.foam = (unsigned)(t * 8);
        p.stampCount = 0;
        for (int i = 0; i < kBuckets; ++i)
            p.buckets[i] = -1;
        for (int i = 0; i < kSamples; ++i)
        {
            const Sample &s = g_samples[i];
            double age = t - s.t;
            if (s.t <= 0 || age < 0 || age > kWakeLife)
                continue;
            float a = (float)age, fade = 1.0f - a / (float)kWakeLife;
            float spread = 5 + a * 16, r = 3 + a * 3.5f;
            int side = (int)(230 * fade * fade);
            AddStamp(p, s.x + s.px * spread, s.y + s.py * spread, r, side);
            AddStamp(p, s.x - s.px * spread, s.y - s.py * spread, r, side);
            if (a < 0.8f)
                AddStamp(p, s.x, s.y, 5 + a * 4, (int)(200 * (1 - a / 0.8f)));
        }
    }

    static void BuildCellFoam(const Phase &p, int wx, int wy)
    {
        g_cellFoam = false;
        if (!p.stampCount)
            return;
        int x0 = wx - 16, y0 = wy - 16, x1 = wx + kTileW + 16, y1 = wy + kTileH + 16;
        for (int by = y0 >> 5; by <= y1 >> 5; ++by)
            for (int bx = x0 >> 6; bx <= x1 >> 6; ++bx)
                for (int i = p.buckets[((unsigned)bx * 31 + (unsigned)by * 17) & (kBuckets - 1)]; i >= 0;
                     i = p.stamps[i].next)
                {
                    const Stamp &s = p.stamps[i];
                    if (s.x >> 6 != bx || s.y >> 5 != by || s.x < x0 || s.x > x1 || s.y < y0 || s.y > y1)
                        continue;
                    if (!g_cellFoam)
                    {
                        memset(g_foam, 0, sizeof(g_foam));
                        g_cellFoam = true;
                    }
                    int ry = s.rx / 2 + 1;
                    int c0 = max(s.x - s.rx - wx, 0), c1 = min(s.x + s.rx - wx + 1, kTileW);
                    int r0 = max(s.y - ry - wy, 0), r1 = min(s.y + ry - wy + 1, kTileH);
                    for (int r = r0; r < r1; ++r)
                    {
                        int dy = (wy + r - s.y) * 2, dy2 = dy * dy;
                        if (dy2 >= s.r2)
                            continue;
                        int *out = g_foam + r * kTileW;
                        for (int c = c0; c < c1; ++c)
                        {
                            int dx = wx + c - s.x, d2 = dx * dx + dy2;
                            if (d2 < s.r2)
                                out[c] += (s.r2 - d2) * s.k >> 12;
                        }
                    }
                }
    }

    static void Learn(BYTE *bits, int pitch, int sw, int sh, int x, int y, int *clip, void *cell, int *pos, int skip)
    {
        int bx = x - kLearnPad, by = y - kLearnPad;
        bool inside = bx >= 0 && by >= 0 && bx + kLearnW <= sw && by + kLearnH <= sh && x >= clip[0] &&
                      y >= clip[1] && x + kTileW <= clip[0] + clip[2] && y + kTileH <= clip[1] + clip[3];
        static WORD saved[kLearnW * kLearnH];
        if (inside)
            for (int r = 0; r < kLearnH; ++r)
            {
                WORD *row = (WORD *)(bits + (by + r) * pitch) + bx;
                memcpy(saved + r * kLearnW, row, kLearnW * sizeof(WORD));
                for (int i = 0; i < kLearnW; ++i)
                    row[i] = kUnwritten;
            }
        ((CellDrawFn)g_p->cellDraw)(cell, pos, clip, skip);
        if (!inside)
            return;
        for (int r = 0; r < kLearnH; ++r)
        {
            WORD *row = (WORD *)(bits + (by + r) * pitch) + bx;
            for (int i = 0; i < kLearnW; ++i)
                if (row[i] == kUnwritten)
                    row[i] = saved[r * kLearnW + i];
                else if (r < kLearnPad || r >= kLearnPad + kTileH || i < kLearnPad || i >= kLearnPad + kTileW)
                    ++g_learnOutside;
                else
                    ++g_learnHits[r * kLearnW + i];
        }
        if (++g_learned < kLearnCells)
            return;
        int pixels = 0, gaps = 0;
        for (int r = 0; r < kTileH; ++r)
        {
            g_rows[r].x0 = kTileW;
            g_rows[r].x1 = 0;
            for (int i = 0; i < kTileW; ++i)
                if (g_learnHits[(r + kLearnPad) * kLearnW + i + kLearnPad] == kLearnCells)
                {
                    if (i < g_rows[r].x0)
                        g_rows[r].x0 = i;
                    g_rows[r].x1 = i + 1;
                }
            for (int i = g_rows[r].x0; i < g_rows[r].x1; ++i)
                if (g_learnHits[(r + kLearnPad) * kLearnW + i + kLearnPad] != kLearnCells)
                    ++gaps;
            if (g_rows[r].x1 > g_rows[r].x0)
                pixels += g_rows[r].x1 - g_rows[r].x0;
        }
        g_ready = gaps == 0 && g_learnOutside == 0 && pixels > 0;
        SpeedLog("  water fx: learned the water tile shape from %d cells, %d pixels, rows 0 %d-%d, 7 %d-%d, 14 %d-%d, "
                 "15 %d-%d, 22 %d-%d, 29 %d-%d, %d gaps, %ld writes outside the tile box, %s",
                 g_learned, pixels, g_rows[0].x0, g_rows[0].x1, g_rows[7].x0, g_rows[7].x1, g_rows[14].x0,
                 g_rows[14].x1, g_rows[15].x0, g_rows[15].x1, g_rows[22].x0, g_rows[22].x1, g_rows[29].x0,
                 g_rows[29].x1, gaps, g_learnOutside, g_ready ? "effect on" : "effect off");
    }

    static void BuildFades()
    {
        for (int sides = 0; sides < 256; ++sides)
            for (int r = 0; r < kTileH; ++r)
                for (int c = 0; c < kTileW; ++c)
                {
                    float u = (c + 0.5f - kTileW / 2) / kTileW, v = (r + 0.5f) / kTileH;
                    float f[2] = {v + u, v - u}, w = 1;
                    for (int n = 0; n < 8; ++n)
                    {
                        if (!(sides >> n & 1))
                            continue;
                        float d = 0;
                        for (int a = 0; a < 2; ++a)
                            if (kNeighbours[n][a])
                                d = max(d, kNeighbours[n][a] > 0 ? 1 - f[a] : f[a]);
                        w = min(w, max(d, 0.0f) / kFadeCells);
                    }
                    g_fade[sides][r * kTileW + c] = (BYTE)(min(w, 1.0f) * 255);
                }
    }

    static bool IsWater(void *cell)
    {
        return *(int *)g_p->waterSetStart > 0 && ((IsWaterFn)g_p->isTileWater)(cell);
    }

    static int LandSides(void *cell)
    {
        const short *at = (const short *)((BYTE *)cell + 0x24);
        int sides = 0;
        for (int n = 0; n < 8; ++n)
        {
            short to[2] = {(short)(at[0] + kNeighbours[n][0]), (short)(at[1] + kNeighbours[n][1])};
            void *next = ((GetCellAtFn)g_p->getCellAt)((void *)g_p->mapInstance, to);
            if (next && next != (void *)g_p->invalidCell && !IsWater(next))
                sides |= 1 << n;
        }
        return sides;
    }

    static void BuildLight()
    {
        for (int i = 0; i < 256; ++i)
            g_shadow[i] = (short)(256 - (i > 120 ? (i - 120) * 80 / 135 : 0));
        for (int lit = -kLitBias; lit <= kLitBias; ++lit)
        {
            g_litF[lit + kLitBias] = (short)(256 + lit / 24);
            g_litSpec[lit + kLitBias] = lit > 0 ? (BYTE)(pow(min(lit >> 1, 511) / 511.0, 4.0) * 170.0) : 0;
        }
    }

    static const BYTE kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    static __m128i g_ditherRB[4][4], g_ditherG[4][4];

    static void BuildDither()
    {
        for (int r = 0; r < 4; ++r)
            for (int p = 0; p < 4; ++p)
            {
                short rb[8], gg[8];
                for (int i = 0; i < 8; ++i)
                {
                    rb[i] = (short)(kBayer[r][(p + i) & 3] >> 1);
                    gg[i] = (short)(kBayer[r][(p + i) & 3] >> 2);
                }
                g_ditherRB[r][p] = _mm_loadu_si128((const __m128i *)rb);
                g_ditherG[r][p] = _mm_loadu_si128((const __m128i *)gg);
            }
    }

    static WORD ShadePixel(WORD c, int f, int lightSpec, int fo, unsigned foamHash, int w, int d)
    {
        int rr = ((c >> 11) & 31) << 3, g = ((c >> 5) & 63) << 2, bl = (c & 31) << 3;
        int r0c = rr, g0c = g, b0c = bl;
        int lossRB = (w * 4 + 127) / 255, lossG = (w * 2 + 127) / 255;
        int light = min(g * 3, 128);
        int spec = lightSpec * light >> 7;
        rr = (rr * f >> 8) + (spec * 3 >> 2);
        g = (g * f >> 8) + spec;
        bl = (bl * f >> 8) + spec;
        if (fo)
        {
            fo = min(fo, 255);
            fo = (foamHash & 255) < (unsigned)fo ? min(255, fo + 80) : fo >> 2;
            fo = fo * light >> 7;
            rr += (225 - rr) * fo >> 8;
            g += (235 - g) * fo >> 8;
            bl += (240 - bl) * fo >> 8;
        }
        rr = rr > 255 ? 255 : rr < 0 ? 0 : rr;
        g = g > 255 ? 255 : g < 0 ? 0 : g;
        bl = bl > 255 ? 255 : bl < 0 ? 0 : bl;
        if (w < 255)
        {
            w += w >> 7;
            rr = r0c + ((rr - r0c) * w >> 8);
            g = g0c + ((g - g0c) * w >> 8);
            bl = b0c + ((bl - b0c) * w >> 8);
        }
        rr = max(min(rr + (d >> 1) - lossRB, 255), 0);
        g = max(min(g + (d >> 2) - lossG, 255), 0);
        bl = max(min(bl + (d >> 1) - lossRB, 255), 0);
        return (WORD)((rr >> 3) << 11 | (g >> 2) << 5 | (bl >> 3));
    }

    static void ShadeGroup(WORD *px, const short *f, const short *lightSpec, const BYTE *fade, __m128i dRB, __m128i dG)
    {
        __m128i c = _mm_loadu_si128((const __m128i *)px);
        __m128i rr = _mm_slli_epi16(_mm_srli_epi16(c, 11), 3);
        __m128i g = _mm_slli_epi16(_mm_and_si128(_mm_srli_epi16(c, 5), _mm_set1_epi16(63)), 2);
        __m128i bl = _mm_slli_epi16(_mm_and_si128(c, _mm_set1_epi16(31)), 3);
        __m128i light = _mm_min_epi16(_mm_mullo_epi16(g, _mm_set1_epi16(3)), _mm_set1_epi16(128));
        __m128i spec = _mm_srli_epi16(_mm_mullo_epi16(_mm_loadu_si128((const __m128i *)lightSpec), light), 7);
        __m128i fv = _mm_loadu_si128((const __m128i *)f);
        __m128i top = _mm_set1_epi16(255);
        __m128i nr = _mm_add_epi16(_mm_mulhi_epu16(_mm_slli_epi16(rr, 8), fv),
                                   _mm_srli_epi16(_mm_mullo_epi16(spec, _mm_set1_epi16(3)), 2));
        __m128i ng = _mm_add_epi16(_mm_mulhi_epu16(_mm_slli_epi16(g, 8), fv), spec);
        __m128i nb = _mm_add_epi16(_mm_mulhi_epu16(_mm_slli_epi16(bl, 8), fv), spec);
        nr = _mm_min_epi16(nr, top);
        ng = _mm_min_epi16(ng, top);
        nb = _mm_min_epi16(nb, top);
        __m128i lossRB = _mm_set1_epi16(4), lossG = _mm_set1_epi16(2);
        if (fade)
        {
            __m128i w8 = _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)fade), _mm_setzero_si128());
            __m128i w = _mm_slli_epi16(_mm_add_epi16(w8, _mm_srli_epi16(w8, 7)), 1);
            nr = _mm_add_epi16(rr, _mm_mulhi_epi16(_mm_slli_epi16(_mm_sub_epi16(nr, rr), 7), w));
            ng = _mm_add_epi16(g, _mm_mulhi_epi16(_mm_slli_epi16(_mm_sub_epi16(ng, g), 7), w));
            nb = _mm_add_epi16(bl, _mm_mulhi_epi16(_mm_slli_epi16(_mm_sub_epi16(nb, bl), 7), w));
            __m128i half = _mm_set1_epi16(128), by255 = _mm_set1_epi16(257);
            lossRB = _mm_mulhi_epu16(_mm_add_epi16(_mm_slli_epi16(w8, 2), half), by255);
            lossG = _mm_mulhi_epu16(_mm_add_epi16(_mm_slli_epi16(w8, 1), half), by255);
        }
        __m128i zero = _mm_setzero_si128();
        nr = _mm_max_epi16(_mm_min_epi16(_mm_sub_epi16(_mm_add_epi16(nr, dRB), lossRB), top), zero);
        ng = _mm_max_epi16(_mm_min_epi16(_mm_sub_epi16(_mm_add_epi16(ng, dG), lossG), top), zero);
        nb = _mm_max_epi16(_mm_min_epi16(_mm_sub_epi16(_mm_add_epi16(nb, dRB), lossRB), top), zero);
        __m128i out = _mm_or_si128(_mm_or_si128(_mm_slli_epi16(_mm_srli_epi16(nr, 3), 11),
                                                _mm_slli_epi16(_mm_srli_epi16(ng, 2), 5)),
                                   _mm_srli_epi16(nb, 3));
        _mm_storeu_si128((__m128i *)px, out);
    }

    static void ShadeRows(const Phase &p, const BYTE *fade, BYTE *bits, int pitch, int x, int y, int r0, int r1,
                          int cx0, int cy0, int cx1, int cy1)
    {
        BuildCellFoam(p, x + g_ox, y + g_oy);
        int ox = g_ox, o0x = p.off[0][0], o1x = p.off[1][0], ocx = p.cloudX;
        unsigned glitterSlot = p.glitter, foamSlot = p.foam;
        short fs[kTileW + 10], ls[kTileW + 10];
        for (int r = r0; r < r1; ++r)
        {
            int sy = y + r;
            if (sy < cy0 || sy >= cy1)
                continue;
            int x0 = max(x + g_rows[r].x0, cx0), x1 = min(x + g_rows[r].x1, cx1);
            if (x0 >= x1)
                continue;
            int wy = sy + g_oy, v = wy * 2;
            const Slope *sa = g_swell + ((wy + p.off[0][1]) & kMask) * kMap;
            const Slope *sb = g_chop + ((v + p.off[1][1]) & kMask) * kMap;
            const BYTE *cl = g_cloud + (((wy >> 1) + p.cloudY) & kMask) * kMap;
            int p0 = (x0 + ox) >> 1, p1 = (x1 - 1 + ox) >> 1;
            for (int pair = p0; pair <= p1; ++pair)
            {
                int pu = pair * 2;
                const Slope &a = sa[(pair + o0x) & kMask], &b = sb[(pu + o1x) & kMask];
                int lit = -3 * (a.x + b.x) - 4 * (a.y + b.y);
                int shadow = g_shadow[cl[((pair >> 1) + ocx) & kMask]];
                int spec = g_litSpec[lit + kLitBias];
                if (lit > 300 && (Hash(pu, v, glitterSlot) & 4095) < (unsigned)((lit - 300) >> 3))
                    spec += 150;
                int i = (pair - p0) * 2;
                fs[i] = fs[i + 1] = (short)(g_litF[lit + kLitBias] * shadow >> 8);
                ls[i] = ls[i + 1] = (short)(spec * shadow >> 8);
            }
            int fx = ox - p0 * 2;
            WORD *row = (WORD *)(bits + sy * pitch);
            const int *foam = g_cellFoam ? g_foam + r * kTileW : NULL;
            const BYTE *rowFade = fade ? fade + r * kTileW : NULL;
            const BYTE *bayer = kBayer[wy & 3];
            for (int sx = x0; sx < x1; sx += 8)
            {
                int c = sx - x, n = min(8, x1 - sx), phase = (sx + ox) & 3;
                bool foamy = false;
                for (int i = 0; foam && i < n; ++i)
                    foamy |= foam[c + i] != 0;
                if (foamy)
                {
                    for (int i = 0; i < n; ++i)
                        row[sx + i] = ShadePixel(row[sx + i], fs[sx + i + fx], ls[sx + i + fx], foam[c + i],
                                                 foam[c + i] ? Hash((sx + i + ox) >> 1, wy, foamSlot) : 0,
                                                 rowFade ? rowFade[c + i] : 255, bayer[(phase + i) & 3]);
                    continue;
                }
                __m128i dRB = g_ditherRB[wy & 3][phase], dG = g_ditherG[wy & 3][phase];
                if (n == 8)
                {
                    ShadeGroup(row + sx, fs + sx + fx, ls + sx + fx, rowFade ? rowFade + c : NULL, dRB, dG);
                    continue;
                }
                WORD px[8] = {};
                BYTE fd[8] = {};
                memcpy(px, row + sx, n * sizeof(WORD));
                if (rowFade)
                    memcpy(fd, rowFade + c, n);
                ShadeGroup(px, fs + sx + fx, ls + sx + fx, rowFade ? fd : NULL, dRB, dG);
                memcpy(row + sx, px, n * sizeof(WORD));
            }
        }
    }

    static int BandOf(int sy)
    {
        const int *view = (const int *)g_p->viewBounds;
        int b = view[3] > 0 ? (sy - view[1]) * kBands / view[3] : 0;
        return b < 0 ? 0 : b >= kBands ? kBands - 1 : b;
    }

    static void Grow(Box &b, int x0, int y0, int x1, int y1)
    {
        if (!b.any)
        {
            b.any = true;
            b.x0 = x0;
            b.y0 = y0;
            b.x1 = x1;
            b.y1 = y1;
            return;
        }
        b.x0 = min(b.x0, x0);
        b.y0 = min(b.y0, y0);
        b.x1 = max(b.x1, x1);
        b.y1 = max(b.y1, y1);
    }

    static void Animate(BYTE *bits, int pitch, int sw, int sh, int x, int y, int *clip, const BYTE *fade)
    {
        int cx0 = max(clip[0], 0), cy0 = max(clip[1], 0);
        int cx1 = min(clip[0] + clip[2], sw), cy1 = min(clip[1] + clip[3], sh);
        for (int r = 0; r < kTileH;)
        {
            int band = BandOf(y + r), end = r + 1;
            while (end < kTileH && BandOf(y + end) == band)
                ++end;
            ShadeRows(g_phase[band], fade, bits, pitch, x, y, r, end, cx0, cy0, cx1, cy1);
            r = end;
        }
        int wx0 = x + g_ox, wy0 = y + g_oy;
        Grow(g_seen, wx0, wy0, wx0 + kTileW, wy0 + kTileH);
    }

    static void __fastcall CellDraw(void *cell, void *, int *pos, int *clip, int skip)
    {
        if (!g_inPass || (char)skip || !IsWater(cell))
        {
            ((CellDrawFn)g_p->cellDraw)(cell, pos, clip, skip);
            return;
        }
        void *surface = *(void **)g_p->tempSurface;
        void **vt = surface ? *(void ***)surface : NULL;
        if (!vt || ((IntFn)vt[0x70 / 4])(surface) != 2 || (!g_ready && g_learned >= kLearnCells))
        {
            ((CellDrawFn)g_p->cellDraw)(cell, pos, clip, skip);
            return;
        }
        BYTE *bits = ((LockFn)vt[0x5C / 4])(surface, 0, 0);
        if (!bits)
        {
            ((CellDrawFn)g_p->cellDraw)(cell, pos, clip, skip);
            return;
        }
        int pitch = ((IntFn)vt[0x74 / 4])(surface);
        int sw = *(int *)((BYTE *)surface + 4), sh = *(int *)((BYTE *)surface + 8);
        int x = pos[0], y = *(int *)(g_p->viewBounds + 4) + pos[1] - *(char *)((BYTE *)cell + 0x11B) * 15;
        if (!g_ready)
            Learn(bits, pitch, sw, sh, x, y, clip, cell, pos, skip);
        else
        {
            ((CellDrawFn)g_p->cellDraw)(cell, pos, clip, skip);
            RecordWaterCell(cell);
            int sides = LandSides(cell);
            Animate(bits, pitch, sw, sh, x, y, clip, sides ? g_fade[sides] : NULL);
        }
        ((UnlockFn)vt[0x60 / 4])(surface);
    }

    static void __fastcall TilePass(void *tactical, void *, int a, int b, int c)
    {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        double t = now.QuadPart / (double)g_freq.QuadPart;
        g_now = t;
        WorldOrigin(g_ox, g_oy);
        g_band = -1;
        if (g_ready)
        {
            UpdateWakes(tactical);
            if (t >= g_nextRefresh)
            {
                g_nextRefresh = t - g_nextRefresh > kBandGap ? t + kBandGap : g_nextRefresh + kBandGap;
                g_band = g_nextBand;
                g_nextBand = (g_nextBand + 1) % kBands;
                if (!g_band)
                {
                    g_seenBefore = g_seen;
                    g_seen.any = false;
                    g_cellWrite ^= 1;
                    memset(g_cellTables[g_cellWrite], 0, sizeof(g_cellTables[0]));
                }
                SetPhase(g_phase[g_band], t);
            }
        }
        g_inPass = true;
        ((PassFn)g_p->tilePass)(tactical, a, b, c);
        g_inPass = false;
    }

    static void __stdcall AfterPasses()
    {
        void *surface = *(void **)g_p->tempSurface;
        ((UnlockFn)(*(void ***)surface)[0x60 / 4])(surface);
        void *tactical = *(void **)g_p->tactical;
        if (g_band >= 0 && tactical && (g_seen.any || g_seenBefore.any))
        {
            Box b = g_seenBefore;
            if (g_seen.any)
                Grow(b, g_seen.x0, g_seen.y0, g_seen.x1, g_seen.y1);
            int ox, oy;
            WorldOrigin(ox, oy);
            const int *view = (const int *)g_p->viewBounds;
            int x0 = max(b.x0 - ox - kScrollPad, view[0]);
            int y0 = max(b.y0 - oy - kScrollPad, view[1] + g_band * view[3] / kBands);
            int x1 = min(b.x1 - ox + kScrollPad, view[0] + view[2]);
            int y1 = min(b.y1 - oy + kScrollPad, view[1] + (g_band + 1) * view[3] / kBands);
            if (x1 > x0 && y1 > y0)
                ((RegisterDirtyFn)g_p->registerDirty)(tactical, x0, y0 - view[1], x1 - x0, y1 - y0, 0);
        }
    }

    inline void Install(bool yr)
    {
        if (!DdrawIniFlag("waterfx"))
            return;
        g_p = yr ? &kYR : &kRA2;
        if (!CallGoesTo(g_p->tilePassCall, g_p->tilePass))
        {
            SpeedLog("  water fx: tile pass call at %X changed, not installed", g_p->tilePassCall);
            return;
        }
        for (DWORD at : g_p->cellDrawCalls)
            if (!CallGoesTo(at, g_p->cellDraw))
            {
                SpeedLog("  water fx: cell draw call at %X changed, not installed", at);
                return;
            }
        if (!BytesAt(g_p->passesUnlock, g_p->passesUnlockBytes, sizeof(g_p->passesUnlockBytes)))
        {
            SpeedLog("  water fx: tile surface unlock at %X changed, not installed", g_p->passesUnlock);
            return;
        }
        QueryPerformanceFrequency(&g_freq);
        BuildSlopes(g_swell, 91, 1, 4, 10);
        BuildSlopes(g_chop, 7, 3, 9, 14);
        BuildClouds(311);
        BuildFades();
        BuildDither();
        BuildLight();
        for (DWORD at : g_p->cellDrawCalls)
            WriteCall(at, CellDraw);
        WriteCall(g_p->tilePassCall, TilePass);
        WriteCall(g_p->passesUnlock, AfterPasses, sizeof(g_p->passesUnlockBytes));
        SpeedLog("  water fx ready");
    }
}
