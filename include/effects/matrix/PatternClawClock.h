#pragma once
// Claw machine clock, HUB75 64x32 / 64x64

#include "effectmanager.h"
#include <cstdlib>
#include <ctime>

class PatternClawClock : public EffectWithId<PatternClawClock>
{
private:
    static constexpr int W = MATRIX_WIDTH;
    static constexpr int H = MATRIX_HEIGHT;
    static constexpr bool TALL = H >= 64;
    static constexpr int SY = TALL ? 2 : 1;
    static constexpr int FLOOR = H - 5;
    static constexpr int DY = FLOOR - 9 * SY;        // top of a resting digit
    static constexpr int LIFT = 8;                   // top of a carried digit
    static constexpr int REST_Y = 7;
    static constexpr int CHUTE_X = 54;               // left edge of a digit above the chute
    static constexpr int TRAY_Y = LIFT + 9 * SY;     // the tray sits just under a lifted digit
    static constexpr int PICK_X = 20;                // where the tray stops

    enum Phase { IDLE, TO_OLD, DOWN, GRAB, UP, CARRY, RELEASE, SERVE, PICK, RETRACT, BRING, LOWER, LET_GO, HOME, SLIP };

    int _shown[4] = {-1, -1, -1, -1};                // -1 = empty spot
    bool _first = true;
    Phase _phase = IDLE;
    uint32_t _since = 0;
    int _slot = 0, _old = -1, _new = -1, _jobs = 0;
    bool _slipped = false;
    int _col[4] = {0, 1, 2, 3}, _newCol = 0;          // color of each digit

    static int SlotX(int i)
    {
        static constexpr int X[4] = {1, 13, 31, 43};
        return X[i];
    }

    void Box(int x, int y, int w, int h, CRGB c)
    {
        for (int j = y; j < y + h; ++j)
            for (int i = x; i < x + w; ++i)
                if (i >= 0 && i < W && j >= 0 && j < H) g()->setPixel(i, j, c);
    }

    void Digit(int x, int y, int d, int color)
    {
        if (d < 0) return;
        static constexpr uint8_t F[10][9] = {
            {14,31,27,27,27,27,27,31,14}, {6,14,30,6,6,6,6,31,31},
            {14,31,19,3,6,12,24,31,31},   {30,31,3,3,14,3,3,31,30},
            {27,27,27,27,31,31,3,3,3},    {31,31,24,30,31,3,19,31,14},
            {14,31,24,30,31,27,27,31,14}, {31,31,3,3,6,6,12,12,12},
            {14,31,27,31,14,27,27,31,14}, {14,31,27,27,31,15,3,31,14}};
        static const CRGB C[6] = {CRGB(255, 60, 150), CRGB(255, 190, 0), CRGB(0, 220, 255),
                                  CRGB(90, 255, 40), CRGB(255, 70, 20), CRGB(170, 90, 255)};
        for (int r = 0; r < 9; ++r)
            for (int c = 0; c < 5; ++c)
                if (F[d][r] & (16 >> c)) Box(x + c * 2, y + r * SY, 2, SY, C[color]);
    }

    // x = left edge of the digit below, y = top of that digit
    void Claw(int x, int y, bool open)
    {
        const CRGB steel(190, 195, 210), dark(110, 115, 130);
        const int mid = x + 4;
        Box(mid, 3, 2, y - 7, dark);                 // cable
        Box(mid - 3, 2, 8, 2, dark);                 // trolley on the rail
        Box(mid - 2, y - 5, 6, 3, steel);            // hub
        const int out = open ? 2 : 1;
        Box(x - out, y - 3, mid - 2 - (x - out), 1, steel);
        Box(mid + 4, y - 3, x + 9 + out - (mid + 4) + 1, 1, steel);
        Box(x - out, y - 2, 1, 5, steel);
        Box(x + 9 + out, y - 2, 1, 5, steel);
        if (!open)
        {
            Box(x, y + 2, 1, 1, steel);
            Box(x + 9, y + 2, 1, 1, steel);
        }
    }

