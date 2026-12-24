#pragma once

//+--------------------------------------------------------------------------
//
// File:        PatternPacmanClock.h
//
// NightDriverStrip / Afterglow / Mesmerizer
//
// Description:
//
//   Pac-Man clock for HUB75 64x32 matrices.
//
//   - Digits are drawn as pellets (5x7 grid)
//   - Pac-Man patrols along the bottom eating small pellets
//   - Just before the minute changes (~56s) Pac-Man leaves the patrol
//     line, travels to each digit that is about to change, and eats
//     the pellets that form that digit following a predefined path.
//   - After eating, the new digit appears and Pac-Man returns to patrol.
//
//   Adapted from the OLED Pac-Man clock (SmallOLED-PCMonitor) for the
//   NightDriver / Afterglow matrix effect framework.
//
//   Tuned for 64x32 HUB75 panels (MATRIX_WIDTH / MATRIX_HEIGHT).
//
//---------------------------------------------------------------------------

#include "effectmanager.h"
#include <cmath>
#include <cstring>
#include <vector>

class PatternPacmanClock : public EffectWithId<PatternPacmanClock>
{
private:
    // ---- Layout (tuned for 64x32) ----
    static constexpr int DIGIT_GRID_W     = 5;
    static constexpr int DIGIT_GRID_H     = 7;
    static constexpr int PELLET_SPACING   = 2;          // pixels between pellet centers
    static constexpr int PELLET_SIZE      = 0;          // 0 = single pixel (looks best on 64x32)
    static constexpr int Y_OFFSET         = (MATRIX_HEIGHT > 32) ? (MATRIX_HEIGHT - 32) / 2 : 0;
    static constexpr int TIME_Y           = 5 + Y_OFFSET;          // top of digit grid
    static constexpr int PATROL_Y         = 27 + Y_OFFSET;         // Pac-Man patrol line
    static constexpr int PACMAN_RADIUS    = 4;
    static constexpr int AMPM_X           = MATRIX_WIDTH - 7;    // AM/PM, right side (12h mode)
    static constexpr int AMPM_Y           = (MATRIX_HEIGHT > 32) ? (PATROL_Y - 2) : (MATRIX_HEIGHT - 6);

    // Digit X positions: HH : MM  (colon is drawn separately)
    // Base layout centered on 64 px; shifted at draw-time when leading hour digit is blank
    static constexpr int DIGIT_X_BASE[4] = { 4, 16, 38, 50 }; // H1 H2 M1 M2

    // ---- Digit patterns (5x7, 1 = pellet) ----
    static constexpr uint8_t digitPatterns[10][DIGIT_GRID_H] = {
        // 0
        {0b01110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110},
        // 1
        {0b00100, 0b01100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110},
        // 2
        {0b01110, 0b10001, 0b00001, 0b00010, 0b00100, 0b01000, 0b11111},
        // 3
        {0b01110, 0b10001, 0b00001, 0b00110, 0b00001, 0b10001, 0b01110},
        // 4
        {0b00010, 0b00110, 0b01010, 0b10010, 0b11111, 0b00010, 0b00010},
        // 5
        {0b11111, 0b10000, 0b11110, 0b00001, 0b00001, 0b10001, 0b01110},
        // 6
        {0b00110, 0b01000, 0b10000, 0b10110, 0b10001, 0b10001, 0b01110},
        // 7
        {0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b01000, 0b01000},
        // 8
        {0b01110, 0b10001, 0b10001, 0b01110, 0b10001, 0b10001, 0b01110},
        // 9
        {0b01110, 0b10001, 0b10001, 0b01111, 0b00001, 0b00010, 0b01100}
    };

    // Path step for eating animation (col, row). Terminator = {255,255}
    struct PathStep { uint8_t col; uint8_t row; };

