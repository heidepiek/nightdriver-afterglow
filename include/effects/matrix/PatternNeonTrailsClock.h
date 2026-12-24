#pragma once

//+--------------------------------------------------------------------------
//
// File:        PatternNeonTrailsClock.h
//
// NightDriverStrip / Afterglow / Mesmerizer
//
// Description:
//
//   Neon Trails clock for HUB75 matrices (64x32 and up).
//
//   - Two glowing dots roam over a dim grid and leave fading trails
//   - The time is shown as 7-segment digits in neon cyan
//   - A few seconds before the minute changes, the digits that change are
//     redrawn segment by segment by a bright light, then the new digit lights up
//   - Follows the "Use 24 hour clock" setting; in 12 hour mode AM/PM is shown
//
//---------------------------------------------------------------------------

#include "effectmanager.h"
#include <cstdlib>
#include <cstring>
#include <ctime>

class PatternNeonTrailsClock : public EffectWithId<PatternNeonTrailsClock>
{
  private:
    // ---- Layout (64x32, centered vertically on taller matrices) ----
    static constexpr int BLANK_DIGIT = 10;                  // Empty first hour digit in 12h mode
    static constexpr int DIGIT_W     = 10;                  // digit is 11 pixels wide
    static constexpr int DIGIT_H     = 20;                  // and 21 pixels high
    static constexpr int Y_OFFSET    = (MATRIX_HEIGHT > 32) ? (MATRIX_HEIGHT - 32) / 2 : 0;
    static constexpr int DIGIT_Y     = 3 + Y_OFFSET;
    static constexpr int DIGIT_X_BASE[4]  = { 5, 19, 35, 49 };
    static constexpr int AMPM_X      = MATRIX_WIDTH - 7;
    static constexpr int AMPM_Y      = DIGIT_Y + DIGIT_H + 4;

