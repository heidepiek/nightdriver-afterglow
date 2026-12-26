#pragma once
// A clock chip on a circuit board that burns out every 5 minutes. HUB75 64x32 / 64x64

#include "effectmanager.h"
#include <cstdlib>
#include <ctime>

class PatternBurningChip : public EffectWithId<PatternBurningChip>
{
private:
    static constexpr int W = MATRIX_WIDTH;
    static constexpr int H = MATRIX_HEIGHT;
    static constexpr int TOP = (H - 32) / 2;
    static constexpr uint32_t BURN_AFTER_MS = 1UL * 60UL * 1000UL;   // 1 minuut    Het was:  static constexpr uint32_t BURN_AFTER_MS = 5UL * 60UL * 1000UL;   // lower to test
    static constexpr uint32_t SHOW_MS = 14500;                       // length of the drama

    uint32_t _fresh = 0;       // when this chip was "installed"
    uint32_t _shown = 0;       // when the effect came on screen
    uint32_t _burn = 0;        // start of the burn, 0 = not burning

    void Box(int x, int y, int w, int h, CRGB c)
    {
        for (int j = y; j < y + h; ++j)
            for (int i = x; i < x + w; ++i)
                if (i >= 0 && i < W && j >= 0 && j < H) g()->setPixel(i, j, c);
    }

    static uint32_t Noise(uint32_t a, uint32_t b)
    {
        uint32_t n = a * 374761393u + b * 668265263u;
        n = (n ^ (n >> 13)) * 1274126177u;
        return n ^ (n >> 16);
    }

    void Board()
    {
        Box(0, 0, W, H, CRGB(0, 34, 14));
        const CRGB trace(0, 80, 35), pad(150, 110, 30);
        for (int i = 0; i < 4; ++i)
        {
            const int y = TOP + 8 + i * 5;
            Box(2, y, 7, 1, trace);       Box(9, y, 1, 3, trace);
            Box(55, y + 1, 7, 1, trace);  Box(54, y - 1, 1, 3, trace);
            Box(1, y, 2, 2, pad);         Box(61, y, 2, 2, pad);
        }
    }

    // 3x5 glyphs: 0-9 (0 doubles as O, 5 as S), then P and !
    void Glyph(int x, int y, int n, int s, CRGB c)
    {
        static constexpr uint16_t F[12] = {
            0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001111001111,
            0b101101111001001, 0b111100111001111, 0b111100111101111, 0b111001010010010,
            0b111101111101111, 0b111101111001111, 0b111101111100100, 0b010010010000010};
        for (int i = 0; i < 15; ++i)
            if (F[n] & (1 << (14 - i))) Box(x + (i % 3) * s, y + (i / 3) * s, s, s, c);
    }

    void Chip(int dy, int heat, bool burnt)
    {
        const int y = TOP + 8 + dy;
        const CRGB leg(175, 180, 190), legShade(90, 95, 105);
        for (int i = 0; i < 4; ++i)                  // 8 pins
        {
            const int x = 17 + i * 8;
            Box(x, y - 3, 5, 2, leg);   Box(x + 1, y - 1, 3, 1, legShade);
            Box(x + 1, y + 16, 3, 1, legShade); Box(x, y + 17, 5, 2, leg);
        }
        const CRGB body(30 + heat * 2, 30 - heat / 5, 36 - heat / 4);
        Box(13, y, 38, 16, body);
        Box(14, y, 36, 1, CRGB(body.r + 45, body.g + 45, body.b + 45));   // bevel
        Box(14, y + 15, 36, 1, CRGB(body.r / 2, body.g / 2, body.b / 2));
        Box(13, y + 5, 2, 6, CRGB(5, 5, 8));         // notch
        Box(16, y + 13, 2, 2, CRGB(150, 150, 160));  // pin 1 dot

        const CRGB print = burnt ? CRGB(70, 60, 50) : CRGB(225, 225, 235);

        // The time is printed on the chip
        time_t raw = time(nullptr);
        struct tm tm{};
        localtime_r(&raw, &tm);
        int hour = tm.tm_hour;
        if (!g_ptrSystem->GetDeviceConfig().Use24HourClock())
        {
            hour %= 12;
            if (hour == 0) hour = 12;
        }
        Glyph(15, y + 3, hour / 10, 2, print);
        Glyph(23, y + 3, hour % 10, 2, print);
        if (burnt || ((millis() / 500) & 1))          // colon
        {
            Box(31, y + 5, 2, 2, print);
            Box(31, y + 9, 2, 2, print);
        }
        Glyph(35, y + 3, tm.tm_min / 10, 2, print);
        Glyph(43, y + 3, tm.tm_min % 10, 2, print);

        if (burnt)                                   // crater and cracks
        {
            Box(34, y + 3, 9, 7, CRGB(4, 2, 2));
            Box(36, y + 2, 5, 9, CRGB(4, 2, 2));
            for (int i = 0; i < 6; ++i)
            {
                Box(33 - i, y + 9 + i / 2, 1, 1, CRGB(0, 0, 0));
                Box(43 + i, y + 3 - i / 3, 1, 1, CRGB(0, 0, 0));
            }
            if ((millis() / 120) % 3) Box(37, y + 6, 2, 2, CRGB(255, 70, 0));  // ember
        }
    }

