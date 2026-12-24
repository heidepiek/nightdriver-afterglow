#pragma once

//+--------------------------------------------------------------------------
//
// File:        PatternMouseClock.h
//
// NightDriverStrip / Afterglow / Mesmerizer
//
// Description:
//
//   Mouse clock for HUB75 64x32 matrices.
//
//   - The digits are made of little cheese wedges (5x7 grid)
//   - A mouse walks along the floor and nibbles crumbs
//   - A few seconds before the minute changes the mouse climbs to every digit
//     that is about to change and eats its cheese, wedge by wedge
//   - Then the new digit appears and the mouse walks back to the floor
//   - Follows the "Use 24 hour clock" setting; in 12 hour mode AM/PM is shown
//
//---------------------------------------------------------------------------

#include "effectmanager.h"
#include <cstdlib>
#include <cstring>
#include <ctime>

class PatternMouseClock : public EffectWithId<PatternMouseClock>
{
  private:
    // ---- Layout (64x32) ----
    static constexpr int BLANK_DIGIT = 10;      // Empty first hour digit in 12h mode
    static constexpr int SPACING     = 3;       // pixels between cheese wedges
    static constexpr int Y_OFFSET    = (MATRIX_HEIGHT > 32) ? (MATRIX_HEIGHT - 32) / 2 : 0;
    static constexpr int DIGIT_Y     = 2 + Y_OFFSET;
    static constexpr int FLOOR_Y     = 28 + Y_OFFSET;      // nose height of the mouse when walking
    static constexpr int AMPM_Y      = (MATRIX_HEIGHT > 32) ? (FLOOR_Y - 2) : (MATRIX_HEIGHT - 6);
    static constexpr int DIGIT_X_BASE[4]  = { 1, 16, 34, 49 };

    // 5x7 digits, one bit per cheese wedge
    static constexpr uint8_t FONT[10][7] = {
        {14,17,17,17,17,17,14}, {4,12,4,4,4,4,14},  {14,17,1,2,4,8,31},
        {14,17,1,6,1,17,14},    {2,6,10,18,31,2,2}, {31,16,30,1,1,17,14},
        {6,8,16,30,17,17,14},   {31,1,2,4,8,8,8},   {14,17,17,14,17,17,14},
        {14,17,17,15,1,2,12}
    };

    enum State : uint8_t { PATROL, EATING, RETURNING };

    State    _state        = PATROL;
    int      _x            = MATRIX_WIDTH / 2;
    int      _y            = FLOOR_Y;
    int8_t   _dir          = 1;                 // 1 = facing right, -1 = facing left
    uint32_t _frame        = 0;

    int      _shown[4]     = { BLANK_DIGIT, BLANK_DIGIT, BLANK_DIGIT, BLANK_DIGIT };
    int      _dispHour     = 0;                 // 0-23, as shown
    int      _dispMin      = 0;
    uint64_t _eaten        = 0;                 // eaten wedges of the digit being eaten

    uint8_t  _queue[4]     = {};
    uint8_t  _newVal[4]    = {};
    uint8_t  _qLen         = 0;
    uint8_t  _qIdx         = 0;
    int8_t   _pendingIdx   = -1;
    uint8_t  _pendingVal   = 0;
    int8_t   _blankFill[4] = { -1, -1, -1, -1 };   // digits that were empty, filled in at the end

    int      _lastMinute   = -1;
    bool     _animTriggered = false;
    bool     _override     = false;
    uint32_t _overrideFrame = 0;

