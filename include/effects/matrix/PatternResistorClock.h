#pragma once
// Resistor color code clock: top resistor = hours, bottom = minutes. HUB75 64x32 / 64x64

#include "effectmanager.h"
#include <ctime>

class PatternResistorClock : public EffectWithId<PatternResistorClock>
{
private:
    static constexpr int W = MATRIX_WIDTH;
    static constexpr int H = MATRIX_HEIGHT;
    static constexpr bool TALL = H >= 64;

    static constexpr bool TEST_SMOKE = false;   // true = always show smoke

    void Box(int x, int y, int w, int h, CRGB c)
    {
        for (int j = y; j < y + h; ++j)
            for (int i = x; i < x + w; ++i)
                if (i >= 0 && i < W && j >= 0 && j < H) g()->setPixel(i, j, c);
    }

    static CRGB Code(int d)                 // resistor colors 0..9
    {
        switch (d)
        {
            case 0:  return CRGB(0, 0, 0);
            case 1:  return CRGB(95, 30, 0);
            case 2:  return CRGB(230, 0, 0);
            case 3:  return CRGB(255, 90, 0);
            case 4:  return CRGB(255, 230, 0);
            case 5:  return CRGB(0, 190, 0);
            case 6:  return CRGB(0, 40, 255);
            case 7:  return CRGB(160, 0, 220);
            case 8:  return CRGB(90, 90, 90);
            default: return CRGB(255, 255, 255);
        }
    }

    // Body with thicker ends, two value bands, gold tolerance band, current surge
    void Resistor(int y, int h, int value, uint32_t offset)
    {
        // Head of the surge runs from left to right, then pauses off screen
        const int head = (int)(((millis() + offset) % 8000) / 20);

        // The body warms up while the current is inside, then cools down
        int heat = 0;
        if (head >= 13 && head < 51)      heat = (head - 13) * 100 / 38;
        else if (head >= 51 && head < 91) heat = (91 - head) * 100 / 40;

        const CRGB body(170 + heat * 85 / 100, 130 - heat * 30 / 100, 85 - heat * 70 / 100);
        const CRGB wire(110, 110, 120);
        const int mid = y + h / 2;
        Box(0, mid, W, 1, wire);
        Box(13, y, 9, h, body);
        Box(22, y + 1, 20, h - 2, body);
        Box(42, y, 9, h, body);

        Box(16, y, 4, h, Code(value / 10));
        Box(25, y + 1, 4, h - 2, Code(value % 10));
        Box(44, y, 3, h, CRGB(190, 140, 0));

        for (int i = 0; i < 10; ++i)            // bright head, fading tail
        {
            const int x = head - i;
            if (x < 0 || x >= W || (x >= 13 && x < 51)) continue;
            const int f = 10 - i;
            Box(x, mid, 1, 1, i == 0 ? CRGB(255, 255, 255) : CRGB(0, 22 * f, 25 * f));
            if (i < 3)                          // thicker near the head
            {
                Box(x, mid - 1, 1, 1, CRGB(0, 30 * (3 - i), 80 * (3 - i)));
                Box(x, mid + 1, 1, 1, CRGB(0, 30 * (3 - i), 80 * (3 - i)));
            }
        }
    }

    void Smoke(int baseY)                        // puffs rising from the top resistor
    {
        for (int i = 0; i < 9; ++i)
        {
            const int age = (millis() / 90 + i * 5) % 22;
            const int x = 20 + (i * 11) % 24 + ((age / 4 + i) % 3) - 1;
            const int size = 1 + age / 8;
            const int v = 210 - age * 8;
            Box(x, baseY - age * (TALL ? 2 : 1) / 2, size, size, CRGB(v, v, v));
        }
    }

    void Oops(int y, int s)
    {
        static constexpr uint16_t F[5] = {       // O O P S !
            0b111101101101111, 0b111101101101111, 0b111101111100100,
            0b111100111001111, 0b010010010000010};
        int x = (W - 19 * s) / 2;
        const CRGB c = ((millis() / 250) & 1) ? CRGB(255, 30, 0) : CRGB(255, 190, 0);
        for (int n = 0; n < 5; ++n, x += 4 * s)
            for (int i = 0; i < 15; ++i)
                if (F[n] & (1 << (14 - i))) Box(x + (i % 3) * s, y + (i / 3) * s, s, s, c);
    }