    // Segments a..g as bits 0..6
    static constexpr uint8_t MASK[11] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x00 };

    // Corners of a digit (0 = left/right, 0 = top/middle/bottom)
    static constexpr int VX[6] = { 0, DIGIT_W, 0, DIGIT_W, 0, DIGIT_W };
    static constexpr int VY[6] = { 0, 0, DIGIT_H / 2, DIGIT_H / 2, DIGIT_H, DIGIT_H };

    // Which two corners each segment connects: a, b, c, d, e, f, g
    static constexpr uint8_t ENDS[7][2] = { {0,1}, {1,3}, {3,5}, {4,5}, {2,4}, {0,2}, {2,3} };

    static constexpr int SPEED       = 2;                   // pixels per frame while drawing a segment
    static constexpr int FPS         = 30;

    // ---- Light dots ----
    static constexpr int TRAIL_LEN = 26;

    struct Cycle
    {
        int  x = 0, y = 0;
        int  dir = 0;                                       // 0 = right, 1 = down, 2 = left, 3 = up
        int  run = 0;
        int  n = 0;
        int  tx[TRAIL_LEN] = {};
        int  ty[TRAIL_LEN] = {};
    };

    Cycle _c[2];

    // ---- Clock state ----
    enum State : uint8_t { PATROL, TRACING };

    State    _state     = PATROL;
    uint32_t _frame     = 0;
    int      _shown[4]  = { BLANK_DIGIT, BLANK_DIGIT, BLANK_DIGIT, BLANK_DIGIT };
    int      _target[4] = { 0, 0, 0, 0 };
    int      _dispHour  = 0;
    int      _dispMin   = 0;

    uint8_t  _queue[4]  = {};
    uint8_t  _qLen      = 0;
    uint8_t  _qIdx      = 0;
    int      _seg       = 0;                                // segment being drawn (0-6)
    int      _prog      = 0;                                // pixels drawn of that segment

    int      _lastMinute    = -1;
    bool     _animTriggered = false;
    bool     _override      = false;
    uint32_t _overrideFrame = 0;

    // ---- Time helpers ----

    static bool Is24Hour()
    {
        return g_ptrSystem->GetDeviceConfig().Use24HourClock();
    }

    // Hour (0-23) -> the two hour digits that are shown
    static void HourDigits(int hour, int & tens, int & ones)
    {
        if (!Is24Hour())
        {
            hour %= 12;
            if (hour == 0)
                hour = 12;                                  // 00:xx = 12 AM, 12:xx = 12 PM
        }
        tens = (!Is24Hour() && hour < 10) ? BLANK_DIGIT : hour / 10;
        ones = hour % 10;
    }

    // Center the visible HH:MM / H:MM block on MATRIX_WIDTH (AM/PM stays put)
    int DigitX(int i) const
    {
        const bool blank = (_shown[0] == BLANK_DIGIT);
        const int left  = blank ? DIGIT_X_BASE[1] : DIGIT_X_BASE[0];
        const int right = DIGIT_X_BASE[3] + DIGIT_W; // DIGIT_W = 10
        const int wantLeft = (MATRIX_WIDTH - (right - left)) / 2;
        const int off = wantLeft - left;
        return DIGIT_X_BASE[i] + off;
    }

    void SyncDisplayedTime(const tm & t)
    {
        _dispHour = t.tm_hour;
        _dispMin  = t.tm_min;
        HourDigits(_dispHour, _shown[0], _shown[1]);
        _shown[2] = _dispMin / 10;
        _shown[3] = _dispMin % 10;
    }

    void NextDigits(const tm & t, int (&oldD)[4], int (&newD)[4]) const
    {
        const int nextMin  = (t.tm_min + 1) % 60;
        const int nextHour = (nextMin == 0) ? (t.tm_hour + 1) % 24 : t.tm_hour;

        HourDigits(_dispHour, oldD[0], oldD[1]);
        oldD[2] = _dispMin / 10;
        oldD[3] = _dispMin % 10;
        HourDigits(nextHour, newD[0], newD[1]);
        newD[2] = nextMin / 10;
        newD[3] = nextMin % 10;
    }

    // Second of the minute at which the redrawing starts: earlier when more digits change
    int TriggerSecond(const tm & t) const
    {
        int oldD[4], newD[4];
        NextDigits(t, oldD, newD);

        // Frames needed to draw all digits that change
        int frames = 0;
        for (int i = 0; i < 4; i++)
            if (oldD[i] != newD[i])
                for (int seg = 0; seg < 7; seg++)
                    if (MASK[newD[i]] & (1 << seg))
                        frames += (SegLen(seg) + SPEED - 1) / SPEED + 1;

        return 60 - (frames / FPS + 1);
    }

    void StartTrace(const tm & t)
    {
        int oldD[4], newD[4];
        NextDigits(t, oldD, newD);

        _qLen = 0;
        for (int i = 0; i < 4; i++)
        {
            _shown[i]  = oldD[i];
            _target[i] = newD[i];
            if (oldD[i] != newD[i])
                _queue[_qLen++] = i;
        }
        _qIdx = 0;
        _seg = 0;
        _prog = 0;

        if (_qLen > 0)
        {
            _animTriggered = true;
            _override = true;
            _overrideFrame = _frame;
            _state = TRACING;
        }
    }

    // ---- Segment helpers ----

    static int SegLen(int seg)
    {
        const int a = ENDS[seg][0], b = ENDS[seg][1];
        return std::abs(VX[b] - VX[a]) + std::abs(VY[b] - VY[a]);
    }

    // Pixel number n (0 = start) of a segment, relative to the top left of the digit
    static void SegPixel(int seg, int n, int & px, int & py)
    {
        const int a = ENDS[seg][0], b = ENDS[seg][1];
        const int dx = (VX[b] > VX[a]) - (VX[b] < VX[a]);
        const int dy = (VY[b] > VY[a]) - (VY[b] < VY[a]);
        px = VX[a] + dx * n;
        py = VY[a] + dy * n;
    }

    // Next segment that is lit for this digit, starting at 'from' (7 = none left)
    static int NextSegment(int value, int from)
    {
        while (from < 7 && !(MASK[value] & (1 << from)))
            from++;
        return from;
    }

    // ---- Light dots ----

    void MoveCycle(Cycle & c)
    {
        static constexpr int DX[4] = { 1, 0, -1, 0 };
        static constexpr int DY[4] = { 0, 1, 0, -1 };

        c.run++;
        auto outside = [](int x, int y) { return x < 0 || x >= MATRIX_WIDTH || y < 0 || y >= MATRIX_HEIGHT; };

        int nx = c.x + DX[c.dir], ny = c.y + DY[c.dir];
        if (outside(nx, ny) || (c.run >= 4 && (random8() % 10) == 0))
        {
            c.dir = (c.dir + ((random8() & 1) ? 1 : 3)) % 4;
            c.run = 0;
            nx = c.x + DX[c.dir];
            ny = c.y + DY[c.dir];
            if (outside(nx, ny))
            {
                c.dir = (c.dir + 2) % 4;
                nx = c.x + DX[c.dir];
                ny = c.y + DY[c.dir];
            }
        }
        c.x = nx;
        c.y = ny;

        if (c.n < TRAIL_LEN)
        {
            c.tx[c.n] = c.x;
            c.ty[c.n] = c.y;
            c.n++;
        }
        else
        {
            for (int i = 1; i < TRAIL_LEN; i++)
            {
                c.tx[i - 1] = c.tx[i];
                c.ty[i - 1] = c.ty[i];
            }
            c.tx[TRAIL_LEN - 1] = c.x;
            c.ty[TRAIL_LEN - 1] = c.y;
        }
    }

    // ---- Update ----

    void UpdateTrace()
    {
        const int digit = _queue[_qIdx];
        _seg = NextSegment(_target[digit], _seg);

        if (_seg >= 7)
        {
            // Digit done
            _qIdx++;
            _seg = 0;
            _prog = 0;
            if (_qIdx >= _qLen)
            {
                for (int i = 0; i < 4; i++)
                    _shown[i] = _target[i];
                _state = PATROL;
                // _override stays on until the real clock has caught up, see Update()
            }
            return;
        }

        _prog += SPEED;
        if (_prog >= SegLen(_seg))
        {
            _seg++;
            _prog = 0;
        }
    }

    void Update(const tm & t)
    {
        _frame++;

        if (!_override)
            SyncDisplayedTime(t);

        if (t.tm_min != _lastMinute)
        {
            _lastMinute = t.tm_min;
            _animTriggered = false;
        }

        if (t.tm_sec >= TriggerSecond(t) && !_animTriggered && _state == PATROL)
            StartTrace(t);

        // Finished: hand back to the real time once it shows the same digits
        if (_override && _state == PATROL)
        {
            int hTens, hOnes;
            HourDigits(t.tm_hour, hTens, hOnes);
            if (hTens == _shown[0] && hOnes == _shown[1] &&
                t.tm_min / 10 == _shown[2] && t.tm_min % 10 == _shown[3])
            {
                _override = false;
                SyncDisplayedTime(t);
            }
        }

        // Safety: never stay out of sync with the real time for long
        if (_override && (_frame - _overrideFrame) > 20 * 30)
        {
            _override = false;
            _state = PATROL;
            SyncDisplayedTime(t);
        }

        if ((_frame & 1) == 0)
        {
            MoveCycle(_c[0]);
            MoveCycle(_c[1]);
        }

        if (_state == TRACING)
            UpdateTrace();
    }

    // ---- Drawing ----

    void Pixel(int x, int y, const CRGB & c)
    {
        if (x >= 0 && x < MATRIX_WIDTH && y >= 0 && y < MATRIX_HEIGHT)
            g()->setPixel(x, y, c);
    }

    static CRGB Scale(const CRGB & c, int f)               // f = 0-255
    {
        return CRGB((c.r * f) / 255, (c.g * f) / 255, (c.b * f) / 255);
    }

    void DrawGrid()
    {
        const CRGB grid(0, 0, 22);
        for (int x = 0; x < MATRIX_WIDTH; x += 8)
            for (int y = 0; y < MATRIX_HEIGHT; y++)
                Pixel(x, y, grid);
        for (int y = 0; y < MATRIX_HEIGHT; y += 8)
            for (int x = 0; x < MATRIX_WIDTH; x++)
                Pixel(x, y, grid);
    }

    void DrawTrail(const Cycle & c, const CRGB & color)
    {
        for (int i = 0; i < c.n; i++)
            Pixel(c.tx[i], c.ty[i], Scale(color, 40 + (215 * (i + 1)) / c.n));
    }

    // A whole digit, or only some of its segments
    void DrawDigit(int idx, int value, const CRGB & color, int upToSeg = 7, int partialSeg = -1, int partialPx = 0)
    {
        if (value < 0 || value > 10)
            return;

        for (int seg = 0; seg < 7; seg++)
        {
            if (!(MASK[value] & (1 << seg)))
                continue;

            int count = 0;
            if (seg < upToSeg)
                count = SegLen(seg) + 1;
            else if (seg == partialSeg)
                count = partialPx;

            for (int n = 0; n < count; n++)
            {
                int px, py;
                SegPixel(seg, n, px, py);
                Pixel(DigitX(idx) + px, DIGIT_Y + py, color);
            }
        }
    }

    void DrawColon()
    {
        const CRGB cyan(0, 230, 255);
        // Midpoint between hour-ones and minute-tens
        const int cx = (DigitX(1) + DIGIT_W + DigitX(2)) / 2;
        for (int dy = 0; dy < 2; dy++)
            for (int dx = 0; dx < 2; dx++)
            {
                Pixel(cx + dx, DIGIT_Y + 6 + dy, cyan);
                Pixel(cx + dx, DIGIT_Y + 13 + dy, cyan);
            }
    }

    // "AM" or "PM" in the bottom right corner
    void DrawAmPm(bool pm)
    {
        static constexpr uint8_t A[5] = { 2, 5, 7, 5, 5 };
        static constexpr uint8_t P[5] = { 7, 5, 7, 4, 4 };
        static constexpr uint8_t M[5] = { 5, 7, 7, 5, 5 };
        const uint8_t * letters[2] = { pm ? P : A, M };
        const CRGB color(255, 255, 255);

        for (int i = 0; i < 2; i++)
            for (int row = 0; row < 5; row++)
                for (int col = 0; col < 3; col++)
                    if (letters[i][row] & (4 >> col))
                        Pixel(AMPM_X + i * 4 + col, AMPM_Y + row, color);
    }

    void DrawDigits()
    {
        const CRGB cyan(0, 230, 255), dim(0, 55, 65), yellow(255, 220, 0), white(255, 255, 255);

        if (_state != TRACING)
        {
            for (int d = 0; d < 4; d++)
                DrawDigit(d, _shown[d], cyan);
            return;
        }

        for (int d = 0; d < 4; d++)
        {
            int pos = -1;
            for (int i = 0; i < _qLen; i++)
                if (_queue[i] == d)
                    pos = i;

            if (pos < 0)
                DrawDigit(d, _shown[d], dim);                   // not changing
            else if (pos < _qIdx)
                DrawDigit(d, _target[d], cyan);                 // already redrawn
            else if (pos > _qIdx)
                DrawDigit(d, _shown[d], dim);                   // waiting for its turn
            else
            {
                DrawDigit(d, _target[d], yellow, _seg, _seg, _prog);
                if (_seg < 7)
                {
                    int px, py;
                    SegPixel(_seg, std::min(_prog, SegLen(_seg)), px, py);
                    Pixel(DigitX(d) + px, DIGIT_Y + py, white);
                }
            }
        }
    }

  public:
    PatternNeonTrailsClock() : EffectWithId<PatternNeonTrailsClock>("Neon Trails") {}
    PatternNeonTrailsClock(const JsonObjectConst & jsonObject) : EffectWithId<PatternNeonTrailsClock>(jsonObject) {}

    bool ShouldShowTitle() const { return false; }

    size_t DesiredFramesPerSecond() const override { return FPS; }
    bool RequiresDoubleBuffering() const override { return false; }

    void Start() override
    {
        const time_t raw = time(nullptr);
        struct tm t = {};
        localtime_r(&raw, &t);

        SyncDisplayedTime(t);
        _state = PATROL;
        _animTriggered = false;
        _override = false;
        _lastMinute = t.tm_min;
        _qLen = _qIdx = 0;

        _c[0] = Cycle();
        _c[0].x = 4;
        _c[0].y = MATRIX_HEIGHT - 4;
        _c[0].dir = 0;
        _c[1] = Cycle();
        _c[1].x = MATRIX_WIDTH - 5;
        _c[1].y = MATRIX_HEIGHT - 4;
        _c[1].dir = 2;
    }

    void Draw() override
    {
        g()->Clear();

        const time_t raw = time(nullptr);
        struct tm t = {};
        localtime_r(&raw, &t);

        Update(t);

        DrawGrid();
        DrawTrail(_c[0], CRGB(0, 230, 255));
        DrawTrail(_c[1], CRGB(255, 0, 200));

        DrawDigits();

        // Blinking colon, once per second, like the other clocks
        if ((millis() % 1000) < 500)
            DrawColon();

        if (!Is24Hour())
            DrawAmPm(_dispHour >= 12);

        Pixel(_c[0].x, _c[0].y, CRGB(255, 255, 255));
        Pixel(_c[1].x, _c[1].y, CRGB(255, 120, 230));
    }
};
