#pragma once
// Soldering iron clock: solders the time pad by pad. HUB75 64x32 / 64x64
// AM/PM burned onto the bottom of the PCB in 12h mode.

#include "effectmanager.h"
#include <ctime>

class PatternSolderClock : public EffectWithId<PatternSolderClock>
{
private:
    static constexpr int W = MATRIX_WIDTH;
    static constexpr int H = MATRIX_HEIGHT;
    static constexpr bool TALL = H >= 64;
    static constexpr int PITCH_Y = TALL ? 7 : 4;
    static constexpr int TOP = (H - (4 * PITCH_Y + 3)) / 2;
    static constexpr int PADS = 62;
    static constexpr uint32_t JOB_MS = 240;

    bool _on[PADS] = {};
    uint32_t _done[PADS] = {};
    int _job = -1;
    uint32_t _jobStart = 0;
    int _fromX = W - 8, _fromY = H - 6;

    void Px(int x, int y, CRGB c)
    {
        if (x >= 0 && x < W && y >= 0 && y < H) g()->setPixel(x, y, c);
    }

    static bool Is24Hour()
    {
        return g_ptrSystem->GetDeviceConfig().Use24HourClock();
    }

    static void Position(int i, int & x, int & y)
    {
        static constexpr int LEFT[4] = {3, 16, 37, 50};
        if (i >= 60)
        {
            x = 30;
            y = TOP + (i == 60 ? 1 : 3) * PITCH_Y;
            return;
        }
        x = LEFT[i / 15] + (i % 3) * 4;
        y = TOP + ((i % 15) / 3) * PITCH_Y;
    }

    static bool Wanted(int i, const int * d)
    {
        if (i >= 60) return true;
        static constexpr uint16_t F[10] = {
            0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001111001111,
            0b101101111001001, 0b111100111001111, 0b111100111101111, 0b111001001001001,
            0b111101111101111, 0b111101111001111};
        return F[d[i / 15]] & (1 << (14 - i % 15));
    }

    void Board()
    {
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                Px(x, y, CRGB(0, 30, 14));
        for (int x = 2; x < W - 2; ++x)
        {
            Px(x, TOP - 3, CRGB(0, 70, 32));
            Px(x, TOP + 4 * PITCH_Y + 5, CRGB(0, 70, 32));
        }
        for (int x = 4; x < W; x += 8)
        {
            Px(x, TOP - 3, CRGB(150, 100, 30));
            Px(x, TOP + 4 * PITCH_Y + 5, CRGB(150, 100, 30));
        }
    }

    void Pad(int i, uint32_t now)
    {
        int x, y;
        Position(i, x, y);
        if (!_on[i])
        {
            Px(x + 1, y, CRGB(75, 45, 8));     Px(x, y + 1, CRGB(75, 45, 8));
            Px(x + 2, y + 1, CRGB(75, 45, 8)); Px(x + 1, y + 2, CRGB(75, 45, 8));
            return;
        }
        const uint32_t age = now - _done[i];
        CRGB c(190, 200, 215);
        if (age < 1500)
        {
            const int h = 255 - (int)(age * 255 / 1500);
            c = CRGB(190 + h * 65 / 255, 200 - h * 80 / 255, 215 - h * 215 / 255);
        }
        for (int j = 0; j < (TALL ? 4 : 3); ++j)
            for (int k = 0; k < 3; ++k)
                Px(x + k, y + j, c);
        Px(x, y, CRGB(255, 255, 255));
    }

    void Iron(int x, int y)
    {
        Px(x, y, CRGB(255, 210, 120));
        Px(x + 1, y - 1, CRGB(200, 200, 210));
        for (int i = 2; i <= 4; ++i)
        {
            Px(x + i, y - i, CRGB(130, 135, 150));
            Px(x + i + 1, y - i, CRGB(90, 95, 110));
        }
        for (int i = 5; i <= 11; ++i)
            for (int w = -1; w <= 1; ++w)
                Px(x + i + w, y - i, i == 5 ? CRGB(20, 20, 25) : w < 0 ? CRGB(255, 90, 60) : CRGB(200, 25, 10));
        for (int i = 12; i <= 20; ++i)
            Px(x + i, y - 11 - (i - 11) / 3, CRGB(40, 40, 50));
    }