    void Cabinet()
    {
        const CRGB frame(90, 20, 130), floor(70, 40, 120);
        Box(0, 0, W, 2, frame);
        for (int x = 1; x < W; x += 4)               // running lights
            Box(x, 0, 2, 1, ((x / 4 + millis() / 250) % 3) ? CRGB(90, 60, 0) : CRGB(255, 220, 60));
        Box(0, 4, W, 1, CRGB(45, 45, 60));           // rail
        Box(0, FLOOR, CHUTE_X - 1, 1, floor);
        Box(CHUTE_X - 1, FLOOR - 4, 1, 5, CRGB(255, 80, 0));   // chute edge
    }

    void AmPm(bool pm)
    {
        static constexpr uint16_t A = 0b010101111101, P = 0b111101111100,
                                  M = 0b101111101101;
        const uint16_t first = pm ? P : A;
        const CRGB c(235, 235, 245);
        for (int i = 0; i < 12; ++i)
        {
            if (first & (1 << (11 - i))) Box(W - 8 + i % 3, H - 4 + i / 3, 1, 1, c);
            if (M & (1 << (11 - i)))     Box(W - 4 + i % 3, H - 4 + i / 3, 1, 1, c);
        }
    }

    // Plate on a sliding rod that comes in from the left; x = left edge of the digit
    void Tray(int x)
    {
        Box(0, TRAY_Y, x - 2, 1, CRGB(90, 95, 110));            // rod
        Box(x - 2, TRAY_Y, 14, 1, CRGB(230, 200, 120));         // plate
    }

    static int Tween(int a, int b, int f) { return a + (b - a) * f / 100; }

    void Next(Phase p)
    {
        _phase = p;
        _since = millis();
    }

    uint32_t Duration() const
    {
        static constexpr uint16_t MS[15] = {0, 700, 600, 300, 600, 700, 600, 1100, 400, 600, 800, 700, 250, 500, 800};
        return MS[_phase];
    }

    void Advance()
    {
        switch (_phase)
        {
            case TO_OLD:  Next(DOWN); break;
            case DOWN:    Next(GRAB); break;
            case GRAB:    Next(UP); break;
            case UP:                                  // sometimes the claw loses its grip
                if (_jobs % 3 == 2 && !_slipped) { _slipped = true; Next(SLIP); }
                else Next(CARRY);
                break;
            case SLIP:    Next(DOWN); break;          // try again
            case CARRY:   Next(RELEASE); break;
            case RELEASE:
                _shown[_slot] = -1;
                Next(_new < 0 ? HOME : SERVE);
                break;
            case SERVE:   Next(PICK); break;
            case PICK:    Next(RETRACT); break;
            case RETRACT: Next(BRING); break;
            case BRING:   Next(LOWER); break;
            case LOWER:
                _shown[_slot] = _new;
                _col[_slot] = _newCol;
                Next(LET_GO);
                break;
            case LET_GO:  Next(HOME); break;
            default:      Next(IDLE); break;
        }
    }

public:
    PatternClawClock() : EffectWithId<PatternClawClock>("Claw Clock") {}
    PatternClawClock(const JsonObjectConst & json) : EffectWithId<PatternClawClock>(json) {}