    void Smoke(uint32_t t, int strength)
    {
        const int base = TOP + 13, rise = base + 4;
        for (int i = 0; i < strength; ++i)
        {
            const int age = (t / 70 + i * 13) % rise;
            const int drift = (int)(Noise(i, age / 4) % 3) - 1;
            const int x = 26 + (int)(Noise(i, 7) % 14) + drift + age * ((i & 1) ? 1 : -1) / 5;
            const int size = 1 + age * 3 / rise;
            const int v = 190 - age * 140 / rise;
            Box(x, base - age, size, size, CRGB(v, v, v));
        }
    }

    void Flames(uint32_t t)
    {
        const int base = TOP + 14;
        for (int x = 24; x <= 46; ++x)
        {
            const int middle = 11 - abs(x - 35);     // tallest in the middle
            if (middle <= 0) continue;
            const int h = middle * (TALL() ? 2 : 1) * (60 + (int)(Noise(x, t / 80) % 60)) / 100;
            for (int i = 0; i < h; ++i)
            {
                const int f = i * 100 / (h + 1);
                const CRGB c = f < 25 ? CRGB(255, 240, 150)
                             : f < 55 ? CRGB(255, 160, 0)
                             : f < 80 ? CRGB(255, 70, 0) : CRGB(160, 10, 0);
                Box(x, base - i, 1, 1, c);
            }
        }
    }

    void Sparks(uint32_t t)
    {
        for (int i = 0; i < 14; ++i)
        {
            const int age = (t / 40 + i * 3) % 16;
            const int dx = (int)(Noise(i, 1) % 7) - 3;
            const int up = 2 + (int)(Noise(i, 2) % 3);
            Box(38 + dx * age / 2, TOP + 12 - up * age / 2 + age * age / 8, 1, 1,
                age < 5 ? CRGB(255, 255, 255) : CRGB(255, 180, 0));
        }
    }

    static constexpr bool TALL() { return H >= 64; }

    // 12 hour mode only: small AM / PM in the bottom right corner
    void AmPm()
    {
        if (g_ptrSystem->GetDeviceConfig().Use24HourClock()) return;
        time_t raw = time(nullptr);
        struct tm tm{};
        localtime_r(&raw, &tm);

        static constexpr uint16_t A = 0b010101111101, P = 0b111101111100,
                                  M = 0b101111101101;
        const uint16_t first = tm.tm_hour >= 12 ? P : A;
        const CRGB c(225, 225, 235);                 // same as the time
        for (int i = 0; i < 12; ++i)
        {
            if (first & (1 << (11 - i))) Box(56 + i % 3, H - 5 + i / 3, 1, 1, c);
            if (M & (1 << (11 - i)))     Box(60 + i % 3, H - 5 + i / 3, 1, 1, c);
        }
    }

public:
    PatternBurningChip() : EffectWithId<PatternBurningChip>("Burning Chip") {}
    PatternBurningChip(const JsonObjectConst & json) : EffectWithId<PatternBurningChip>(json) {}

    void Start() override
    {
        _shown = millis();
        _burn = 0;             // an interrupted burn starts over
    }

    void Draw() override
    {
        const uint32_t now = millis();
        // Burn when the chip is old enough and has been on screen for a moment
        if (!_burn && now - _fresh >= BURN_AFTER_MS && now - _shown >= 3000)
            _burn = now;

        g()->Clear();
        Board();
        AmPm();

        if (_burn && now - _burn >= SHOW_MS)
        {
            _burn = 0;
            _fresh = now;
        }

        if (!_burn)
        {
            // The last 30 seconds the chip visibly warms up
            const uint32_t age = now - _fresh;
            int heat = 0;
            if (age + 30000 > BURN_AFTER_MS)
                heat = age >= BURN_AFTER_MS ? 60 : (int)((age + 30000 - BURN_AFTER_MS) / 500);
            Chip(0, heat, false);
            const bool blink = (now / (heat ? 120 : 600)) & 1;     // status LED
            Box(56, TOP + 2, 3, 3, blink ? (heat ? CRGB(255, 0, 0) : CRGB(0, 255, 60))
                                         : CRGB(20, 40, 20));
            return;
        }

        const uint32_t t = now - _burn;
        if (t < 2000)                                 // sparks
        {
            Chip(0, 60 + t / 50, false);
            Sparks(t);
        }
        else if (t < 7000)                            // fire
        {
            Chip(0, 80, true);
            Smoke(t, 14);
            Flames(t);
        }
        else if (t < 12500)                           // aftermath
        {
            Chip(0, 0, true);
            Smoke(t, 10);
            static constexpr int OOPS[5] = {0, 0, 10, 5, 11};
            for (int i = 0; i < 5; ++i)
                Glyph(23 + i * 4, TOP + 27, OOPS[i], 1, CRGB(255, 190, 0));
        }
        else                                          // a fresh chip drops in
        {
            const int left = (int)(SHOW_MS - 500 - (int)t);
            Chip(left > 0 ? -left * (TOP + 28) / 1500 : 0, 0, false);
        }
    }
};
