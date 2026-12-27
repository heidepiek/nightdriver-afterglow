#pragma once
// Old gas pump clock with rolling counters, HUB75 64x32 / 64x64

#include "effectmanager.h"
#include <cmath>
#include <ctime>

class PatternGasPumpClock : public EffectWithId<PatternGasPumpClock>
{
private:
    static constexpr int W = MATRIX_WIDTH;
    static constexpr int H = MATRIX_HEIGHT;
    static constexpr bool TALL = H >= 64;

    static constexpr int BODY_Y = TALL ? 22 : 0;
    static constexpr int WIN_Y  = TALL ? 28 : 9;          // counter window, 13 rows
    static constexpr int PITCH  = 11;                     // distance between digits on a drum

    float _pos[4] = {};                                   // drum position in digits, 0..10
    uint32_t _last = 0;

    void Box(int x, int y, int w, int h, CRGB c)
    {
        for (int j = y; j < y + h; ++j)
            for (int i = x; i < x + w; ++i)
                if (i >= 0 && i < W && j >= 0 && j < H) g()->setPixel(i, j, c);
    }

    // 3x5 letters G, A, S
    void Sign(int x, int y, CRGB c)
    {
        static constexpr uint16_t F[3] = {0b111100101101111, 0b010101111101101, 0b111100111001111};
        for (int n = 0; n < 3; ++n)
            for (int i = 0; i < 15; ++i)
                if (F[n] & (1 << (14 - i))) Box(x + n * 4 + i % 3, y + i / 3, 1, 1, c);
    }

    // One counter drum: the digits roll upwards behind the window
    void Drum(int x, float pos, bool blank)
    {
        static constexpr uint8_t F[10][9] = {
            {14,31,27,27,27,27,27,31,14}, {6,14,30,6,6,6,6,31,31},
            {14,31,19,3,6,12,24,31,31},   {30,31,3,3,14,3,3,31,30},
            {27,27,27,27,31,31,3,3,3},    {31,31,24,30,31,3,19,31,14},
            {14,31,24,30,31,27,27,31,14}, {31,31,3,3,6,6,12,12,12},
            {14,31,27,31,14,27,27,31,14}, {14,31,27,27,31,15,3,31,14}};
        const int first = (int)pos;
        const int shift = (int)((pos - first) * PITCH);
        for (int row = 0; row < 13; ++row)
        {
            const bool edge = row == 0 || row == 12;      // curve of the drum
            const bool near = row == 1 || row == 11;
            const int shade = edge ? 35 : near ? 70 : 100;
            const CRGB paper(235 * shade / 100, 225 * shade / 100, 190 * shade / 100);
            Box(x, WIN_Y + row, 8, 1, paper);
            if (blank) continue;

            const int line = row - 2 + shift;             // row on the drum strip
            const int r = ((line % PITCH) + PITCH) % PITCH;
            const int digit = (first + (line < 0 ? -1 : line / PITCH) + 10) % 10;
            if (r >= 9) continue;
            for (int c = 0; c < 5; ++c)
                if (F[digit][r] & (16 >> c))
                    Box(x + 1 + c + (c > 2 ? 1 : 0), WIN_Y + row, c == 2 ? 2 : 1, 1, CRGB(15, 10, 8));
        }
    }

