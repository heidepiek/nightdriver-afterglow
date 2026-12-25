#pragma once

//+--------------------------------------------------------------------------
//
// File:        PatternBombermanClock.h
//
// NightDriverStrip / Afterglow / Mesmerizer
//
// Description:
//
//   Bomberman clock for HUB75 64x32 and 64x64.
//   A small hero navigates corridors between brick digits, plants bombs
//   that blast outdated digits, then rebuilds the new time brick-by-brick.
//
//   Adapted from the AnimatedPixelClock / Clockwise Bomberman face
//   (128x64 TFT/OLED) down to matrix resolution with 12/24h + AM/PM.
//
//---------------------------------------------------------------------------

#include "effectmanager.h"
#include <cstring>
#include <ctime>
#include <cmath>

class PatternBombermanClock : public EffectWithId<PatternBombermanClock>
{
private:
    // ---- Layout (works for MATRIX_WIDTH=64, HEIGHT=32 or 64) ----
    static constexpr int Y_OFFSET = (MATRIX_HEIGHT > 32) ? (MATRIX_HEIGHT - 32) / 2 : 0;

    // 5x7 glyphs, 1 px per cell (+ optional 1 px gap between cells on 64x64)
    static constexpr int CELL = (MATRIX_HEIGHT >= 64) ? 2 : 1;
    static constexpr int DIGIT_W = 5 * CELL;
    static constexpr int DIGIT_H = 7 * CELL;
    static constexpr int DIGIT_Y = 10 + Y_OFFSET;

    // Digit X positions — centered HH:MM block; shifted at runtime for blank lead
    static constexpr int DIGIT_X_BASE[4] = { 6, 18, 36, 48 };

    // Corridor graph: 5 columns x 4 rows = 20 nodes
    // Columns sit in the gutters beside/between digits; rows above, mid, mid, below
    static constexpr int LANE_X[5] = { 2, 14, 30, 42, 56 };
    static constexpr int LANE_Y[4] = {
        4  + Y_OFFSET,
        12 + Y_OFFSET,
        20 + Y_OFFSET,
        28 + Y_OFFSET
    };

    static constexpr int REACH = 20;          // max flame length in pixels
    static constexpr int BLANK_DIGIT = -1;

    static constexpr uint8_t GLYPH[10][7] = {
        {14,17,17,17,17,17,14},
        {4,12,4,4,4,4,14},
        {14,17,1,2,4,8,31},
        {14,17,1,6,1,17,14},
        {2,6,10,18,31,2,2},
        {31,16,30,1,1,17,14},
        {14,16,30,17,17,17,14},
        {31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14},
        {14,17,17,15,1,1,14}
    };

    static constexpr int DX[4] = { 1, 0, -1, 0 };
    static constexpr int DY[4] = { 0, 1, 0, -1 };

    enum Phase : uint8_t { PATROL, APPROACH, FUSE, BLAST, BUILD, COLLECT };

    Phase    _phase        = PATROL;
    uint32_t _lastFrame    = 0;
    uint32_t _phaseStart   = 0;
    uint32_t _fuseDuration = 1400;
    uint32_t _patrolHoldUntil = 0;

    float    _heroX = 0, _heroY = 0;
    int      _heroNode = 15;
    int      _bombNode = 0;
    int      _activeDigit = -1;
    int      _shown[4]  = {0,0,0,0};
    int      _target[4] = {0,0,0,0};
    int      _facing    = 0;          // 0=R 1=D 2=L 3=U

    int      _route[20];
    int      _routeCount = 0;
    int      _routeIndex = 0;

    int      _crates[2]  = {-1,-1};
    int      _bonusNode  = -1;

    int      _flameLength[4] = {};
    int      _flameDigit[4]  = {};
    int      _flameCrate[4]  = {};

    bool     _initialized = false;
    int      _lastMinute  = -1;

    // ---- Time helpers ----

    static bool Is24Hour()
    {
        return g_ptrSystem->GetDeviceConfig().Use24HourClock();
    }

    static void HourDigits(int hour24, int & tens, int & ones)
    {
        int hour = hour24;
        if (!Is24Hour())
        {
            hour %= 12;
            if (hour == 0) hour = 12;
        }
        tens = (!Is24Hour() && hour < 10) ? BLANK_DIGIT : hour / 10;
        ones = hour % 10;
    }