    // Pre-computed eating paths (same logic as original OLED version)
    static constexpr PathStep eatingPaths[10][40] = {
        // 0 - oval outline
        {{1,6},{2,6},{3,6},{4,5},{4,4},{4,3},{4,2},{4,1},{3,0},{2,0},{1,0},{0,1},{0,2},{0,3},{0,4},{0,5},{255,255}},
        // 1
        {{1,6},{2,6},{3,6},{2,5},{2,4},{2,3},{2,2},{1,1},{2,1},{2,0},{255,255}},
        // 2
        {{0,6},{1,6},{2,6},{3,6},{4,6},{1,5},{2,4},{3,3},{4,2},{4,1},{3,0},{2,0},{1,0},{0,1},{255,255}},
        // 3
        {{1,6},{2,6},{3,6},{4,5},{4,4},{3,3},{2,3},{4,2},{4,1},{3,0},{2,0},{1,0},{0,1},{0,5},{255,255}},
        // 4
        {{3,6},{3,5},{3,4},{3,3},{3,2},{3,1},{3,0},{2,1},{1,2},{0,3},{0,4},{1,4},{2,4},{4,4},{255,255}},
        // 5
        {{0,5},{1,6},{2,6},{3,6},{4,5},{4,4},{4,3},{3,2},{2,2},{1,2},{0,2},{0,1},{0,0},{1,0},{2,0},{3,0},{4,0},{255,255}},
        // 6
        {{1,6},{2,6},{3,6},{4,5},{4,4},{3,3},{2,3},{0,3},{0,4},{0,5},{0,2},{1,1},{2,0},{3,0},{255,255}},
        // 7
        {{0,0},{1,0},{2,0},{3,0},{4,0},{4,1},{3,2},{2,3},{1,4},{1,5},{1,6},{255,255}},
        // 8
        {{1,6},{2,6},{3,6},{4,5},{4,4},{3,3},{2,3},{1,3},{0,4},{0,5},{0,2},{0,1},{1,0},{2,0},{3,0},{4,1},{4,2},{255,255}},
        // 9
        {{1,6},{2,6},{3,5},{4,4},{4,3},{3,3},{2,3},{1,3},{0,2},{0,1},{1,0},{2,0},{3,0},{4,1},{4,2},{255,255}}
    };

    // ---- State machine ----
    enum PacmanState : uint8_t {
        PACMAN_PATROL,
        PACMAN_TARGETING,
        PACMAN_EATING,
        PACMAN_RETURNING
    };

    PacmanState   _state            = PACMAN_PATROL;
    float         _pacX             = MATRIX_WIDTH / 2.0f;
    float         _pacY             = PATROL_Y;
    int8_t        _direction        = 1;          // 1=right, -1=left, 2=down, -2=up, ±3/±4 diagonals
    uint8_t       _mouthFrame       = 0;
    unsigned long _lastMouthToggle  = 0;
    unsigned long _lastUpdate       = 0;

    // Displayed time (can lag real time during animation)
    int  _dispHour   = 0;
    int  _dispMin    = 0;
    bool _timeOverride = false;
    unsigned long _overrideStart = 0;

    // Digits currently shown (0-9)
    int  _digits[4]  = {0,0,0,0};

    // 12 hour mode: an empty first hour digit (no leading zero)
    static constexpr int BLANK_DIGIT = 10;

    // Digit that was empty, and has to be filled in once Pac-Man is done (-1 = none)
    int8_t _blankFill[4] = { -1, -1, -1, -1 };

    static bool Is24Hour()
    {
        return g_ptrSystem->GetDeviceConfig().Use24HourClock();
    }

    // Hour (0-23) -> the two hour digits that are shown
    static void HourDigits(int hour, int& tens, int& ones)
    {
        if (!Is24Hour())
        {
            hour %= 12;
            if (hour == 0)
                hour = 12;                  // 00:xx = 12 AM, 12:xx = 12 PM
        }
        tens = (!Is24Hour() && hour < 10) ? BLANK_DIGIT : hour / 10;
        ones = hour % 10;
    }