    static constexpr int MAX_CRUMBS = 8;
    struct Crumb { int x; bool active; };
    Crumb    _crumbs[MAX_CRUMBS];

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
                hour = 12;                      // 00:xx = 12 AM, 12:xx = 12 PM
        }
        tens = (!Is24Hour() && hour < 10) ? BLANK_DIGIT : hour / 10;
        ones = hour % 10;
    }

    // Center the visible HH:MM / H:MM block on MATRIX_WIDTH (AM/PM stays put)
    int DigitX(int i) const
    {
        // 5 wedges * SPACING wide
        constexpr int digitW = 5 * SPACING; // 15
        const bool blank = (_shown[0] == BLANK_DIGIT);
        const int left  = blank ? DIGIT_X_BASE[1] : DIGIT_X_BASE[0];
        const int right = DIGIT_X_BASE[3] + digitW;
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

    // Which digits change when the minute changes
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

    // Seconds into the minute at which the mouse sets off: earlier when more digits change
    int TriggerSecond(const tm & t) const
    {
        int oldD[4], newD[4];
        NextDigits(t, oldD, newD);

        int count = 0;
        for (int i = 0; i < 4; i++)
            if (oldD[i] != newD[i] && oldD[i] != BLANK_DIGIT)
                count++;

        return 60 - (LEAD_BASE + LEAD_PER_DIGIT * count);
    }

    static constexpr int LEAD_BASE      = 1;
    static constexpr int LEAD_PER_DIGIT = 3;

    // ---- Crumbs on the floor ----

    void GenerateCrumbs()
    {
        const int spacing = (MATRIX_WIDTH - 16) / (MAX_CRUMBS + 1);
        for (int i = 0; i < MAX_CRUMBS; i++)
        {
            _crumbs[i].x = 8 + spacing * (i + 1);
            _crumbs[i].active = true;
        }
    }

    void EatCrumbs()
    {
        const int noseX = _x + _dir * 4;
        bool any = false;
        for (auto & c : _crumbs)
        {
            if (c.active && std::abs(noseX - c.x) <= 1)
                c.active = false;
            any |= c.active;
        }
        if (!any)
            GenerateCrumbs();
    }

    // ---- Eating a digit ----

    bool WedgeAt(int digit, int idx) const
    {
        return (FONT[digit][idx / 5] >> (4 - idx % 5)) & 1;
    }

    // Nearest wedge that is left. Wedges within reach of the nose are eaten.
    bool NextWedge(int digitIdx, int & tx, int & ty)
    {
        const int noseX = _x + _dir * 4;
        int best = 1000;

        for (int idx = 0; idx < 35; idx++)
        {
            if (!WedgeAt(_shown[digitIdx], idx) || ((_eaten >> idx) & 1))
                continue;

            const int wx = DigitX(digitIdx) + (idx % 5) * SPACING + 1;
            const int wy = DIGIT_Y + (idx / 5) * SPACING + 1;
            const int ahead = (wx - _x) * _dir;

            if (ahead >= 2 && ahead <= 5 && std::abs(wy - _y) <= 1)
            {
                _eaten |= 1ULL << idx;          // right in front of the nose
                continue;
            }

            const int dist = std::abs(wx - noseX) + std::abs(wy - _y);
            if (dist < best)
            {
                best = dist;
                tx = wx;
                ty = wy;
            }
        }
        return best < 1000;
    }

    void StartTrigger(const tm & t)
    {
        int oldD[4], newD[4];
        NextDigits(t, oldD, newD);

        memset(_blankFill, -1, sizeof(_blankFill));
        _qLen = 0;
        for (int i = 0; i < 4; i++)
        {
            if (oldD[i] == BLANK_DIGIT && newD[i] != BLANK_DIGIT)
                _blankFill[i] = newD[i];        // nothing to eat, fill in at the end
            else if (oldD[i] != newD[i])
            {
                _queue[_qLen]  = i;
                _newVal[_qLen] = newD[i];
                _qLen++;
            }
        }
        _qIdx = 0;

        if (_qLen > 0)
        {
            _animTriggered = true;
            _override = true;
            _overrideFrame = _frame;
            _eaten = 0;
            _state = EATING;
        }
        else
            memset(_blankFill, -1, sizeof(_blankFill));
    }

    // ---- Movement ----

    void UpdatePatrol()
    {
        if (_frame % 3 != 0)
            return;

        const int right = Is24Hour() ? MATRIX_WIDTH - 7 : MATRIX_WIDTH - 14;   // keep clear of AM/PM
        _x += _dir;
        if (_x >= right) _dir = -1;
        if (_x <= 6)     _dir = 1;
        EatCrumbs();
    }

    void UpdateEating()
    {
        const int digitIdx = _queue[_qIdx];
        int tx = 0, ty = 0;

        if (!NextWedge(digitIdx, tx, ty))
        {
            // Digit finished: the new one shows up when the mouse is back on the floor
            _pendingIdx = digitIdx;
            _pendingVal = _newVal[_qIdx];
            _qIdx++;
            _state = RETURNING;
            return;
        }

        const int ahead = (tx - _x) * _dir;
        if (ahead < 0)
            _dir = -_dir;                       // wedge is behind us: turn around
        else if (ahead < 2)
            _x -= _dir;                         // just in front of the body: back up a bit
        else if (ahead > 5)
            _x += _dir;                         // walk towards it
        else if (_y != ty)
            _y += (ty > _y) ? 1 : -1;           // nose is at the wedge: climb or descend

        EatCrumbs();
    }

    void UpdateReturning()
    {
        if (_y < FLOOR_Y)
        {
            _y++;
            EatCrumbs();
            return;
        }

        _y = FLOOR_Y;
        if (_pendingIdx >= 0)
        {
            _shown[_pendingIdx] = _pendingVal;
            _pendingIdx = -1;
            _eaten = 0;
        }

        if (_qIdx < _qLen)
            _state = EATING;
        else
        {
            for (int i = 0; i < 4; i++)
                if (_blankFill[i] >= 0)
                {
                    _shown[i] = _blankFill[i];
                    _blankFill[i] = -1;
                }
            _state = PATROL;
            _dir = (random8() & 1) ? 1 : -1;
            // _override stays on until the real clock has caught up, see Update()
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
            StartTrigger(t);

        // Finished: hand back to the real time once it shows the same digits
        if (_override && _state == PATROL && _qIdx >= _qLen)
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
            _y = FLOOR_Y;
            _pendingIdx = -1;
            _eaten = 0;
            memset(_blankFill, -1, sizeof(_blankFill));
            SyncDisplayedTime(t);
        }

        switch (_state)
        {
            case PATROL:    UpdatePatrol();    break;
            case EATING:    UpdateEating();    break;
            case RETURNING: UpdateReturning(); break;
        }
    }

    // ---- Drawing ----

    void Pixel(int x, int y, const CRGB & c)
    {
        if (x >= 0 && x < MATRIX_WIDTH && y >= 0 && y < MATRIX_HEIGHT)
            g()->setPixel(x, y, c);
    }

    // A cheese wedge: a little triangle of 3 pixels
    void DrawWedge(int x, int y)
    {
        const CRGB cheese(255, 190, 0);
        Pixel(x + 1, y,     cheese);
        Pixel(x,     y + 1, cheese);
        Pixel(x + 1, y + 1, cheese);
    }

    void DrawDigit(int idx, bool masked)
    {
        const int value = _shown[idx];
        if (value < 0 || value > 9)
            return;

        for (int n = 0; n < 35; n++)
            if (WedgeAt(value, n) && !(masked && ((_eaten >> n) & 1)))
                DrawWedge(DigitX(idx) + (n % 5) * SPACING, DIGIT_Y + (n / 5) * SPACING);
    }

    void DrawColon()
    {
        const int cx = (DigitX(1) + 5 * SPACING + DigitX(2)) / 2;
        DrawWedge(cx, DIGIT_Y + 6);
        DrawWedge(cx, DIGIT_Y + 13);
    }

    // "AM" or "PM" in the bottom right corner
    void DrawAmPm(bool pm)
    {
        static constexpr uint8_t A[5] = { 2, 5, 7, 5, 5 };
        static constexpr uint8_t P[5] = { 7, 5, 7, 4, 4 };
        static constexpr uint8_t M[5] = { 5, 7, 7, 5, 5 };
        const uint8_t * letters[2] = { pm ? P : A, M };
        const CRGB color(0, 150, 255);

        for (int i = 0; i < 2; i++)
            for (int row = 0; row < 5; row++)
                for (int col = 0; col < 3; col++)
                    if (letters[i][row] & (4 >> col))
                        Pixel(MATRIX_WIDTH - 7 + i * 4 + col, AMPM_Y + row, color);
    }

    // Side view of a mouse, 9x6, facing right. b = body, p = pink, e = eye
    void DrawMouse()
    {
        static constexpr const char * SPRITE[2][6] = {
            { "....pp...", "...bppb..", "..bbbbeb.", ".bbbbbbbp", "pbbbbbbb.", "p.p...p.." },
            { "....pp...", "...bppb..", "..bbbbeb.", ".bbbbbbbp", "pbbbbbbb.", "p..p.p..." }
        };
        const int frame = (_frame / 4) % 2;
        const CRGB body(150, 140, 160), pink(255, 100, 140), eye(0, 0, 0);

        for (int row = 0; row < 6; row++)
            for (int col = 0; col < 9; col++)
            {
                const char c = SPRITE[frame][row][col];
                if (c == '.') continue;
                Pixel(_x + (col - 4) * _dir, _y + row - 3, c == 'b' ? body : c == 'p' ? pink : eye);
            }
    }

  public:
    PatternMouseClock() : EffectWithId<PatternMouseClock>("Mouse Clock") {}
    PatternMouseClock(const JsonObjectConst & jsonObject) : EffectWithId<PatternMouseClock>(jsonObject) {}

    bool ShouldShowTitle() const { return false; }

    size_t DesiredFramesPerSecond() const override { return 30; }
    bool RequiresDoubleBuffering() const override { return false; }

    void Start() override
    {
        const time_t raw = time(nullptr);
        struct tm t = {};
        localtime_r(&raw, &t);

        SyncDisplayedTime(t);
        GenerateCrumbs();
        _x = MATRIX_WIDTH / 2;
        _y = FLOOR_Y;
        _dir = 1;
        _state = PATROL;
        _animTriggered = false;
        _override = false;
        _lastMinute = t.tm_min;
        _pendingIdx = -1;
        _eaten = 0;
        _qLen = _qIdx = 0;
        memset(_blankFill, -1, sizeof(_blankFill));
    }

    void Draw() override
    {
        g()->Clear();

        const time_t raw = time(nullptr);
        struct tm t = {};
        localtime_r(&raw, &t);

        Update(t);

        const int maskIdx = (_state == EATING) ? _queue[_qIdx] : _pendingIdx;
        for (int i = 0; i < 4; i++)
            DrawDigit(i, i == maskIdx);

        if ((millis() % 1000) < 500)
            DrawColon();

        if (!Is24Hour())
            DrawAmPm(_dispHour >= 12);

        for (const auto & c : _crumbs)
            if (c.active)
                Pixel(c.x, FLOOR_Y, CRGB(255, 220, 90));

        DrawMouse();
    }
};