    // Runtime digit X with centering for blank leading zero
    int DigitX(int i) const
    {
        const int refLead = (_phase == BUILD && _activeDigit == 0) ? _target[0] : _shown[0];
        const bool leadBlank = (refLead == BLANK_DIGIT);
        const int left  = leadBlank ? DIGIT_X_BASE[1] : DIGIT_X_BASE[0];
        const int right = DIGIT_X_BASE[3] + DIGIT_W;
        const int wantLeft = (MATRIX_WIDTH - (right - left)) / 2;
        const int off = wantLeft - left;
        return DIGIT_X_BASE[i] + off;
    }

    // ---- Graph helpers ----

    static int Nx(int n) { return LANE_X[n % 5]; }
    static int Ny(int n) { return LANE_Y[n / 5]; }

    bool Occupied(int n) const
    {
        return _crates[0] == n || _crates[1] == n;
    }

    static bool Neighbors(int a, int b)
    {
        // Same column, adjacent rows
        if (a % 5 == b % 5 && abs(a / 5 - b / 5) == 1) return true;
        // Same row on the outer horizontal corridors only
        if (a / 5 == b / 5 && (a / 5 == 0 || a / 5 == 3) && abs(a % 5 - b % 5) == 1)
            return true;
        return false;
    }

    bool FindRoute(int from, int to, int * out, int & count) const
    {
        int queue[20], parent[20], head = 0, tail = 0;
        for (int i = 0; i < 20; ++i) parent[i] = -1;
        parent[from] = from;
        queue[tail++] = from;
        while (head < tail && parent[to] < 0)
        {
            int n = queue[head++];
            for (int j = 0; j < 20; ++j)
            {
                if (parent[j] < 0 && !Occupied(j) && Neighbors(n, j))
                {
                    parent[j] = n;
                    queue[tail++] = j;
                }
            }
        }
        count = 0;
        if (parent[to] < 0) return false;
        for (int n = to; n != from; n = parent[n])
            out[count++] = n;
        // reverse
        for (int i = 0; i < count / 2; ++i)
        {
            int t = out[i];
            out[i] = out[count - 1 - i];
            out[count - 1 - i] = t;
        }
        return true;
    }

    bool GoTo(int n)
    {
        _routeIndex = 0;
        return FindRoute(_heroNode, n, _route, _routeCount);
    }

    bool MoveHero(float dt, float speed)
    {
        float remaining = dt * speed;
        while (_routeIndex < _routeCount)
        {
            int next = _route[_routeIndex];
            float x = (float)Nx(next) - _heroX;
            float y = (float)Ny(next) - _heroY;
            float distance = fabsf(x) + fabsf(y);
            if (distance > 0.01f)
                _facing = fabsf(x) > 0.01f ? (x > 0 ? 0 : 2) : (y > 0 ? 1 : 3);
            if (distance <= remaining)
            {
                _heroX = (float)Nx(next);
                _heroY = (float)Ny(next);
                _heroNode = next;
                remaining -= distance;
                _routeIndex++;
            }
            else
            {
                if (fabsf(x) > 0.01f) _heroX += (x > 0 ? remaining : -remaining);
                else                  _heroY += (y > 0 ? remaining : -remaining);
                return false;
            }
        }
        return true;
    }

    // Which digit brick (if any) is at pixel (x,y)
    int DigitAt(int x, int y) const
    {
        if (y < DIGIT_Y || y >= DIGIT_Y + DIGIT_H) return -1;
        int r = (y - DIGIT_Y) / CELL;
        if (r < 0 || r >= 7) return -1;
        // skip inter-cell gap rows when CELL>1 is not used as gap — we pack solid
        for (int i = 0; i < 4; ++i)
        {
            if (_shown[i] == BLANK_DIGIT) continue;
            int local = x - DigitX(i);
            if (local < 0 || local >= DIGIT_W) continue;
            int c = local / CELL;
            if (c < 0 || c >= 5) continue;
            if (GLYPH[_shown[i]][r] & (16 >> c)) return i;
        }
        return -1;
    }