    // Center the visible HH:MM / H:MM block on MATRIX_WIDTH (AM/PM stays put)
    int DigitX(int i) const
    {
        // Digit is 5 pellet columns at PELLET_SPACING
        constexpr int digitW = DIGIT_GRID_W * PELLET_SPACING; // 10
        const bool blank = (_digits[0] == BLANK_DIGIT);
        const int left  = blank ? DIGIT_X_BASE[1] : DIGIT_X_BASE[0];
        const int right = DIGIT_X_BASE[3] + digitW;
        const int wantLeft = (MATRIX_WIDTH - (right - left)) / 2;
        const int off = wantLeft - left;
        return DIGIT_X_BASE[i] + off;
    }

    // Which pellets of each digit have been eaten (bitmask, 5 bytes = 40 bits > 35)
    uint8_t _eaten[4][5] = {};

    // Target queue for the current minute change
    uint8_t _targetQueue[4]     = {};
    uint8_t _targetNewValues[4] = {};
    uint8_t _targetQueueLen     = 0;
    uint8_t _targetQueueIdx     = 0;

    // Eating state
    uint8_t _eatingDigitIdx     = 255;
    uint8_t _eatingDigitVal     = 0;
    uint8_t _pathStep           = 0;
    bool    _digitBeingEaten[4] = {false,false,false,false};

    // Pending digit update (applied when Pac-Man returns to patrol)
    uint8_t _pendingIdx  = 255;
    uint8_t _pendingVal  = 0;

    // Patrol pellets
    static constexpr int MAX_PELLETS = 12;
    struct PatrolPellet { int x; bool active; };
    PatrolPellet _pellets[MAX_PELLETS];
    int          _numPellets = 8;

    // Animation trigger
    int  _lastMinute          = -1;
    bool _animationTriggered  = false;

    // Speeds (pixels per update)
    static constexpr float PATROL_SPEED  = 0.55f;
    static constexpr float EATING_SPEED  = 0.75f;
    static constexpr int   MOUTH_MS      = 140;
    static constexpr int   ANIM_MS       = 25;   // update on every frame (30 fps)

    // ---- Helpers ----

    static bool IsPellet(uint8_t patternRow, uint8_t col)
    {
        return (patternRow >> (DIGIT_GRID_W - 1 - col)) & 1;
    }

    void ClearEaten(uint8_t digitIdx)
    {
        memset(_eaten[digitIdx], 0, 5);
    }

    void MarkEaten(uint8_t digitIdx, uint8_t row, uint8_t col)
    {
        uint8_t idx = row * DIGIT_GRID_W + col;
        _eaten[digitIdx][idx / 8] |= (1 << (idx % 8));
    }

    bool IsEaten(uint8_t digitIdx, uint8_t row, uint8_t col) const
    {
        uint8_t idx = row * DIGIT_GRID_W + col;
        return (_eaten[digitIdx][idx / 8] & (1 << (idx % 8))) != 0;
    }

    void GeneratePellets()
    {
        _numPellets = 8;
        int spacing = (MATRIX_WIDTH - 16) / (_numPellets + 1);
        for (int i = 0; i < _numPellets; i++)
        {
            _pellets[i].x = 8 + spacing * (i + 1);
            _pellets[i].active = true;
        }
    }

    void UpdatePellets()
    {
        for (int i = 0; i < _numPellets; i++)
        {
            if (_pellets[i].active && abs((int)_pacX - _pellets[i].x) < 4)
                _pellets[i].active = false;
        }

        bool allEaten = true;
        for (int i = 0; i < _numPellets; i++)
            if (_pellets[i].active) { allEaten = false; break; }

        if (allEaten)
            GeneratePellets();
    }

    void SyncDisplayedTime(const tm& t)
    {
        _dispHour = t.tm_hour;
        _dispMin  = t.tm_min;

        HourDigits(_dispHour, _digits[0], _digits[1]);
        _digits[2] = _dispMin  / 10;
        _digits[3] = _dispMin  % 10;
    }

