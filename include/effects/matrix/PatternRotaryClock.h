#pragma once
// 1970s avocado rotary phone clock, HUB75 64x32 / 64x64

#include "effectmanager.h"
#include <cmath>
#include <ctime>

class PatternRotaryClock : public EffectWithId<PatternRotaryClock>
{
private:
    static constexpr int W = MATRIX_WIDTH;
    static constexpr int H = MATRIX_HEIGHT;
    static constexpr bool TALL = H >= 64;
    static constexpr bool TEST_RING = false;             // true = ring on every new minute

    static constexpr int CX = TALL ? 31 : 17;            // phone position and size
    static constexpr int CY = TALL ? 43 : 19;
    static constexpr int R  = TALL ? 17 : 11;
    static constexpr uint32_t RING_MS = 4000;
    static constexpr int LIFT_MS = 500;                  // time to pick up or hang up
    static constexpr int LIFT = TALL ? 7 : 5;            // how far the handset goes up

    int _shown[4] = {-1, -1, -1, -1};
    bool _first = true;
    int _slot = -1;              // digit being dialled, -1 = none
    uint32_t _since = 0;
    int _minute = -1;
    uint32_t _ring = 0;
    bool _ringing = false;
    int _up = 0;                 // 0 = on the hook, LIFT_MS = picked up
    uint32_t _last = 0;

    void Px(int x, int y, CRGB c)
    {
        if (x >= 0 && x < W && y >= 0 && y < H) g()->setPixel(x, y, c);
    }

    void Box(int x, int y, int w, int h, CRGB c)
    {
        for (int j = y; j < y + h; ++j)
            for (int i = x; i < x + w; ++i)
                Px(i, j, c);
    }

    void Disc(int x, int y, int r, CRGB c)
    {
        for (int j = -r; j <= r; ++j)
            for (int i = -r; i <= r; ++i)
                if (i * i + j * j <= r * r + r / 2) Px(x + i, y + j, c);
    }

    // 3x5 digits, drawn double size
    void Digit(int x, int y, int d)
    {
        if (d < 0) return;
        static constexpr uint16_t F[10] = {
            0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001111001111,
            0b101101111001001, 0b111100111001111, 0b111100111101111, 0b111001001001001,
            0b111101111101111, 0b111101111001111};
        for (int i = 0; i < 15; ++i)
            if (F[d] & (1 << (14 - i))) Box(x + (i % 3) * 2, y + (i / 3) * 2, 2, 2, CRGB(255, 165, 30));
    }

    // turn = how far the dial is wound (radians), hole = which hole lights up
    void Phone(float turn, int hole, int shake, int lift)
    {
        const CRGB body(115, 140, 20), dark(55, 70, 8), hi(170, 195, 50);

        // Base: a wedge that gets wider towards the desk
        const int top = CY - R / 2, bottom = CY + R + 1;
        for (int y = top; y <= bottom; ++y)
        {
            const int half = R + 1 + (y - top) * 3 / (bottom - top);
            Box(CX - half, y, 2 * half + 1, 1, y == bottom ? dark : body);
        }

        // The two hooks of the cradle, visible once the handset is off
        const int rest = CY - R - (TALL ? 3 : 2);
        const int ear = TALL ? 3 : 2;
        for (int side = -1; side <= 1; side += 2)
            Box(CX + side * (R - ear - 2) - 1, rest + ear, 3, top - rest - ear, dark);

        // Dial with ten finger holes
        const int dy = CY + 1;
        Disc(CX, dy, R - 1, CRGB(235, 205, 140));
        const float rr = TALL ? R - 4.0f : R - 3.0f;
        for (int i = 0; i < 10; ++i)
        {
            const float a = (60 + i * 30) * 0.0174533f + turn;
            const int x = (int)lroundf(CX + rr * cosf(a));
            const int y = (int)lroundf(dy + rr * sinf(a));
            const CRGB c = i == hole ? CRGB(255, 80, 0) : CRGB(25, 15, 8);
            if (TALL) Disc(x, y, 2, c);
            else      Box(x, y, 2, 2, c);
        }
        Disc(CX, dy, TALL ? 5 : 3, dark);

        // Finger stop
        for (int i = (int)rr - 2; i <= R; ++i)
            Px((int)lroundf(CX + i * 0.83f), (int)lroundf(dy + i * 0.56f), CRGB(230, 230, 230));

        // Handset, drawn last so it passes in front; it keeps its shape when lifted
        const int ht = rest + shake;
        auto off = [&](int) { return lift; };
        for (int i = -R; i <= R; ++i)
        {
            Box(CX + i, ht - off(i), 1, 3, body);
            if (i > -R + 1 && i < R - 1) Px(CX + i, ht - off(i), hi);
        }
        Disc(CX - R, ht + ear - off(-R), ear, body);
        Disc(CX + R, ht + ear - off(R), ear, body);

        // The curly cord stays visible, also on the hook
        {
            const int from = ht + 2 * ear + 1 - off(-R), to = bottom - 2;
            for (int y = from; y <= to; ++y)
            {
                static constexpr int CURL[4] = {0, 1, 0, -1};
                const int half = R + 1 + (y > top ? (y - top) * 3 / (bottom - top) : 0);
                const int edge = CX - half - 2;
                const int x = CX - R + (edge - (CX - R)) * (y - from) / (to - from + 1);
                Px(x + CURL[y & 3], y, CRGB(150, 180, 40));
            }
        }

        if (shake)                                       // ringing lines
            for (int i = 0; i < 3; ++i)
            {
                const CRGB c(255, 220, 80);
                Px(CX - R - 5 - i, ht - 1 + i * 3, c);  Px(CX - R - 4 - i, ht - 1 + i * 3, c);
                Px(CX + R + 5 + i, ht - 1 + i * 3, c);  Px(CX + R + 4 + i, ht - 1 + i * 3, c);
            }
    }

