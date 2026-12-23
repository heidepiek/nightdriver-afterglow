//+--------------------------------------------------------------------------
//
// File:        host_shims.h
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
//    Minimal host C++26 shims for NightDriver GFXBase/effect sanitizer testing.
//    No PlatformIO, ESP-IDF, Arduino, or FastLED installation required.
//
//---------------------------------------------------------------------------

#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

struct CRGB
{
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;

    constexpr CRGB() = default;
    constexpr CRGB(uint8_t r_, uint8_t g_, uint8_t b_) : r(r_), g(g_), b(b_) {}
    constexpr explicit CRGB(uint32_t hex)
        : r(static_cast<uint8_t>((hex >> 16) & 0xFF)),
          g(static_cast<uint8_t>((hex >> 8) & 0xFF)),
          b(static_cast<uint8_t>(hex & 0xFF)) {}

    constexpr bool operator==(const CRGB& o) const = default;

    constexpr CRGB& nscale8(uint8_t scale)
    {
        r = static_cast<uint8_t>((static_cast<uint16_t>(r) * (scale + 1)) >> 8);
        g = static_cast<uint8_t>((static_cast<uint16_t>(g) * (scale + 1)) >> 8);
        b = static_cast<uint8_t>((static_cast<uint16_t>(b) * (scale + 1)) >> 8);
        return *this;
    }

    constexpr CRGB& operator+=(const CRGB& o)
    {
        r = static_cast<uint8_t>(std::min<int>(255, r + o.r));
        g = static_cast<uint8_t>(std::min<int>(255, g + o.g));
        b = static_cast<uint8_t>(std::min<int>(255, b + o.b));
        return *this;
    }
};

struct HostGFX
{
    int _width = 0;
    int _height = 0;
    std::vector<CRGB> _backing;
    CRGB* leds = nullptr;

    // Optional strict bounds trap so we can catch OOB XY() even before deref.
    bool _trapOOB = true;
    int _oobCount = 0;

    HostGFX(int w, int h) : _width(w), _height(h), _backing(static_cast<size_t>(w) * h)
    {
        leds = _backing.data();
    }

    int XY(int x, int y)
    {
        if (x < 0 || x >= _width || y < 0 || y >= _height)
        {
            ++_oobCount;
            if (_trapOOB)
            {
                std::fprintf(stderr, "OOB XY(%d, %d) on %dx%d\n", x, y, _width, _height);
                std::abort();
            }
            return 0;
        }
        return y * _width + x;
    }

    void FillPattern()
    {
        for (int y = 0; y < _height; ++y)
            for (int x = 0; x < _width; ++x)
                _backing[static_cast<size_t>(y) * _width + x] =
                    CRGB(static_cast<uint8_t>(x & 0xFF),
                         static_cast<uint8_t>(y & 0xFF),
                         static_cast<uint8_t>((x ^ y) & 0xFF));
    }

    CRGB At(int x, int y) const
    {
        return _backing[static_cast<size_t>(y) * _width + x];
    }

    void Set(int x, int y, CRGB c)
    {
        _backing[static_cast<size_t>(y) * _width + x] = c;
    }
};