    void CalculateTargetDigits(int oldHour, int oldMin, int newHour, int newMin)
    {
        int oldD[4] = { 0, 0, oldMin/10, oldMin%10 };
        int newD[4] = { 0, 0, newMin/10, newMin%10 };
        HourDigits(oldHour, oldD[0], oldD[1]);
        HourDigits(newHour, newD[0], newD[1]);

        memset(_blankFill, -1, sizeof(_blankFill));
        _targetQueueLen = 0;
        for (int i = 0; i < 4; i++)
        {
            if (oldD[i] == BLANK_DIGIT && newD[i] != BLANK_DIGIT)
            {
                // Nothing to eat on an empty digit: fill it in at the end
                _blankFill[i] = newD[i];
            }
            else if (oldD[i] != newD[i])
            {
                _targetQueue[_targetQueueLen]     = i;
                _targetNewValues[_targetQueueLen] = newD[i];
                _targetQueueLen++;
            }
        }
        _targetQueueIdx = 0;
    }

    // How many seconds before the minute changes Pac-Man has to set off.
    // Eating takes about 3.5 seconds per digit that has to change.
    int TriggerSecond(const tm& t) const
    {
        const int nextMin  = (t.tm_min + 1) % 60;
        const int nextHour = (nextMin == 0) ? (t.tm_hour + 1) % 24 : t.tm_hour;

        int oldD[4] = { 0, 0, _dispMin / 10, _dispMin % 10 };
        int newD[4] = { 0, 0, nextMin / 10,  nextMin % 10 };
        HourDigits(_dispHour, oldD[0], oldD[1]);
        HourDigits(nextHour,  newD[0], newD[1]);

        int count = 0;
        for (int i = 0; i < 4; i++)
            if (oldD[i] != newD[i] && oldD[i] != BLANK_DIGIT)
                count++;

        const int lead = 2 + (7 * count) / 2;       // 5, 9, 12 or 16 seconds
        return 60 - lead;
    }

    void StartEatingDigit(uint8_t digitIdx, uint8_t digitVal)
    {
        _state = PACMAN_EATING;
        _eatingDigitIdx = digitIdx;
        _eatingDigitVal = digitVal;
        ClearEaten(digitIdx);
        _pathStep = 0;
        _digitBeingEaten[digitIdx] = true;

        const PathStep& first = eatingPaths[digitVal][0];
        _pacX = DigitX(digitIdx) + first.col * PELLET_SPACING;
        _pacY = TIME_Y + first.row * PELLET_SPACING;

        // Initial direction from first → second step
        const PathStep& second = eatingPaths[digitVal][1];
        if (second.col != 255)
        {
            float dx = (float)(second.col - first.col);
            float dy = (float)(second.row - first.row);
            if (fabsf(dx) > fabsf(dy))
                _direction = (dx > 0) ? 1 : -1;
            else
                _direction = (dy > 0) ? 2 : -2;
        }
        else
            _direction = 1;

        MarkEaten(digitIdx, first.row, first.col);
    }

    void FinishEatingDigit()
    {
        _digitBeingEaten[_eatingDigitIdx] = false;
        _pendingIdx = _eatingDigitIdx;
        _pendingVal = _targetNewValues[_targetQueueIdx];
        _targetQueueIdx++;
        _state = PACMAN_RETURNING;
    }

    // ---- Drawing ----

    void DrawPellet(int x, int y, CRGB color)
    {
        if (PELLET_SIZE == 0)
            g()->setPixel(x, y, color);
        else
            g()->DrawSafeCircle(x, y, PELLET_SIZE, color);
    }

    void DrawDigit(int digitIdx, int digitVal, int baseX, int baseY)
    {
        if (digitVal < 0 || digitVal > 9) return;
        const uint8_t* pattern = digitPatterns[digitVal];
        bool maskActive = _digitBeingEaten[digitIdx] || (_pendingIdx == digitIdx);

        for (uint8_t row = 0; row < DIGIT_GRID_H; row++)
        {
            for (uint8_t col = 0; col < DIGIT_GRID_W; col++)
            {
                if (!IsPellet(pattern[row], col)) continue;
                if (maskActive && IsEaten(digitIdx, row, col)) continue;

                int px = baseX + col * PELLET_SPACING;
                int py = baseY + row * PELLET_SPACING;
                DrawPellet(px, py, CRGB::White);
            }
        }
    }