    void Smoke(uint32_t now)
    {
        for (int i = 0; i < PADS; ++i)
        {
            const uint32_t age = now - _done[i];
            if (!_done[i] || age > 1100) continue;
            int x, y;
            Position(i, x, y);
            const int rise = (int)(age / 90);
            for (int p = 0; p < 3; ++p)
            {
                const int r = rise - p * 2;
                if (r <= 0) continue;
                const int v = 170 - r * 11;
                const int sway = ((r / 2 + p) % 3) - 1;
                Px(x + 1 + sway, y - r, CRGB(v, v, v));
                if (r > 5) Px(x + 2 + sway, y - r, CRGB(v * 2 / 3, v * 2 / 3, v * 2 / 3));
            }
        }
    }

    void DrawAmPm(bool isPm)
    {
        static constexpr uint8_t A[5] = {0b010, 0b101, 0b111, 0b101, 0b101};
        static constexpr uint8_t P[5] = {0b110, 0b101, 0b110, 0b100, 0b100};
        static constexpr uint8_t M[5] = {0b101, 0b111, 0b101, 0b101, 0b101};
        const uint8_t * L = isPm ? P : A;

        const int x0 = (W - 7) / 2;
        const int y0 = TOP + 4 * PITCH_Y + 7;
        const int y = (y0 + 5 > H - 1) ? (H - 6) : y0;

        const CRGB c(180, 190, 200);
        const CRGB shine(230, 235, 240);

        for (int r = 0; r < 5; ++r)
            for (int col = 0; col < 3; ++col)
            {
                if (L[r] & (0b100 >> col))
                {
                    Px(x0 + col, y + r, c);
                    if (r == 0 && col == 1) Px(x0 + col, y + r, shine);
                }
                if (M[r] & (0b100 >> col))
                {
                    Px(x0 + 4 + col, y + r, c);
                    if (r == 0 && col == 1) Px(x0 + 4 + col, y + r, shine);
                }
            }
    }

public:
    PatternSolderClock() : EffectWithId<PatternSolderClock>("Solder Clock") {}
    PatternSolderClock(const JsonObjectConst & json) : EffectWithId<PatternSolderClock>(json) {}

    void Start() override
    {
        for (int i = 0; i < PADS; ++i) { _on[i] = false; _done[i] = 0; }
        _job = -1;
    }

    void Draw() override
    {
        time_t raw = time(nullptr);
        struct tm t{};
        localtime_r(&raw, &t);

        const bool use24 = Is24Hour();
        int hour = t.tm_hour;
        if (!use24)
        {
            hour %= 12;
            if (hour == 0) hour = 12;
        }
        const int digits[4] = {hour / 10, hour % 10, t.tm_min / 10, t.tm_min % 10};
        const uint32_t now = millis();

        if (_job >= 0 && now - _jobStart >= JOB_MS)
        {
            _on[_job] = Wanted(_job, digits);
            _done[_job] = _on[_job] ? now : 0;
            Position(_job, _fromX, _fromY);
            _job = -1;
        }
        if (_job < 0)
            for (int i = 0; i < PADS; ++i)
                if (_on[i] != Wanted(i, digits))
                {
                    _job = i;
                    _jobStart = now;
                    break;
                }

        g()->Clear();
        Board();
        for (int i = 0; i < PADS; ++i)
            Pad(i, now);
        Smoke(now);

        if (!use24)
            DrawAmPm(t.tm_hour >= 12);

        if (_job >= 0)
        {
            int x, y;
            Position(_job, x, y);
            const int f = (int)((now - _jobStart) * 100 / (JOB_MS / 2));
            const int move = f > 100 ? 100 : f;
            Iron(_fromX + (x - _fromX) * move / 100 + 1, _fromY + (y - _fromY) * move / 100 + 1);
            if (move == 100)
            {
                Px(x + (int)(now / 40 % 3), y - 1, CRGB(255, 255, 200));
                Px(x - 1, y + (int)(now / 60 % 3), CRGB(255, 170, 0));
            }
        }
        else
        {
            _fromX = W - 9;
            _fromY = H - 2;
            Iron(_fromX, _fromY);
        }
    }
};