    void TraceFlames(int node, int * lengths, int * digits, int * boxes) const
    {
        for (int d = 0; d < 4; ++d)
        {
            lengths[d] = 0;
            digits[d]  = -1;
            boxes[d]   = -1;
            for (int s = 1; s <= REACH; ++s)
            {
                int x = Nx(node) + DX[d] * s;
                int y = Ny(node) + DY[d] * s;
                if (x < 1 || x >= MATRIX_WIDTH - 1 || y < 1 || y >= MATRIX_HEIGHT - 1)
                    break;
                lengths[d] = s;
                digits[d] = DigitAt(x, y);
                for (int c = 0; c < 2; ++c)
                {
                    if (_crates[c] >= 0 &&
                        abs(x - Nx(_crates[c])) <= 2 &&
                        abs(y - Ny(_crates[c])) <= 2)
                        boxes[d] = c;
                }
                if (digits[d] >= 0 || boxes[d] >= 0) break;
            }
        }
    }

    bool InFlames(int node, int origin, const int * lengths) const
    {
        int x = Nx(node) - Nx(origin);
        int y = Ny(node) - Ny(origin);
        for (int d = 0; d < 4; ++d)
        {
            int along  = x * DX[d] + y * DY[d];
            int across = x * DY[d] - y * DX[d];
            if (along >= -3 && along <= lengths[d] + 3 && abs(across) <= 3)
                return true;
        }
        return false;
    }

    int EscapeNode(int origin, const int * lengths) const
    {
        int best = -1, bestDistance = 10000;
        for (int n = 0; n < 20; ++n)
        {
            if (Occupied(n) || InFlames(n, origin, lengths)) continue;
            int path[20], count;
            if (!FindRoute(origin, n, path, count)) continue;
            int distance = 0, prev = origin;
            for (int j = 0; j < count; ++j)
            {
                distance += abs(Nx(path[j]) - Nx(prev)) + abs(Ny(path[j]) - Ny(prev));
                prev = path[j];
            }
            if (distance < bestDistance)
            {
                best = n;
                bestDistance = distance;
            }
        }
        return best;
    }

    void RespawnCrates()
    {
        for (int c = 0; c < 2; ++c)
        {
            if (_crates[c] >= 0) continue;
            int options[10], count = 0;
            for (int n = 5; n < 15; ++n)
                if (n != _heroNode && n != _bonusNode && !Occupied(n))
                    options[count++] = n;
            if (count)
                _crates[c] = options[random(count)];
        }
    }

    void ChooseJob(uint32_t now)
    {
        _activeDigit = -1;
        for (int i = 0; i < 4; ++i)
            if (_shown[i] != _target[i]) { _activeDigit = i; break; }

        RespawnCrates();

        int options[20], count = 0;
        bool patrol = (_activeDigit < 0 && random(4) == 0);

        for (int n = 0; n < 20; ++n)
        {
            if (Occupied(n) || n == _heroNode) continue;
            int path[20], steps;
            if (!FindRoute(_heroNode, n, path, steps)) continue;
            int lengths[4], digits[4], boxes[4];
            TraceFlames(n, lengths, digits, boxes);
            bool useful = patrol;
            for (int d = 0; d < 4; ++d)
                if (_activeDigit >= 0 ? digits[d] == _activeDigit : boxes[d] >= 0)
                    useful = true;
            if (useful && EscapeNode(n, lengths) >= 0)
                options[count++] = n;
        }

        if (!count)
        {
            int fallback[20], fbCount = 0;
            for (int n = 0; n < 20; ++n)
            {
                if (n == _heroNode || Occupied(n)) continue;
                if (GoTo(n)) fallback[fbCount++] = n;
            }
            _phase = PATROL;
            if (fbCount > 0)
            {
                _bombNode = fallback[random(fbCount)];
                GoTo(_bombNode);
                _patrolHoldUntil = 0;
            }
            else
            {
                _routeCount = _routeIndex = 0;
                _patrolHoldUntil = now + 500;
            }
            _phaseStart = now;
            return;
        }

        _bombNode = options[random(count)];
        GoTo(_bombNode);
        _patrolHoldUntil = 0;
        _phase = patrol ? PATROL : APPROACH;
        _phaseStart = now;
    }