    // Round 5x9 digit
    void BubbleDigit(int x, int y, int d, int s, CRGB c)
    {
        static constexpr uint8_t F[10][9] = {
            {14,31,27,27,27,27,27,31,14}, {6,14,30,6,6,6,6,31,31},
            {14,31,19,3,6,12,24,31,31},   {30,31,3,3,14,3,3,31,30},
            {27,27,27,27,27,31,31,3,3},     {31,31,24,30,31,3,19,31,14},
            {14,31,24,30,31,27,27,31,14}, {31,31,3,3,6,6,12,12,12},
            {14,31,27,31,14,27,27,31,14}, {14,31,27,27,31,15,3,31,14}};
        for (int r = 0; r < 9; ++r)
        {
            for (int i = 0; i < 5; ++i)
                if (F[d][r] & (16 >> i)) Box(x + i * s, y + r * s, s, s, c);
        }
    }

    void AmPm(int x, int y, bool pm)
    {
        static constexpr uint16_t A = 0b010101111101101, P = 0b111101111100100,
                                  M = 0b101111111101101;
        const uint16_t first = pm ? P : A;
        const CRGB c = pm ? CRGB(255, 60, 160) : CRGB(0, 220, 255);
        for (int i = 0; i < 15; ++i)
        {
            if (first & (1 << (14 - i))) Box(x + i % 3, y + i / 3, 1, 1, c);
            if (M & (1 << (14 - i)))     Box(x + 4 + i % 3, y + i / 3, 1, 1, c);
        }
    }

public:
    PatternResistorClock() : EffectWithId<PatternResistorClock>("Resistor Clock") {}
    PatternResistorClock(const JsonObjectConst & json) : EffectWithId<PatternResistorClock>(json) {}

    void Draw() override
    {
        g()->Clear();

        time_t raw = time(nullptr);
        struct tm t{};
        localtime_r(&raw, &t);

        int hour = t.tm_hour;
        if (!g_ptrSystem->GetDeviceConfig().Use24HourClock())
        {
            hour %= 12;
            if (hour == 0) hour = 12;
        }

        Resistor(TALL ? 1 : 0, TALL ? 15 : 7, hour, 0);
        Resistor(TALL ? 18 : 9, TALL ? 15 : 7, t.tm_min, 4000);

        // Big cheat digits below the resistors
        const int s = TALL ? 2 : 1;
        const int y = TALL ? 36 : 20;

        // Every full hour the resistor "burns out" for 8 seconds
        if (TEST_SMOKE || (t.tm_min == 0 && t.tm_sec < 8))
        {
            Smoke(TALL ? 16 : 8);
            Oops(TALL ? 45 : 21, TALL ? 3 : 1);
            return;
        }

        const int x = (W - 29 * s) / 2;     // 4 digits and a colon
        const int digits[4] = {hour / 10, hour % 10, t.tm_min / 10, t.tm_min % 10};
        const int pos[4] = {0, 6, 18, 24};
        const bool h12 = !g_ptrSystem->GetDeviceConfig().Use24HourClock();
        if (h12)                            // AM/PM only in 12 hour mode
            AmPm(TALL ? 28 : 51, TALL ? 57 : 22, t.tm_hour >= 12);

        for (int n = 0; n < 4; ++n)
            if (!(h12 && n == 0 && digits[0] == 0))
            BubbleDigit(x + pos[n] * s, y, digits[n], s, CRGB(255, 190, 90));

        if ((millis() / 500) & 1)           // blinking colon
        {
            Box(x + 13 * s, y + 2 * s, 2 * s, 2 * s, CRGB(255, 190, 90));
            Box(x + 13 * s, y + 6 * s, 2 * s, 2 * s, CRGB(255, 190, 90));
        }
    }
};
