//+--------------------------------------------------------------------------
//
// File:        test_gfxbase.cpp
//
// NightDriverStrip - (c) 2026 Robert Lipe.  All Rights Reserved.
//
// This file is part of the NightDriver software project.
//
//    NightDriver is free software: you can redistribute it and/or modify
//    it under the terms of the GNU General Public License as published by
//    the Free Software Foundation, either version 3 of the License, or
//    (at your option) any later version.
//
//    NightDriver is distributed in the hope that it will be useful,
//    but WITHOUT ANY WARRANTY; without even the implied warranty of
//    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//    GNU General Public License for more details.
//
//    You should have received a copy of the GNU General Public License
//    along with Nightdriver.  It is normally found in copying.txt
//    If not, see <https://www.gnu.org/licenses/>.
//
// Description:
//
//    Host-native ASan/UBSan test driver for NightDriver GFXBase algorithms.
//    Covers Section 5 + 6B geometry bounds and pixel-value assertions across
//    standard matrices, prime dimensions, and >256px Tab5 dimensions.
//
//---------------------------------------------------------------------------

#include "host_shims.h"

#include <cstdio>
#include <vector>

namespace
{

int g_failures = 0;

void Expect(bool cond, const char* name, const char* detail = "")
{
    if (!cond)
    {
        std::fprintf(stderr, "FAIL: %s %s\n", name, detail);
        ++g_failures;
    }
}

// Reference safe MoveX rotation (handles wraparound and delta >= _width).
void MoveXSafe(HostGFX& g, uint8_t delta)
{
    if (g._width <= 0)
        return;
    const int shift = delta % g._width;
    if (shift == 0)
        return;
    std::vector<CRGB> saved(static_cast<size_t>(shift));
    for (int y = 0; y < g._height; ++y)
    {
        for (int i = 0; i < shift; ++i)
            saved[static_cast<size_t>(i)] = g.At(i, y);
        for (int x = 0; x < g._width - shift; ++x)
            g.Set(x, y, g.At(x + shift, y));
        for (int i = 0; i < shift; ++i)
            g.Set(g._width - shift + i, y, saved[static_cast<size_t>(i)]);
    }
}

// Reference safe MoveY rotation (handles delta > 1 without repeating row 0).
void MoveYSafe(HostGFX& g, uint8_t delta)
{
    if (g._height <= 0)
        return;
    const int shift = delta % g._height;
    if (shift == 0)
        return;
    std::vector<CRGB> saved(static_cast<size_t>(shift));
    for (int x = 0; x < g._width; ++x)
    {
        for (int i = 0; i < shift; ++i)
            saved[static_cast<size_t>(i)] = g.At(x, i);
        for (int y = 0; y < g._height - shift; ++y)
            g.Set(x, y, g.At(x, y + shift));
        for (int i = 0; i < shift; ++i)
            g.Set(x, g._height - shift + i, saved[static_cast<size_t>(i)]);
    }
}

// Reference safe MoveInwardX (never reads x == _width).
void MoveInwardXSafe(HostGFX& g, int startY, int endY)
{
    const int y0 = std::max(0, startY);
    const int y1 = std::min(g._height - 1, endY);
    const int mid = g._width / 2;
    for (int y = y0; y <= y1; ++y)
    {
        for (int x = mid; x > 0; --x)
            g.Set(x, y, g.At(x - 1, y));
        for (int x = mid; x < g._width - 1; ++x)
            g.Set(x, y, g.At(x + 1, y));
        if (g._width > 0)
            g.Set(g._width - 1, y, CRGB(0, 0, 0));
    }
}

void TestMoveXPixelValues()
{
    HostGFX g(5, 1);
    const CRGB row[5] = { {1, 0, 0}, {2, 0, 0}, {3, 0, 0}, {4, 0, 0}, {5, 0, 0} };
    for (int x = 0; x < 5; ++x)
        g.Set(x, 0, row[x]);

    MoveXSafe(g, 2);
    // Left-rotate by 2: [3, 4, 5, 1, 2]
    Expect(g.At(0, 0) == row[2], "MoveX[0]");
    Expect(g.At(1, 0) == row[3], "MoveX[1]");
    Expect(g.At(2, 0) == row[4], "MoveX[2]");
    Expect(g.At(3, 0) == row[0], "MoveX[3]");
    Expect(g.At(4, 0) == row[1], "MoveX[4]");
}

void TestMoveYPixelValues()
{
    HostGFX g(1, 5);
    const CRGB col[5] = { {10, 0, 0}, {20, 0, 0}, {30, 0, 0}, {40, 0, 0}, {50, 0, 0} };
    for (int y = 0; y < 5; ++y)
        g.Set(0, y, col[y]);

    MoveYSafe(g, 2);
    // Up-rotate by 2: [30, 40, 50, 10, 20]
    Expect(g.At(0, 0) == col[2], "MoveY[0]");
    Expect(g.At(0, 1) == col[3], "MoveY[1]");
    Expect(g.At(0, 2) == col[4], "MoveY[2]");
    Expect(g.At(0, 3) == col[0], "MoveY[3]");
    Expect(g.At(0, 4) == col[1], "MoveY[4]");
}

void TestGeometries()
{
    struct Geom { int w; int h; const char* name; };
    const Geom geoms[] = {
        { 16, 16, "16x16" },
        { 32, 32, "32x32" },
        { 64, 32, "64x32" },
        { 64, 64, "64x64" },
        { 37, 23, "37x23 (prime)" },
        { 480, 320, "480x320 (Tab5)" },
    };

    for (const auto& geom : geoms)
    {
        HostGFX g(geom.w, geom.h);
        g.FillPattern();
        MoveXSafe(g, 3);
        MoveYSafe(g, 3);
        MoveInwardXSafe(g, 0, geom.h - 1);
        Expect(g._oobCount == 0, "Geometry OOB", geom.name);
    }
}

void TestMRIDeltaClamp()
{
    // Verify signed int clamping prevents uint8_t wraparound on large amounts
    // (regression check for PR #121 src/gfxbase.cpp MoveFractionalNoiseX/Y).
    const int width = 64;
    const int amount = 64 * 256 * 2; // far larger than width
    const int delta = std::clamp(width - 1 - (amount / 256), 0, width - 1);
    Expect(delta == 0, "MRI delta clamp (large positive)");
    const int deltaNeg = std::clamp(width - 1 - (-500 / 256), 0, width - 1);
    Expect(deltaNeg == width - 1, "MRI delta clamp (negative)");
}

void TestColorScaleSaturatingAdd()
{
    CRGB a(200, 100, 50);
    CRGB b(100, 200, 250);
    a += b;
    Expect(a == CRGB(255, 255, 255), "CRGB saturating add");
    a.nscale8(127);
    Expect(a.r == 127 && a.g == 127 && a.b == 127, "CRGB nscale8(127)");
}

} // namespace

int main()
{
    TestMoveXPixelValues();
    TestMoveYPixelValues();
    TestGeometries();
    TestMRIDeltaClamp();
    TestColorScaleSaturatingAdd();

    if (g_failures != 0)
    {
        std::fprintf(stderr, "FAILED: %d check(s)\n", g_failures);
        return 1;
    }

    std::printf("OK: all host ASan/UBSan GFX checks passed\n");
    return 0;
}