    void PlantBomb(uint32_t now)
    {
        TraceFlames(_bombNode, _flameLength, _flameDigit, _flameCrate);
        int safe = EscapeNode(_bombNode, _flameLength);
        if (safe < 0 || !GoTo(safe))
        {
            ChooseJob(now);
            return;
        }
        int distance = 0, prev = _heroNode;
        for (int j = 0; j < _routeCount; ++j)
        {
            distance += abs(Nx(_route[j]) - Nx(prev)) + abs(Ny(_route[j]) - Ny(prev));
            prev = _route[j];
        }
        _fuseDuration = 1400;
        uint32_t escapeTime = (uint32_t)(distance * 1000 / 40 + 300);
        if (escapeTime > _fuseDuration) _fuseDuration = escapeTime;
        _phase = FUSE;
        _phaseStart = now;
    }

    // ---- Drawing ----

    void Brick(int x, int y, CRGB color)
    {
        if (CELL <= 1)
        {
            g()->setPixel(x, y, color);
        }
        else
        {
            for (int dy = 0; dy < CELL; ++dy)
                for (int dx = 0; dx < CELL; ++dx)
                    g()->setPixel(x + dx, y + dy, color);
            // small highlight
            g()->setPixel(x + CELL - 1, y + CELL - 1, color.nscale8(160));
        }
    }

    void DrawDigitBricks(int i, int value, CRGB color, uint32_t buildAge = UINT32_MAX)
    {
        if (value < 0 || value > 9) return;
        int bx = DigitX(i);
        for (int r = 0; r < 7; ++r)
            for (int c = 0; c < 5; ++c)
            {
                if (!(GLYPH[value][r] & (16 >> c))) continue;
                // BUILD phase: bricks appear row-by-row
                if (buildAge < (uint32_t)((6 - r) * 90 + c * 16)) continue;
                Brick(bx + c * CELL, DIGIT_Y + r * CELL, color);
            }
    }

    void DrawHero(uint32_t now)
    {
        int x = (int)_heroX;
        int y = (int)_heroY;
        bool moving = _routeIndex < _routeCount;
        int step = moving ? (now / 100) % 2 : 0;

        // body
        CRGB pink(255, 0, 255);
        CRGB skin(255, 220, 180);
        CRGB blue(40, 80, 220);
        CRGB white(255, 255, 255);

        // helmet bobble
        g()->setPixel(x, y - 3, pink);
        // head
        g()->setPixel(x - 1, y - 2, white);
        g()->setPixel(x,     y - 2, white);
        g()->setPixel(x + 1, y - 2, white);
        g()->setPixel(x - 1, y - 1, skin);
        g()->setPixel(x,     y - 1, skin);
        g()->setPixel(x + 1, y - 1, skin);
        // eyes
        if (_facing == 0)      g()->setPixel(x + 1, y - 1, CRGB::Black);
        else if (_facing == 2) g()->setPixel(x - 1, y - 1, CRGB::Black);
        else
        {
            g()->setPixel(x - 1, y - 1, CRGB::Black);
            g()->setPixel(x + 1, y - 1, CRGB::Black);
        }
        // torso
        g()->setPixel(x - 1, y, blue);
        g()->setPixel(x,     y, blue);
        g()->setPixel(x + 1, y, blue);
        // legs
        g()->setPixel(x - 1, y + 1 + step, pink);
        g()->setPixel(x + 1, y + 2 - step, pink);
    }

    void DrawAmPm(int x, int y, bool isPm)
    {
        // Tiny 3x5 A/P and M
        static constexpr uint8_t A[5] = { 0b010, 0b101, 0b111, 0b101, 0b101 };
        static constexpr uint8_t P[5] = { 0b110, 0b101, 0b110, 0b100, 0b100 };
        static constexpr uint8_t M[5] = { 0b101, 0b111, 0b101, 0b101, 0b101 };
        const uint8_t * letter = isPm ? P : A;
        CRGB col(200, 200, 200);
        for (int r = 0; r < 5; ++r)
            for (int c = 0; c < 3; ++c)
            {
                if (letter[r] & (0b100 >> c)) g()->setPixel(x + c, y + r, col);
                if (M[r] & (0b100 >> c))      g()->setPixel(x + 4 + c, y + r, col);
            }
    }

public:
    PatternBombermanClock()
        : EffectWithId<PatternBombermanClock>("Bomberman Clock")
    {
    }

    PatternBombermanClock(const JsonObjectConst& jsonObject)
        : EffectWithId<PatternBombermanClock>(jsonObject)
    {
    }