    void DrawColon(bool visible)
    {
        if (!visible) return;
        int cx = (DigitX(1) + 4 * PELLET_SPACING + DigitX(2)) / 2;
        DrawPellet(cx, TIME_Y + 3, CRGB::White);
        DrawPellet(cx, TIME_Y + 9, CRGB::White);
    }

    // 12 hour mode: "AM" or "PM" in the bottom right corner
    void DrawAmPm(bool pm)
    {
        static constexpr uint8_t A[5] = { 2, 5, 7, 5, 5 };
        static constexpr uint8_t P[5] = { 7, 5, 7, 4, 4 };
        static constexpr uint8_t M[5] = { 5, 7, 7, 5, 5 };
        const uint8_t* letters[2] = { pm ? P : A, M };
        const CRGB color(0, 150, 255);

        for (int i = 0; i < 2; i++)
            for (int row = 0; row < 5; row++)
                for (int col = 0; col < 3; col++)
                    if (letters[i][row] & (4 >> col))
                        g()->setPixel(AMPM_X + i * 4 + col, AMPM_Y + row, color);
    }

    void DrawPatrolPellets()
    {
        for (int i = 0; i < _numPellets; i++)
        {
            if (_pellets[i].active)
                g()->setPixel(_pellets[i].x, PATROL_Y, CRGB(180, 180, 100));
        }
    }

    void DrawPacMan(int x, int y, int direction, int mouthFrame)
    {
        // Classic pixel-art Pac-Man (9x9 sprites, center = 4,4)
        // Designed to stay round on a low-res matrix.
        // mouthFrame 0..3 → 0=closed, 1=half, 2=open
        const int m = (mouthFrame <= 0) ? 0 : (mouthFrame == 1 ? 1 : 2);

        // RIGHT-facing body sprites (1 = yellow)
        static constexpr uint8_t spr[3][9][9] = {
            { // almost closed
                {0,0,0,1,1,1,0,0,0},
                {0,1,1,1,1,1,1,1,0},
                {0,1,1,1,1,1,1,1,1},
                {1,1,1,1,1,1,1,1,0},
                {1,1,1,1,1,1,1,0,0},
                {1,1,1,1,1,1,1,1,0},
                {0,1,1,1,1,1,1,1,1},
                {0,1,1,1,1,1,1,1,0},
                {0,0,0,1,1,1,0,0,0},
            },
            { // half open
                {0,0,0,1,1,1,0,0,0},
                {0,1,1,1,1,1,1,1,0},
                {0,1,1,1,1,1,1,1,0},
                {1,1,1,1,1,1,1,0,0},
                {1,1,1,1,1,1,0,0,0},
                {1,1,1,1,1,1,1,0,0},
                {0,1,1,1,1,1,1,1,0},
                {0,1,1,1,1,1,1,1,0},
                {0,0,0,1,1,1,0,0,0},
            },
            { // wide open
                {0,0,0,1,1,1,0,0,0},
                {0,1,1,1,1,1,1,0,0},
                {0,1,1,1,1,1,0,0,0},
                {1,1,1,1,1,0,0,0,0},
                {1,1,1,1,0,0,0,0,0},
                {1,1,1,1,1,0,0,0,0},
                {0,1,1,1,1,1,0,0,0},
                {0,1,1,1,1,1,1,0,0},
                {0,0,0,1,1,1,0,0,0},
            },
        };

        // Normalize diagonal directions to nearest cardinal for cleaner sprites
        int dir = direction;
        if (dir == 3 || dir == -4) dir = 1;
        if (dir == 4 || dir == -3) dir = -1;

        auto mapPixel = [&](int sx, int sy, int &px, int &py)
        {
            int dx = sx - 4;
            int dy = sy - 4;
            if (dir == 1) {          // right
                px = x + dx; py = y + dy;
            } else if (dir == -1) {  // left
                px = x - dx; py = y + dy;
            } else if (dir == 2) {   // down
                px = x - dy; py = y + dx;
            } else if (dir == -2) {  // up
                px = x + dy; py = y - dx;
            } else {
                px = x + dx; py = y + dy;
            }
        };

        // Draw body
        const uint16_t yellow16 = g()->to16bit(CRGB::Yellow);
        for (int sy = 0; sy < 9; sy++)
        {
            for (int sx = 0; sx < 9; sx++)
            {
                if (!spr[m][sy][sx]) continue;
                int px, py;
                mapPixel(sx, sy, px, py);
                g()->setPixel(px, py, yellow16);
            }
        }

        // Eye – always upper-back relative to facing direction
        // In the right-facing sprite the eye sits at (col=2, row=2)
        int px, py;
        mapPixel(2, 2, px, py);
        g()->setPixel(px, py, g()->to16bit(CRGB::Black));
    }