    void Pump(bool pumping)
    {
        const CRGB red(190, 20, 10), dark(100, 8, 4), chrome(180, 185, 195);

        if (TALL)                                          // round globe on top
        {
            for (int y = -10; y <= 10; ++y)
                for (int x = -11; x <= 11; ++x)
                {
                    const int d = x * x + y * y;
                    if (d <= 105)
                        Box(31 + x, 11 + y, 1, 1, d > 72 ? red : CRGB(245, 235, 200));
                }
            Sign(26, 9, red);
            Box(27, 21, 9, 1, chrome);
        }

        Box(9, BODY_Y, 46, H - BODY_Y, red);
        Box(9, BODY_Y, 46, 1, chrome);
        Box(9, BODY_Y, 1, H - BODY_Y, CRGB(235, 70, 45));  // highlight
        Box(54, BODY_Y, 1, H - BODY_Y, dark);
        Box(7, H - 2, 50, 2, chrome);                      // base

        if (!TALL)
        {
            Box(24, 1, 15, 7, CRGB(245, 235, 200));
            Sign(26, 2, red);
        }
        Box(10, WIN_Y - 1, 44, 15, chrome);                // counter frame

        // Sight glass with a little wheel that turns while pumping
        const int cy = TALL ? 50 : 26;
        const int r = TALL ? 6 : 3;
        for (int y = -r; y <= r; ++y)
            for (int x = -r; x <= r; ++x)
                if (x * x + y * y <= r * r + r / 2)
                    Box(31 + x, cy + y, 1, 1, CRGB(90, 130, 150));
        const float a = pumping ? (millis() % 600) * 0.01047f : 0.6f;
        for (int k = 0; k < 3; ++k)
            for (int i = 0; i < r; ++i)
                Box(31 + (int)lroundf(i * cosf(a + k * 2.094f)),
                    cy + (int)lroundf(i * sinf(a + k * 2.094f)), 1, 1, CRGB(255, 200, 40));

        // Hose from the side of the pump, with the nozzle in its holder
        const CRGB hose(55, 55, 65);
        const int top = TALL ? 30 : 11;
        Box(3, top + 3, 1, H - top - 7, hose);
        Box(3, H - 5, 4, 1, hose);
        Box(6, H - 9, 1, 4, hose);
        Box(6, H - 9, 3, 1, hose);
        Box(2, top, 7, 3, chrome);                         // nozzle
        Box(1, top + 2, 2, 3, chrome);
        Box(5, top + 3, 3, 2, CRGB(30, 30, 35));
    }

    void AmPm(bool pm)
    {
        static constexpr uint16_t A = 0b010101111101, P = 0b111101111100,
                                  M = 0b101111101101;
        const uint16_t first = pm ? P : A;
        for (int i = 0; i < 12; ++i)
        {
            if (first & (1 << (11 - i))) Box(57 + i % 3, H - 6 + i / 3, 1, 1, CRGB(255, 200, 60));
            if (M & (1 << (11 - i)))     Box(61 + i % 3, H - 6 + i / 3, 1, 1, CRGB(255, 200, 60));
        }
    }

public:
    PatternGasPumpClock() : EffectWithId<PatternGasPumpClock>("Gas Pump Clock") {}
    PatternGasPumpClock(const JsonObjectConst & json) : EffectWithId<PatternGasPumpClock>(json) {}

    void Start() override
    {
        for (int i = 0; i < 4; ++i) _pos[i] = 0;          // counters start at zero and fill up
        _last = millis();
    }

    void Draw() override
    {
        time_t raw = time(nullptr);
        struct tm t{};
        localtime_r(&raw, &t);
        const bool h12 = !g_ptrSystem->GetDeviceConfig().Use24HourClock();
        int hour = t.tm_hour;
        if (h12)
        {
            hour %= 12;
            if (hour == 0) hour = 12;
        }
        const int want[4] = {hour / 10, hour % 10, t.tm_min / 10, t.tm_min % 10};

        const uint32_t now = millis();
        uint32_t dt = now - _last;
        if (dt > 100) dt = 100;
        _last = now;

        bool pumping = false;
        for (int i = 0; i < 4; ++i)                       // roll each drum up to its digit
        {
            float left = fmodf(want[i] - _pos[i] + 10.0f, 10.0f);
            if (left > 9.999f) left = 0;
            if (left <= 0.001f) { _pos[i] = want[i]; continue; }
            pumping = true;
            const float step = dt * (0.0025f + i * 0.001f);
            _pos[i] = step >= left ? want[i] : fmodf(_pos[i] + step, 10.0f);
        }

        g()->Clear();
        Box(0, 0, W, H, CRGB(5, 8, 18));                  // evening sky
        Pump(pumping);

        static constexpr int X[4] = {12, 21, 35, 44};
        for (int i = 0; i < 4; ++i)
            Drum(X[i], _pos[i], h12 && i == 0 && want[0] == 0);
        if ((now / 500) & 1)
        {
            Box(31, WIN_Y + 3, 2, 2, CRGB(20, 10, 8));
            Box(31, WIN_Y + 8, 2, 2, CRGB(20, 10, 8));
        }

        if (h12) AmPm(t.tm_hour >= 12);
    }
};