    size_t DesiredFramesPerSecond() const override { return 30; }
    bool RequiresDoubleBuffering() const override { return false; }

    void Start() override
    {
        _initialized = false;
        _lastMinute  = -1;
        _patrolHoldUntil = 0;
    }

    void Draw() override
    {
        g()->Clear();

        time_t raw = time(nullptr);
        struct tm t{};
        localtime_r(&raw, &t);

        int tens, ones;
        HourDigits(t.tm_hour, tens, ones);
        _target[0] = tens;
        _target[1] = ones;
        _target[2] = t.tm_min / 10;
        _target[3] = t.tm_min % 10;

        uint32_t now = millis();

        if (!_initialized)
        {
            for (int i = 0; i < 4; ++i) _shown[i] = _target[i];
            _heroNode = 15;
            _heroX = (float)Nx(_heroNode);
            _heroY = (float)Ny(_heroNode);
            _facing = 0;
            _crates[0] = 6;
            _crates[1] = 13;
            _bonusNode = -1;
            _initialized = true;
            _lastFrame = now;
            ChooseJob(now);
            _lastMinute = t.tm_min;
        }

        // Kick a rebuild when the displayed minute no longer matches
        if (t.tm_min != _lastMinute)
        {
            _lastMinute = t.tm_min;
            // targets already updated above; if all shown match, force re-evaluate
            bool pending = false;
            for (int i = 0; i < 4; ++i)
                if (_shown[i] != _target[i]) pending = true;
            if (pending && (_phase == PATROL || _phase == COLLECT))
                ChooseJob(now);
        }

        float dt = fminf((now - _lastFrame) / 1000.0f, 0.05f);
        _lastFrame = now;
        uint32_t age = now - _phaseStart;

        if (_phase == PATROL || _phase == APPROACH)
        {
            if (_phase == PATROL && _routeCount == 0 && now < _patrolHoldUntil)
            {
                // Hold briefly instead of re-running BFS every single frame
            }
            else if (MoveHero(dt, 28.0f))
            {
                bool pending = false;
                for (int i = 0; i < 4; ++i)
                    if (_shown[i] != _target[i]) pending = true;
                if (_phase == PATROL || (_activeDigit < 0 && pending))
                    ChooseJob(now);
                else
                    PlantBomb(now);
            }
        }
        else if (_phase == FUSE)
        {
            bool safe = MoveHero(dt, 44.0f);
            if ((age >= _fuseDuration && safe) || age >= _fuseDuration + 2000)
            {
                _phase = BLAST;
                _phaseStart = now;
                for (int d = 0; d < 4; ++d)
                {
                    if (_flameCrate[d] >= 0)
                    {
                        int c = _flameCrate[d];
                        if (_crates[c] >= 0)
                        {
                            _bonusNode = _crates[c];
                            _crates[c] = -1;
                        }
                    }
                }
            }
        }
        else if (_phase == BLAST && age >= 600)
        {
            if (_activeDigit >= 0)
            {
                _phase = BUILD;
                _phaseStart = now;
            }
            else if (_bonusNode >= 0 && GoTo(_bonusNode))
            {
                _phase = COLLECT;
                _phaseStart = now;
            }
            else
            {
                ChooseJob(now);
            }
        }
        else if (_phase == BUILD && age >= 800)
        {
            _shown[_activeDigit] = _target[_activeDigit];
            ChooseJob(now);
        }
        else if (_phase == COLLECT && MoveHero(dt, 32.0f))
        {
            _bonusNode = -1;
            ChooseJob(now);
        }

        age = now - _phaseStart;

        // ---- Background corridors (faint paving) ----
        CRGB pave(16, 16, 24);
        for (int i = 0; i < 5; ++i)
            for (int y = LANE_Y[0]; y <= LANE_Y[3]; y += 4)
                g()->setPixel(LANE_X[i], y, pave);
        for (int x = 2; x < MATRIX_WIDTH - 2; x += 6)
        {
            g()->setPixel(x, LANE_Y[0], pave);
            g()->setPixel(x, LANE_Y[3], pave);
        }

        // ---- Digits ----
        CRGB brickCol(180, 60, 40);
        for (int i = 0; i < 4; ++i)
        {
            bool changing = (i == _activeDigit);
            if (changing && _phase == BLAST)
            {
                // explode outward
                float s = age / 600.0f;
                int val = _shown[i];
                if (val < 0) continue;
                for (int r = 0; r < 7; ++r)
                    for (int c = 0; c < 5; ++c)
                    {
                        if (!(GLYPH[val][r] & (16 >> c))) continue;
                        int x = DigitX(i) + c * CELL + (int)((c - 2) * s * 8);
                        int y = DIGIT_Y + r * CELL + (int)(-10 * s + 20 * s * s + (r - 3) * s * 3);
                        if (age < 450 && x >= 0 && x < MATRIX_WIDTH && y >= 0 && y < MATRIX_HEIGHT)
                            Brick(x, y, brickCol);
                    }
                continue;
            }
            int value = (changing && _phase == BUILD) ? _target[i] : _shown[i];
            uint32_t buildAge = (changing && _phase == BUILD) ? age : UINT32_MAX;
            DrawDigitBricks(i, value, brickCol, buildAge);
        }

        // ---- Colon (two floor lights in the central passage) ----
        if ((now / 500) & 1)
        {
            int cx = (DigitX(1) + DIGIT_W + DigitX(2)) / 2;
            g()->setPixel(cx, DIGIT_Y + 2 * CELL, brickCol);
            g()->setPixel(cx, DIGIT_Y + 4 * CELL, brickCol);
            if (CELL > 1)
            {
                g()->setPixel(cx + 1, DIGIT_Y + 2 * CELL, brickCol);
                g()->setPixel(cx + 1, DIGIT_Y + 4 * CELL, brickCol);
            }
        }

        // ---- Crates ----
        for (int c = 0; c < 2; ++c)
        {
            if (_crates[c] < 0) continue;
            int x = Nx(_crates[c]);
            int y = Ny(_crates[c]);
            CRGB wood(160, 100, 40);
            CRGB edge(220, 160, 80);
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    g()->setPixel(x + dx, y + dy, wood);
            g()->setPixel(x - 1, y - 1, edge);
            g()->setPixel(x + 1, y + 1, edge);
        }

        // ---- Bonus ----
        if (_bonusNode >= 0 && _phase != BLAST)
        {
            int x = Nx(_bonusNode), y = Ny(_bonusNode);
            CRGB glow = ((now / 180) & 1) ? CRGB::Yellow : CRGB::Cyan;
            g()->setPixel(x, y, CRGB(CRGB::White));
            g()->setPixel(x - 1, y, glow);
            g()->setPixel(x + 1, y, glow);
            g()->setPixel(x, y - 1, glow);
            g()->setPixel(x, y + 1, glow);
        }

        // ---- Bomb (fuse) ----
        if (_phase == FUSE)
        {
            int x = Nx(_bombNode), y = Ny(_bombNode);
            g()->setPixel(x, y, CRGB(80, 80, 80));
            g()->setPixel(x - 1, y, CRGB(60, 60, 60));
            g()->setPixel(x + 1, y, CRGB(60, 60, 60));
            g()->setPixel(x, y - 1, CRGB(60, 60, 60));
            // spark
            g()->setPixel(x + 1, y - 2, ((now / 70) & 1) ? CRGB(CRGB::Yellow) : CRGB(255, 120, 0));
        }

        // ---- Blast flames ----
        if (_phase == BLAST)
        {
            int x = Nx(_bombNode), y = Ny(_bombNode);
            for (int d = 0; d < 4; ++d)
            {
                int reach = _flameLength[d];
                if (age < 100) reach = reach * (int)age / 100;
                for (int s = 0; s <= reach; ++s)
                {
                    int px = x + DX[d] * s;
                    int py = y + DY[d] * s;
                    if (px < 0 || px >= MATRIX_WIDTH || py < 0 || py >= MATRIX_HEIGHT) break;
                    CRGB fire = ((now / 70) & 1) ? CRGB(255, 120, 0) : CRGB(255, 200, 40);
                    g()->setPixel(px, py, fire);
                    if (s == 0) g()->setPixel(px, py, CRGB(CRGB::Yellow));
                }
            }
        }

        DrawHero(now);

        // AM/PM bottom-right in 12h mode
        if (!Is24Hour())
            DrawAmPm(MATRIX_WIDTH - 9, MATRIX_HEIGHT - 6 - (MATRIX_HEIGHT > 32 ? 2 : 0),
                     t.tm_hour >= 12);
    }
};