    // ---- Animation updates ----

    void UpdatePatrol()
    {
        _pacX += PATROL_SPEED * _direction;

        constexpr int LEFT  = 4;
        // In 12h mode Pac-Man turns around before the AM/PM letters
        const bool use24h   = Is24Hour();
        const int  RIGHT    = use24h ? MATRIX_WIDTH - 5 : AMPM_X - PACMAN_RADIUS - 2;
        if (_pacX <= LEFT)  { _pacX = LEFT;  _direction = 1; }
        if (_pacX >= RIGHT)
        {
            // No snapping in 12h mode: when he comes back from the last digit he
            // may be further right, so just let him walk back
            if (use24h)
                _pacX = RIGHT;
            _direction = -1;
        }

        UpdatePellets();
    }

    void UpdateTargeting()
    {
        uint8_t tIdx = _targetQueue[_targetQueueIdx];
        uint8_t curVal = _digits[tIdx];
        const PathStep& first = eatingPaths[curVal][0];

        float targetX = DigitX(tIdx) + first.col * PELLET_SPACING;
        float targetY = TIME_Y + first.row * PELLET_SPACING;
        float speed   = EATING_SPEED;

        float dx = targetX - _pacX;
        float dy = targetY - _pacY;

        // L-shaped: horizontal first, then vertical
        if (fabsf(dx) > speed)
        {
            _pacX += (dx > 0) ? speed : -speed;
            _direction = (dx > 0) ? 1 : -1;
        }
        else if (fabsf(dy) > speed)
        {
            _pacX = targetX;
            _pacY += (dy > 0) ? speed : -speed;
            _direction = (dy > 0) ? 2 : -2;
        }
        else
        {
            _pacX = targetX;
            _pacY = targetY;
            StartEatingDigit(tIdx, curVal);
        }

        UpdatePellets();
    }

