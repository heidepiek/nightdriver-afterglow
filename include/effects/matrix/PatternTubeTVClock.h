#pragma once
// 1970s tube television clock, HUB75 64x32 / 64x64

#include "effectmanager.h"
#include <cmath>
#include <ctime>

class PatternTubeTVClock : public EffectWithId<PatternTubeTVClock>
{
private:
    static constexpr int W = MATRIX_WIDTH;
    static constexpr int H = MATRIX_HEIGHT;
    static constexpr bool TALL = H >= 64;

    static constexpr int TV_Y = TALL ? 18 : 1;           // cabinet
    static constexpr int TV_H = TALL ? 40 : 30;
    static constexpr int SX = 4, SW = 44;                // screen
    static constexpr int SY = TV_Y + 3, SH = TV_H - 6;
    static constexpr uint32_t WARM_MS = 1200, ZAP_MS = 1000;

    uint32_t _start = 0, _zap = 0;
    int _minute = -1, _channel = 0;

    void Box(int x, int y, int w, int h, CRGB c)
    {
        for (int j = y; j < y + h; ++j)
            for (int i = x; i < x + w; ++i)
                if (i >= 0 && i < W && j >= 0 && j < H) g()->setPixel(i, j, c);
    }

    void Cabinet()
    {
        for (int y = TV_Y; y < TV_Y + TV_H; ++y)         // wood grain
            for (int x = 1; x < W - 1; ++x)
            {
                const bool grain = ((x + (y * 7) % 13) / 5 + y) % 4 == 0;
                Box(x, y, 1, 1, grain ? CRGB(70, 30, 6) : CRGB(110, 50, 10));
            }
        Box(SX - 1, SY - 1, SW + 2, SH + 2, CRGB(170, 170, 160));     // bezel
        Box(50, TV_Y + 2, 12, TV_H - 4, CRGB(35, 25, 18));            // control panel

        for (int k = 0; k < 2; ++k)                      // knobs, the top one turns when zapping
        {
            const int cx = 56, cy = TV_Y + 6 + k * 8;
            Box(cx - 2, cy - 3, 5, 7, CRGB(150, 150, 140));
            Box(cx - 3, cy - 2, 7, 5, CRGB(150, 150, 140));
            const float a = k == 0 ? _channel * 0.785f : 2.4f;
            for (int r = 0; r <= 2; ++r)
                Box(cx + (int)lroundf(r * cosf(a)), cy + (int)lroundf(r * sinf(a)), 1, 1, CRGB(20, 20, 20));
        }
        for (int y = TV_Y + 19; y < TV_Y + TV_H - (TALL ? 4 : 8); y += 2)   // speaker slots
            Box(52, y, 8, 1, CRGB(120, 90, 50));

        if (TALL)
        {
            for (int i = 0; i < 14; ++i)                 // rabbit ears
            {
                Box(29 - i, TV_Y - 2 - i, 1, 1, CRGB(160, 165, 175));
                Box(35 + i, TV_Y - 2 - i, 1, 1, CRGB(160, 165, 175));
            }
            Box(26, TV_Y - 2, 13, 2, CRGB(50, 50, 55));
            Box(7, TV_Y + TV_H, 4, 4, CRGB(60, 25, 5));  // legs
            Box(43, TV_Y + TV_H, 4, 4, CRGB(60, 25, 5));
        }
    }

    // Own little test card: colour bars above and below the time
    void Picture(const int * d, bool colon)
    {
        static const CRGB BAR[7] = {CRGB(180, 180, 180), CRGB(190, 180, 0), CRGB(0, 170, 180),
                                    CRGB(0, 160, 30), CRGB(170, 0, 150), CRGB(180, 20, 10),
                                    CRGB(20, 30, 170)};
        for (int x = 0; x < SW; ++x)
            Box(SX + x, SY, 1, SH, BAR[x * 7 / SW]);

        const int top = SY + (SH - 14) / 2;
        Box(SX, top, SW, 14, CRGB(0, 0, 0));

        static constexpr uint16_t F[10] = {
            0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001111001111,
            0b101101111001001, 0b111100111001111, 0b111100111101111, 0b111001001001001,
            0b111101111101111, 0b111101111001111};
        static constexpr int X[4] = {5, 13, 25, 33};
        const CRGB white(245, 245, 225);
        for (int n = 0; n < 4; ++n)
        {
            if (d[n] < 0) continue;
            for (int i = 0; i < 15; ++i)
                if (F[d[n]] & (1 << (14 - i)))
                    Box(SX + X[n] + (i % 3) * 2, top + 2 + (i / 3) * 2, 2, 2, white);
        }
        if (colon)
        {
            Box(SX + 21, top + 4, 2, 2, white);
            Box(SX + 21, top + 8, 2, 2, white);
        }
    }

    void Snow(uint32_t now)
    {
        for (int y = 0; y < SH; ++y)
            for (int x = 0; x < SW; ++x)
            {
                uint32_t n = (x * 374761393u) ^ (y * 668265263u) ^ ((now / 50) * 2246822519u);
                n = (n ^ (n >> 13)) * 1274126177u;
                int v = (n >> 24) % 200;
                if ((y + now / 40) % 11 < 2) v /= 3;     // rolling dark band
                Box(SX + x, SY + y, 1, 1, CRGB(v, v, v));
            }
    }

    void AmPm(bool pm)
    {
        static constexpr uint16_t A = 0b010101111101, P = 0b111101111100,
                                  M = 0b101111101101;
        const uint16_t first = pm ? P : A;
        const int x = TALL ? 57 : 53, y = TALL ? 59 : 25;    // bottom right
        for (int i = 0; i < 12; ++i)
        {
            if (first & (1 << (11 - i))) Box(x + i % 3, y + i / 3, 1, 1, CRGB(255, 190, 60));
            if (M & (1 << (11 - i)))     Box(x + 4 + i % 3, y + i / 3, 1, 1, CRGB(255, 190, 60));
        }
    }

public:
    PatternTubeTVClock() : EffectWithId<PatternTubeTVClock>("Tube TV Clock") {}
    PatternTubeTVClock(const JsonObjectConst & json) : EffectWithId<PatternTubeTVClock>(json) {}

    void Start() override
    {
        _start = millis();
        _minute = -1;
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
        int d[4] = {hour / 10, hour % 10, t.tm_min / 10, t.tm_min % 10};
        if (h12 && d[0] == 0) d[0] = -1;

        const uint32_t now = millis();
        if (t.tm_min != _minute)                         // new minute: zap
        {
            if (_minute >= 0)
            {
                _zap = now;
                ++_channel;
            }
            else
                _zap = now - ZAP_MS;
            _minute = t.tm_min;
        }

        g()->Clear();
        Cabinet();

        const uint32_t on = now - _start;
        if (on < WARM_MS)                                // the tube warms up
        {
            Box(SX, SY, SW, SH, CRGB(0, 0, 0));
            const CRGB glow(220, 230, 255);
            if (on < 400)      Box(SX + SW / 2 - 1, SY + SH / 2 - 1, 2, 2, glow);
            else if (on < 800) Box(SX + SW / 2 - (int)(on - 400) * SW / 800, SY + SH / 2,
                                   (int)(on - 400) * SW / 400, 1, glow);
            else
            {
                const int half = (int)(on - 800) * (SH / 2) / 400;
                Box(SX, SY + SH / 2 - half, SW, 2 * half + 1, glow);
            }
        }
        else if (now - _zap < ZAP_MS)
            Snow(now);
        else
            Picture(d, (now / 500) & 1);

        if (h12) AmPm(t.tm_hour >= 12);
    }
};