    void Start() override
    {
        _first = true;                                // show the time right away
        _phase = IDLE;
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
        if (h12 && want[0] == 0) want[0] = -1;        // no leading zero

        if (_first)
        {
            for (int i = 0; i < 4; ++i) _shown[i] = want[i];
            _first = false;
        }

        if (_phase != IDLE && millis() - _since >= Duration())
            Advance();

        if (_phase == IDLE)                           // any digit out of date?
            for (int i = 0; i < 4; ++i)
                if (_shown[i] != want[i])
                {
                    _slot = i;
                    _old = _shown[i];
                    _new = want[i];
                    _slipped = false;
                    ++_jobs;
                    do                                // a different color every time
                        _newCol = (int)(((uint32_t)rand() + millis()) % 6);
                    while (_newCol == _col[i]);
                    Next(_old < 0 ? SERVE : TO_OLD);
                    break;
                }

        const int f = _phase == IDLE ? 0 : (int)((millis() - _since) * 100 / Duration());
        const int sx = SlotX(_slot);

        // Where is the claw (cx, cy), and which digit is loose (ly < 0 = none)
        int cx = 26, cy = REST_Y, lx = 0, ly = -100, loose = -1, tray = -100, col = _col[_slot];
        bool open = true;
        switch (_phase)
        {
            case TO_OLD:  cx = Tween(26, sx, f); break;
            case DOWN:    cx = sx; cy = Tween(_slipped ? LIFT : REST_Y, DY, f); break;
            case GRAB:    cx = sx; cy = DY; open = f < 50; break;
            case UP:      cx = sx; cy = Tween(DY, LIFT, f); open = false;
                          lx = cx; ly = cy; loose = _old; break;
            case SLIP:    cx = sx; cy = LIFT; lx = sx; loose = _old;
                          ly = f < 60 ? LIFT + (DY - LIFT) * f * f / 3600           // fall
                                      : DY - (100 - f) * (f - 60) / 100;            // bounce
                          break;
            case CARRY:   cx = Tween(sx, CHUTE_X, f); cy = LIFT; open = false;
                          lx = cx; ly = cy; loose = _old; break;
            case RELEASE: cx = CHUTE_X; cy = LIFT; lx = cx; loose = _old;
                          ly = LIFT + (H - LIFT) * f * f / 10000; break;
            case SERVE:                               // tray brings the new digit
                cx = Tween(_old < 0 ? 26 : CHUTE_X, PICK_X, f); cy = LIFT;
                tray = Tween(-12, PICK_X, f);
                lx = tray; ly = LIFT; loose = _new; col = _newCol; break;
            case PICK:                                // claw closes around it
                cx = PICK_X; cy = LIFT; open = f < 50; tray = PICK_X;
                lx = PICK_X; ly = LIFT; loose = _new; col = _newCol; break;
            case RETRACT:                             // tray slides back
                cx = PICK_X; cy = LIFT; open = false;
                tray = Tween(PICK_X, -12, f);
                lx = PICK_X; ly = LIFT; loose = _new; col = _newCol; break;
            case BRING:   cx = Tween(PICK_X, sx, f); cy = LIFT; open = false;
                          lx = cx; ly = cy; loose = _new; col = _newCol; break;
            case LOWER:   cx = sx; cy = Tween(LIFT, DY, f); open = false;
                          lx = cx; ly = cy; loose = _new; col = _newCol; break;
            case LET_GO:  cx = sx; cy = DY; break;
            case HOME:    cx = Tween(_new < 0 ? CHUTE_X : sx, 26, f);
                          cy = Tween(_new < 0 ? LIFT : DY, REST_Y, f > 40 ? 100 : f * 100 / 40); break;
            default:      break;
        }

        g()->Clear();
        Cabinet();

        // Digits standing on the floor (the one being handled is drawn loose)
        const bool lifted = _phase >= UP && _phase <= BRING;
        for (int i = 0; i < 4; ++i)
            if (!(i == _slot && (lifted || _phase == LOWER || _phase == SLIP)))
                Digit(SlotX(i), DY, _shown[i], _col[i]);

        if ((millis() / 500) & 1)                     // colon
        {
            Box(26, DY + 2 * SY, 3, 2 * SY, CRGB(235, 235, 245));
            Box(26, DY + 6 * SY, 3, 2 * SY, CRGB(235, 235, 245));
        }

        if (tray > -100) Tray(tray);
        if (ly > -100) Digit(lx, ly, loose, col);
        Claw(cx, cy, open);

        if (h12) AmPm(t.tm_hour >= 12);
    }
};