    void UpdateEating()
    {
        const PathStep* path = eatingPaths[_eatingDigitVal];
        const PathStep& step = path[_pathStep];

        if (step.col == 255)
        {
            FinishEatingDigit();
            return;
        }

        float targetX = DigitX(_eatingDigitIdx) + step.col * PELLET_SPACING;
        float targetY = TIME_Y + step.row * PELLET_SPACING;
        float speed   = EATING_SPEED;

        float dx = targetX - _pacX;
        float dy = targetY - _pacY;
        float dist = sqrtf(dx*dx + dy*dy);

        // Direction for mouth
        if (dist > 0.1f)
        {
            float adx = fabsf(dx), ady = fabsf(dy);
            float ratio = (adx > ady) ? (ady / adx) : (adx / ady);
            if (ratio > 0.6f)
            {
                if (dx > 0 && dy > 0)      _direction = 3;
                else if (dx < 0 && dy > 0) _direction = 4;
                else if (dx < 0 && dy < 0) _direction = -3;
                else                       _direction = -4;
            }
            else if (adx > ady)
                _direction = (dx > 0) ? 1 : -1;
            else
                _direction = (dy > 0) ? 2 : -2;
        }

        if (dist <= speed)
        {
            _pacX = targetX;
            _pacY = targetY;
            _pathStep++;

            // Eat the pellet at this step
            if (path[_pathStep].col != 255)
                MarkEaten(_eatingDigitIdx, step.row, step.col);
            else
            {
                MarkEaten(_eatingDigitIdx, step.row, step.col);
                FinishEatingDigit();
                return;
            }
        }
        else
        {
            _pacX += (dx / dist) * speed;
            _pacY += (dy / dist) * speed;
        }

        // Proximity eating – any nearby pellet of the current digit
        constexpr float EAT_RADIUS = 3.5f;
        const uint8_t* pattern = digitPatterns[_eatingDigitVal];
        for (uint8_t row = 0; row < DIGIT_GRID_H; row++)
        {
            for (uint8_t col = 0; col < DIGIT_GRID_W; col++)
            {
                if (!IsPellet(pattern[row], col)) continue;
                float px = DigitX(_eatingDigitIdx) + col * PELLET_SPACING;
                float py = TIME_Y + row * PELLET_SPACING;
                float ddx = px - _pacX;
                float ddy = py - _pacY;
                if (sqrtf(ddx*ddx + ddy*ddy) <= EAT_RADIUS)
                    MarkEaten(_eatingDigitIdx, row, col);
            }
        }

        UpdatePellets();
    }

    void UpdateReturning()
    {
        float speed = EATING_SPEED;
        float dy = PATROL_Y - _pacY;

        if (fabsf(dy) <= speed * 1.5f)
        {
            _pacY = PATROL_Y;

            // Apply pending digit change
            if (_pendingIdx != 255)
            {
                ClearEaten(_pendingIdx);
                _digits[_pendingIdx] = _pendingVal;
                _pendingIdx = 255;
            }

            // All digits done: fill in digits that were empty before
            if (_targetQueueIdx >= _targetQueueLen)
            {
                for (int i = 0; i < 4; i++)
                    if (_blankFill[i] >= 0)
                    {
                        _digits[i] = _blankFill[i];
                        _blankFill[i] = -1;
                    }
            }

            if (_targetQueueIdx < _targetQueueLen)
            {
                _state = PACMAN_TARGETING;
                uint8_t nextIdx = _targetQueue[_targetQueueIdx];
                const PathStep& ns = eatingPaths[_digits[nextIdx]][0];
                float nx = DigitX(nextIdx) + ns.col * PELLET_SPACING;
                _direction = (nx > _pacX) ? 1 : -1;
            }
            else
            {
                // Done eating. Keep showing the new digits (_timeOverride stays on)
                // until the real clock has caught up, see UpdateAnimation()
                _state = PACMAN_PATROL;
                _direction = (random8() & 1) ? 1 : -1;
            }
        }
        else
        {
            _pacY += (dy > 0) ? speed : -speed;
            _direction = 2;
        }

        UpdatePellets();
    }

