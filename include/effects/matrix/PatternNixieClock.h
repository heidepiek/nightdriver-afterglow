#pragma once
// Nixie tube clock, HUB75 64x32 / 64x64

#include "effectmanager.h"
#include <cstdlib>
#include <ctime>

class PatternNixieClock : public EffectWithId<PatternNixieClock>
{
private:
    static constexpr int W = MATRIX_WIDTH;
    static constexpr int H = MATRIX_HEIGHT;
    static constexpr bool TALL = H >= 64;
    static constexpr int SY = TALL ? 2 : 1;              // vertical digit scale 
    static constexpr int GLASS_Y = TALL ? 8 : 1;
    static constexpr int GLASS_H = TALL ? 41 : 25;
    static constexpr int DIGIT_Y = GLASS_Y + (TALL ? 8 : 6);

    int _minute = -1;
    uint32_t _roll = 0;        // start of the digit rattle

    void Px(int x, int y, CRGB c)
    {
        if (x >= 0 && x < W && y >= 0 && y < H) g()->setPixel(x, y, c);
    }

    void Line(int x0, int y0, int x1, int y1, CRGB c, bool glow)
    {
        const int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        const int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        while (true)
        {
            if (glow)
            {
                Px(x0 - 1, y0, c); Px(x0 + 1, y0, c);
                Px(x0, y0 - 1, c); Px(x0, y0 + 1, c);
            }
            else
                Px(x0, y0, c);
            if (x0 == x1 && y0 == y1) break;
            const int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }

    // Wire shapes on a 7x13 grid: pairs of x,y (hex), '|' lifts the pen
    void Wire(int x, int d, CRGB c, bool glow)
    {
        static constexpr const char * PATH[10] = {
            "2040626a4c2c0a0220",
            "12303c",
            "02204062640c6c",
            "01204062644626|46686a4c2c0b",
            "5c500868",
            "60000545676a4c2c0b",
            "5030040a2c4c6a684606",
            "0060612c",
            "204062644626040220|26080a2c4c6a6846",
            "66260402204062683c1c"};
        int lx = -1, ly = -1;
        for (const char * p = PATH[d]; *p; )
        {
            if (*p == '|') { lx = -1; ++p; continue; }
            const int px = x + (*p++ - '0');
            const char h = *p++;
            const int py = DIGIT_Y + (h >= 'a' ? h - 'a' + 10 : h - '0') * SY;
            if (lx >= 0) Line(lx, ly, px, py, c, glow);
            lx = px;
            ly = py;
        }
    }

    void Tube(int x, int digit)
    {
        const CRGB glass(45, 55, 75), shine(120, 140, 175);
        const int top = GLASS_Y, bottom = GLASS_Y + GLASS_H - 1;

        // Rounded dome and walls
        Line(x + 4, top, x + 8, top, glass, false);
        Line(x + 2, top + 1, x + 3, top + 1, glass, false);
        Line(x + 9, top + 1, x + 10, top + 1, glass, false);
        Px(x + 1, top + 2, glass); Px(x + 11, top + 2, glass);
        Line(x, top + 3, x, bottom, glass, false);
        Line(x + 12, top + 3, x + 12, bottom, glass, false);
        Line(x + 1, top + 4, x + 1, top + GLASS_H / 2, shine, false);

        // Socket and pins
        for (int i = 1; i <= (TALL ? 4 : 3); ++i)
            Line(x, bottom + i, x + 12, bottom + i, i == 1 ? CRGB(150, 110, 45) : CRGB(55, 40, 22), false);
        for (int i = 2; i <= 10; i += 4)
            Line(x + i, bottom + (TALL ? 5 : 4), x + i, bottom + (TALL ? 8 : 5), CRGB(110, 110, 115), false);

        Wire(x + 3, 8, CRGB(28, 12, 4), false);          // unlit cathodes behind

        if (digit < 0) return;                           // tube switched off

        const int f = 92 + (int)((millis() / 70 + x * 7) % 9);   // gentle flicker
        Wire(x + 3, digit, CRGB(95 * f / 100, 24 * f / 100, 0), true);
        Wire(x + 3, digit, CRGB(255 * f / 100, 140 * f / 100, 30 * f / 100), false);
    }

    // Small 3x4 AM / PM under the colon dots
    void AmPm(bool pm, CRGB c)
    {
        static constexpr uint16_t A = 0b010101111101, P = 0b111101111100,
                                  M = 0b101111101101;
        const uint16_t first = pm ? P : A;
        const int x = 28;                  // fits between the two middle tubes
        const int y = DIGIT_Y + (TALL ? 23 : 13);
        for (int i = 0; i < 12; ++i)
        {
            if (first & (1 << (11 - i))) Px(x + i % 3, y + i / 3, c);
            if (M & (1 << (11 - i)))     Px(x + 4 + i % 3, y + i / 3, c);
        }
    }

public:
    PatternNixieClock() : EffectWithId<PatternNixieClock>("Nixie Clock") {}
    PatternNixieClock(const JsonObjectConst & json) : EffectWithId<PatternNixieClock>(json) {}

    void Start() override
    {
        _minute = -1;          // rattle when the clock appears
    }

    void Draw() override
    {
        g()->Clear();

        time_t raw = time(nullptr);
        struct tm t{};
        localtime_r(&raw, &t);

        int hour = t.tm_hour;
        const bool h12 = !g_ptrSystem->GetDeviceConfig().Use24HourClock();
        if (h12)
        {
            hour %= 12;
            if (hour == 0) hour = 12;
        }

        if (t.tm_min != _minute)
        {
            _minute = t.tm_min;
            _roll = millis();
        }

        const int digits[4] = {hour / 10, hour % 10, t.tm_min / 10, t.tm_min % 10};
        const int pos[4] = {1, 15, 36, 50};
        const uint32_t since = millis() - _roll;
        for (int i = 0; i < 4; ++i)
        {
            const bool rolling = since < 600u + i * 250u;   // settle left to right
            const bool off = h12 && i == 0 && digits[0] == 0;   // no leading zero
            Tube(pos[i], rolling ? (int)((since / 60 + i * 3) % 10) : off ? -1 : digits[i]);
        }

        if (h12)                                          // same orange as the digits
            AmPm(t.tm_hour >= 12, CRGB(255, 140, 30));

        // Neon colon
        const CRGB dot = ((millis() / 500) & 1) ? CRGB(255, 130, 20) : CRGB(60, 22, 0);
        for (int i = 0; i < 2; ++i)
        {
            const int y = DIGIT_Y + (3 + i * 5) * SY;
            Line(31, y, 32, y, dot, false);
            Line(31, y + 1, 32, y + 1, dot, false);
        }
    }
};