    void AmPm(bool pm)
    {
        static constexpr uint16_t A = 0b010101111101, P = 0b111101111100,
                                  M = 0b101111101101;
        const uint16_t first = pm ? P : A;
        const CRGB c(235, 205, 140);
        for (int i = 0; i < 12; ++i)
        {
            if (first & (1 << (11 - i))) Px(W - 7 + i % 3, H - 4 + i / 3, c);
            if (M & (1 << (11 - i)))     Px(W - 3 + i % 3, H - 4 + i / 3, c);
        }
    }

public:
    PatternRotaryClock() : EffectWithId<PatternRotaryClock>("Rotary Phone Clock") {}
    PatternRotaryClock(const JsonObjectConst & json) : EffectWithId<PatternRotaryClock>(json) {}

    void Start() override
    {
        _first = true;
        _slot = -1;
        _ringing = false;
        _up = 0;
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
        int want[4] = {hour / 10, hour % 10, t.tm_min / 10, t.tm_min % 10};
        if (h12 && want[0] == 0) want[0] = -1;

        const uint32_t now = millis();
        if (_first)
        {
            for (int i = 0; i < 4; ++i) _shown[i] = want[i];
            _minute = t.tm_min;
            _first = false;
        }
        if (t.tm_min != _minute)
        {
            _minute = t.tm_min;
            if (TEST_RING || t.tm_min == 0) { _ringing = true; _ring = now; }
        }
        if (_ringing && now - _ring >= RING_MS) _ringing = false;

        // Pick up the handset when there is something to dial, hang up when done
        if (h12 && want[0] < 0) _shown[0] = -1;
        bool busy = _slot >= 0;
        for (int i = 0; i < 4; ++i)
            if (_shown[i] != want[i]) busy = true;
        const int step = (int)(now - _last > 100 ? 100 : now - _last);
        _last = now;
        _up += (busy && !_ringing) ? step : -step;
        if (_up < 0) _up = 0;
        if (_up > LIFT_MS) _up = LIFT_MS;

        // Pick the next digit that has to be dialled
        if (!_ringing && _slot < 0 && _up == LIFT_MS)
            for (int i = 0; i < 4; ++i)
                if (_shown[i] != want[i])
                {
                    if (want[i] < 0) { _shown[i] = -1; continue; }
                    _slot = i;
                    _since = now;
                    break;
                }

        float turn = 0;
        int hole = -1, shake = 0;
        if (_slot >= 0)                                  // wind, pause, spin back
        {
            const int d = want[_slot] < 0 ? 0 : want[_slot];
            const int pulses = d == 0 ? 10 : d;
            const uint32_t wind = 250 + pulses * 70, pause = 150, back = pulses * 130;
            const uint32_t e = now - _since;
            const float full = pulses * 30 * 0.0174533f;
            hole = pulses - 1;
            if (e < wind)                     turn = full * e / wind;
            else if (e < wind + pause)        turn = full;
            else if (e < wind + pause + back) turn = full * (wind + pause + back - e) / back;
            else
            {
                _shown[_slot] = want[_slot];
                _slot = -1;
                hole = -1;
            }
        }

        if (_ringing && (now - _ring) % 1000 < 600)      // ring, pause, ring
            shake = ((now / 60) & 1) ? 1 : -1;

        g()->Clear();
        Box(0, 0, W, H, CRGB(22, 10, 3));
        Phone(turn, hole, shake, _up * LIFT / LIFT_MS);

        if (TALL)
        {
            for (int i = 0; i < 4; ++i)
            {
                static constexpr int X[4] = {13, 21, 37, 45};
                Digit(X[i], 5, _shown[i]);
            }
            Box(31, 7, 2, 2, CRGB(255, 165, 30));
            Box(31, 11, 2, 2, CRGB(255, 165, 30));
        }
        else
        {
            Digit(40, 4, _shown[0]);  Digit(48, 4, _shown[1]);
            Digit(40, 18, _shown[2]); Digit(48, 18, _shown[3]);
        }

        if (h12) AmPm(t.tm_hour >= 12);
    }
};