    void UpdateAnimation(const tm& t)
    {
        unsigned long now = millis();

        if (now - _lastUpdate < ANIM_MS)
            return;
        _lastUpdate = now;

        // Mouth waka-waka
        if (now - _lastMouthToggle >= MOUTH_MS)
        {
            _mouthFrame = (_mouthFrame + 1) % 4;
            _lastMouthToggle = now;
        }

        int seconds = t.tm_sec;
        int minute  = t.tm_min;

        // New minute → reset trigger
        if (minute != _lastMinute)
        {
            _lastMinute = minute;
            _animationTriggered = false;
        }

        // Trigger a few seconds before the minute changes (earlier when more digits change)
        if (seconds >= TriggerSecond(t) && !_animationTriggered && _state == PACMAN_PATROL)
        {
            _animationTriggered = true;
            _timeOverride = true;
            _overrideStart = now;

            // Compute what the next minute will look like
            int nextMin  = (t.tm_min + 1) % 60;
            int nextHour = t.tm_hour;
            if (nextMin == 0)
                nextHour = (nextHour + 1) % 24;

            CalculateTargetDigits(_dispHour, _dispMin, nextHour, nextMin);

            if (_targetQueueLen > 0)
            {
                _state = PACMAN_TARGETING;
                uint8_t firstIdx = _targetQueue[0];
                const PathStep& fs = eatingPaths[_digits[firstIdx]][0];
                float fx = DigitX(firstIdx) + fs.col * PELLET_SPACING;
                _direction = (fx > _pacX) ? 1 : -1;
            }
            else
            {
                // Only colon would change – cancel
                memset(_blankFill, -1, sizeof(_blankFill));
                _animationTriggered = false;
                _timeOverride = false;
            }
        }

        // Animation finished: hand back to the real time once it shows the same digits
        if (_timeOverride && _state == PACMAN_PATROL && _targetQueueIdx >= _targetQueueLen)
        {
            int hTens, hOnes;
            HourDigits(t.tm_hour, hTens, hOnes);
            if (hTens == _digits[0] && hOnes == _digits[1] &&
                t.tm_min / 10 == _digits[2] && t.tm_min % 10 == _digits[3])
            {
                _timeOverride = false;
                SyncDisplayedTime(t);
            }
        }

        // Safety: if override lasts too long, force sync
        if (_timeOverride && (now - _overrideStart > 20000))
        {
            _timeOverride = false;
            _state = PACMAN_PATROL;
            memset(_blankFill, -1, sizeof(_blankFill));
            SyncDisplayedTime(t);
        }

        switch (_state)
        {
            case PACMAN_PATROL:    UpdatePatrol();    break;
            case PACMAN_TARGETING: UpdateTargeting(); break;
            case PACMAN_EATING:    UpdateEating();    break;
            case PACMAN_RETURNING: UpdateReturning(); break;
        }
    }

public:
    PatternPacmanClock()
        : EffectWithId<PatternPacmanClock>("Pac-Man Clock") {}

    PatternPacmanClock(const JsonObjectConst& jsonObject)
        : EffectWithId<PatternPacmanClock>(jsonObject) {}

    bool ShouldShowTitle() const { return false; }

    size_t DesiredFramesPerSecond() const override { return 30; }

    bool RequiresDoubleBuffering() const override { return false; }

    void Start() override
    {
        const time_t raw = time(nullptr);
        struct tm t = {};
        localtime_r(&raw, &t);

        SyncDisplayedTime(t);
        GeneratePellets();
        _pacX = MATRIX_WIDTH / 2.0f;
        _pacY = PATROL_Y;
        _direction = 1;
        _state = PACMAN_PATROL;
        _mouthFrame = 0;
        _animationTriggered = false;
        _timeOverride = false;
        _pendingIdx = 255;
        memset(_blankFill, -1, sizeof(_blankFill));
        memset(_eaten, 0, sizeof(_eaten));
        memset(_digitBeingEaten, 0, sizeof(_digitBeingEaten));
    }

    void Draw() override
    {
        g()->Clear();

        const time_t raw = time(nullptr);
        struct tm t = {};
        localtime_r(&raw, &t);

        // Keep displayed time in sync when not animating
        if (!_timeOverride)
            SyncDisplayedTime(t);

        UpdateAnimation(t);

        // Draw digits
        for (int i = 0; i < 4; i++)
            DrawDigit(i, _digits[i], DigitX(i), TIME_Y);

        // Blinking colon
        bool colonOn = (millis() % 1000) < 500;
        DrawColon(colonOn);

        if (!Is24Hour())
            DrawAmPm(_dispHour >= 12);

        // Patrol pellets
        DrawPatrolPellets();

        // Pac-Man himself
        DrawPacMan((int)_pacX, (int)_pacY, _direction, _mouthFrame);
    }
};
