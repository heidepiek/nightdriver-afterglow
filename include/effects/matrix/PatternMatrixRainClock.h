#pragma once

//+--------------------------------------------------------------------------
//
// File:        PatternMatrixRainClock.h
//
// NightDriverStrip / Afterglow / Mesmerizer
//
// Description:
//
//   Matrix-style digital rain clock for HUB75 64x32 and 64x64.
//
//   Columns of glyphs fall with a bright white-green head and a fading
//   green trail. Trail glyphs mutate. Near minute change, digits that will
//   change decode (bright random glyphs) then lock in, while columns over
//   those digits speed up.
//
//   12/24h via device config; AM/PM after the time in 12h mode.
//
//---------------------------------------------------------------------------

#include "effectmanager.h"
#include <cmath>
#include <cstring>
#include <ctime>

class PatternMatrixRainClock : public EffectWithId<PatternMatrixRainClock>
{
private:
    static constexpr int MAX_COLS = 64;
    static constexpr int MAX_ROWS = 64;
    static constexpr int GLYPH_W  = 3;
    static constexpr int GLYPH_H  = 5;
    static constexpr int GLYPH_COUNT = 32;

    static constexpr uint8_t GLYPHS[GLYPH_COUNT][GLYPH_H] = {
        {0b111, 0b101, 0b101, 0b101, 0b111},
        {0b010, 0b110, 0b010, 0b010, 0b111},
        {0b111, 0b001, 0b111, 0b100, 0b111},
        {0b111, 0b001, 0b111, 0b001, 0b111},
        {0b101, 0b101, 0b111, 0b001, 0b001},
        {0b111, 0b100, 0b111, 0b001, 0b111},
        {0b111, 0b100, 0b111, 0b101, 0b111},
        {0b111, 0b001, 0b010, 0b100, 0b100},
        {0b111, 0b101, 0b111, 0b101, 0b111},
        {0b111, 0b101, 0b111, 0b001, 0b111},
        {0b010, 0b101, 0b111, 0b101, 0b101},
        {0b110, 0b101, 0b110, 0b101, 0b110},
        {0b011, 0b100, 0b100, 0b100, 0b011},
        {0b110, 0b101, 0b101, 0b101, 0b110},
        {0b111, 0b100, 0b110, 0b100, 0b111},
        {0b111, 0b100, 0b110, 0b100, 0b100},
        {0b101, 0b101, 0b111, 0b101, 0b101},
        {0b111, 0b010, 0b010, 0b010, 0b111},
        {0b001, 0b001, 0b001, 0b101, 0b010},
        {0b101, 0b101, 0b110, 0b101, 0b101},
        {0b100, 0b100, 0b100, 0b100, 0b111},
        {0b101, 0b111, 0b111, 0b101, 0b101},
        {0b101, 0b111, 0b111, 0b111, 0b101},
        {0b010, 0b101, 0b101, 0b101, 0b010},
        {0b110, 0b101, 0b110, 0b100, 0b100},
        {0b111, 0b101, 0b111, 0b110, 0b101},
        {0b011, 0b100, 0b010, 0b001, 0b110},
        {0b111, 0b010, 0b010, 0b010, 0b010},
        {0b101, 0b101, 0b101, 0b101, 0b111},
        {0b101, 0b101, 0b101, 0b101, 0b010},
        {0b101, 0b101, 0b010, 0b101, 0b101},
        {0b101, 0b101, 0b010, 0b010, 0b010},
    };

    struct Column {
        bool  active;
        float head;
        float speed;
        uint8_t trail;
        float respawn;
        uint8_t headGlyph;
    };

    int _cols = 16;
    int _rows = 5;
    int _cellW = 4;
    int _cellH = 6;
    int _xOff = 0;
    int _yOff = 0;

    Column  _col[MAX_COLS];
    uint8_t _cell[MAX_COLS][MAX_ROWS];

    int  _digits[4] = {0, 0, 0, 0};
    int  _dispHour = 0, _dispMin = 0;
    bool _override = false;
    unsigned long _overrideStart = 0;

    bool  _decode[4] = {};
    float _decodeT[4] = {};
    float _decodeSwap[4] = {};
    uint8_t _decodeGlyph[4] = {};
    uint8_t _newVal[4] = {};

    // AM/PM also morphs
    bool  _decodeAmPm = false;
    float _decodeAmPmT = 0;
    float _decodeAmPmSwap = 0;
    uint8_t _decodeAmPmGlyph = 0;
    bool  _newPm = false;
    bool  _showPm = false;

    int  _lastMinute = -1;
    bool _triggered = false;
    unsigned long _lastUpdate = 0;
    bool _init = false;

    static constexpr float DECODE_TIME = 2.4f;
    static constexpr float DECODE_SWAP = 0.07f;
    static constexpr float MUTATE_RATE = 2.2f;

    static bool Is24Hour()
    {
        return g_ptrSystem->GetDeviceConfig().Use24HourClock();
    }

    static void HourDigits(int hour, int& tens, int& ones)
    {
        if (!Is24Hour())
        {
            hour %= 12;
            if (hour == 0) hour = 12;
        }
        tens = (!Is24Hour() && hour < 10) ? -1 : hour / 10;
        ones = hour % 10;
    }

    void SyncTime(const tm& t)
    {
        _dispHour = t.tm_hour;
        _dispMin  = t.tm_min;
        _showPm = (t.tm_hour >= 12);
        HourDigits(_dispHour, _digits[0], _digits[1]);
        _digits[2] = _dispMin / 10;
        _digits[3] = _dispMin % 10;
    }

    void Layout()
    {
        _cellW = 4;
        _cellH = 6;
        _cols = MATRIX_WIDTH / _cellW;
        _rows = MATRIX_HEIGHT / _cellH;
        if (_cols > MAX_COLS) _cols = MAX_COLS;
        if (_rows > MAX_ROWS) _rows = MAX_ROWS;
        if (_cols < 8) _cols = 8;
        if (_rows < 4) _rows = 4;
        _xOff = (MATRIX_WIDTH  - _cols * _cellW) / 2;
        _yOff = (MATRIX_HEIGHT - _rows * _cellH) / 2;
    }

    static uint8_t RandGlyph()
    {
        return (uint8_t)random8(GLYPH_COUNT);
    }

    static float Randf(float lo, float hi)
    {
        return lo + (hi - lo) * (random8() / 255.0f);
    }

    void Spawn(int i)
    {
        Column& c = _col[i];
        c.active = true;
        c.head = -1.0f;
        c.speed = Randf(3.0f, 8.5f);
        c.trail = (uint8_t)(4 + random8(8));
        if (c.trail > (uint8_t)_rows + 2)
            c.trail = (uint8_t)_rows + 2;
        c.respawn = 0;
        c.headGlyph = RandGlyph();
        for (int r = 0; r < _rows; r++)
            _cell[i][r] = RandGlyph();
    }

    void Restart()
    {
        for (int i = 0; i < _cols; i++)
        {
            _col[i].active = false;
            _col[i].respawn = Randf(0.0f, 2.5f);
            for (int r = 0; r < _rows; r++)
                _cell[i][r] = RandGlyph();
        }
    }

    bool AnyDecode() const
    {
        for (int i = 0; i < 4; i++)
            if (_decode[i]) return true;
        return _decodeAmPm;
    }

    void Update(const tm& t)
    {
        unsigned long now = millis();
        float dt = (now - _lastUpdate) / 1000.0f;
        if (dt > 0.12f || _lastUpdate == 0) dt = 0.033f;
        _lastUpdate = now;

        if (t.tm_min != _lastMinute)
        {
            _lastMinute = t.tm_min;
            _triggered = false;
        }

        // Every minute change: ALL digits morph through glyph soup, then lock
        if (t.tm_sec >= 56 && !_triggered && !AnyDecode())
        {
            _triggered = true;
            _override = true;
            _overrideStart = now;

            int nextMin = (t.tm_min + 1) % 60;
            int nextHour = t.tm_hour;
            if (nextMin == 0) nextHour = (nextHour + 1) % 24;

            int newD[4];
            HourDigits(nextHour, newD[0], newD[1]);
            newD[2] = nextMin / 10;
            newD[3] = nextMin % 10;

            for (int i = 0; i < 4; i++)
            {
                _decode[i] = true;
                _decodeT[i] = DECODE_TIME;
                _decodeSwap[i] = 0;
                _decodeGlyph[i] = RandGlyph();
                _newVal[i] = (newD[i] < 0) ? 255 : (uint8_t)newD[i];
            }

            // AM/PM morphs too (only meaningful in 12h, but always run the soup)
            _decodeAmPm = true;
            _decodeAmPmT = DECODE_TIME;
            _decodeAmPmSwap = 0;
            _decodeAmPmGlyph = RandGlyph();
            _newPm = (nextHour >= 12);
        }

        for (int i = 0; i < 4; i++)
        {
            if (!_decode[i]) continue;
            _decodeT[i] -= dt;
            _decodeSwap[i] -= dt;
            if (_decodeSwap[i] <= 0)
            {
                _decodeGlyph[i] = RandGlyph();
                _decodeSwap[i] = DECODE_SWAP;
            }
            if (_decodeT[i] <= 0)
            {
                _decode[i] = false;
                _digits[i] = (_newVal[i] == 255) ? -1 : (int)_newVal[i];
            }
        }

        // AM/PM decode progress
        if (_decodeAmPm)
        {
            _decodeAmPmT -= dt;
            _decodeAmPmSwap -= dt;
            if (_decodeAmPmSwap <= 0)
            {
                _decodeAmPmGlyph = RandGlyph();
                _decodeAmPmSwap = DECODE_SWAP;
            }
            if (_decodeAmPmT <= 0)
            {
                _decodeAmPm = false;
                _showPm = _newPm;
            }
        }

        if (_override && !AnyDecode())
        {
            int hT, hO;
            HourDigits(t.tm_hour, hT, hO);
            if (hT == _digits[0] && hO == _digits[1] &&
                t.tm_min / 10 == _digits[2] && t.tm_min % 10 == _digits[3])
            {
                _override = false;
                SyncTime(t);
            }
        }
        if (_override && (now - _overrideStart > 16000))
        {
            _override = false;
            memset(_decode, 0, sizeof(_decode));
            _decodeAmPm = false;
            SyncTime(t);
        }

        const bool hot = AnyDecode();
        const int mutateChance = (int)(MUTATE_RATE * dt * 1000.0f);

        for (int c = 0; c < _cols; c++)
        {
            Column& col = _col[c];
            if (!col.active)
            {
                col.respawn -= dt;
                if (col.respawn <= 0) Spawn(c);
                continue;
            }

            float speed = col.speed;
            if (hot) speed *= 2.2f;

            int prev = (int)col.head;
            col.head += speed * dt;
            int head = (int)col.head;

            for (int r = prev + 1; r <= head; r++)
            {
                if (r >= 0 && r < _rows)
                    _cell[c][r] = RandGlyph();
            }

            if (head - (int)col.trail >= _rows)
            {
                col.active = false;
                col.respawn = Randf(0.15f, 1.6f);
                continue;
            }

            for (int k = 1; k <= col.trail; k++)
            {
                int r = head - k;
                if (r < 0 || r >= _rows) continue;
                if ((int)random8() * 4 < mutateChance)
                    _cell[c][r] = RandGlyph();
            }
        }
    }

    void DrawGlyph(int x, int y, uint8_t gi, CRGB color)
    {
        if (gi >= GLYPH_COUNT) return;
        for (int row = 0; row < GLYPH_H; row++)
        {
            uint8_t bits = GLYPHS[gi][row];
            for (int col = 0; col < GLYPH_W; col++)
            {
                if (bits & (0b100 >> col))
                {
                    int px = x + col;
                    int py = y + row;
                    if ((unsigned)px < (unsigned)MATRIX_WIDTH &&
                        (unsigned)py < (unsigned)MATRIX_HEIGHT)
                        g()->setPixel(px, py, color);
                }
            }
        }
    }

    static CRGB TrailColor(float level)
    {
        if (level > 0.92f)
            return CRGB(200, 255, 200);
        if (level > 0.75f)
            return CRGB(80, 255, 100);
        uint8_t gv = (uint8_t)(20 + level * 200);
        uint8_t r = (uint8_t)(level * 30);
        uint8_t b = (uint8_t)(level * 25);
        return CRGB(r, gv, b);
    }

    void DrawRain()
    {
        for (int c = 0; c < _cols; c++)
        {
            const Column& col = _col[c];
            if (!col.active) continue;

            const int head = (int)col.head;
            const int x = _xOff + c * _cellW + 1;

            for (int k = 0; k <= col.trail; k++)
            {
                const int r = head - k;
                if (r < 0 || r >= _rows) continue;

                float d = col.head - r;
                float level = 1.0f - d / (col.trail + 1.0f);
                if (level < 0.05f) continue;
                if (level > 1.0f) level = 1.0f;

                CRGB color = (k == 0) ? CRGB(220, 255, 220) : TrailColor(level);
                DrawGlyph(x, _yOff + r * _cellH, _cell[c][r], color);
            }
        }
    }

    // 2x scale any glyph (digits or "hieroglyph" code soup)
    void DrawGlyph2x(int x, int y, uint8_t gi, CRGB color)
    {
        if (gi >= GLYPH_COUNT) return;
        for (int row = 0; row < GLYPH_H; row++)
        {
            uint8_t bits = GLYPHS[gi][row];
            for (int col = 0; col < GLYPH_W; col++)
            {
                if (!(bits & (0b100 >> col))) continue;
                for (int dy = 0; dy < 2; dy++)
                    for (int dx = 0; dx < 2; dx++)
                    {
                        int px = x + col * 2 + dx;
                        int py = y + row * 2 + dy;
                        if ((unsigned)px < (unsigned)MATRIX_WIDTH &&
                            (unsigned)py < (unsigned)MATRIX_HEIGHT)
                            g()->setPixel(px, py, color);
                    }
            }
        }
    }

    void DrawDigit2x(int x, int y, int d, CRGB color)
    {
        if (d < 0 || d > 9) return;
        DrawGlyph2x(x, y, (uint8_t)d, color);
    }

    void DrawAmPmLetters(int x, int y, bool pm, CRGB color)
    {
        static constexpr uint8_t A[5] = { 2, 5, 7, 5, 5 };
        static constexpr uint8_t P[5] = { 7, 5, 7, 4, 4 };
        static constexpr uint8_t M[5] = { 5, 7, 7, 5, 5 };
        const uint8_t* letters[2] = { pm ? P : A, M };

        for (int i = 0; i < 2; i++)
            for (int row = 0; row < 5; row++)
                for (int col = 0; col < 3; col++)
                    if (letters[i][row] & (4 >> col))
                        g()->setPixel(x + i * 4 + col, y + row, color);
    }

    void DrawAmPm(int x, int y)
    {
        const CRGB white(255, 255, 255);
        // Black plate behind AM/PM
        for (int yy = y - 1; yy < y + 6; yy++)
            for (int xx = x - 1; xx < x + 8; xx++)
                if ((unsigned)xx < (unsigned)MATRIX_WIDTH &&
                    (unsigned)yy < (unsigned)MATRIX_HEIGHT)
                    g()->setPixel(xx, yy, CRGB::Black);

        if (_decodeAmPm)
        {
            // Two scrambled glyphs side by side (hieroglyph morph)
            DrawGlyph(x, y, _decodeAmPmGlyph, white);
            DrawGlyph(x + 4, y, (uint8_t)((_decodeAmPmGlyph + 7) % GLYPH_COUNT), white);
        }
        else if (!Is24Hour())
        {
            DrawAmPmLetters(x, y, _showPm, white);
        }
    }

    void FillPlate(int x, int y, int w, int h)
    {
        for (int yy = y; yy < y + h; yy++)
            for (int xx = x; xx < x + w; xx++)
                if ((unsigned)xx < (unsigned)MATRIX_WIDTH &&
                    (unsigned)yy < (unsigned)MATRIX_HEIGHT)
                    g()->setPixel(xx, yy, CRGB::Black);
    }

    void DrawTime()
    {
        const int digitW = 7;
        const int digitH = 11;
        const int gap    = 2;
        const int colonW = 3;
        const int ampmW  = 9;   // 2 letters * 4 + margin
        const bool showAmPm = (!Is24Hour() || _decodeAmPm);

        // Skip blank leading hour digit in width calc (12h, hour < 10)
        const bool blankLead = (_digits[0] < 0 && !_decode[0]);

        // Width of HH:MM (or H:MM if blank lead)
        int timeW = (blankLead ? 3 : 4) * digitW + colonW + (blankLead ? 3 : 4) * gap;
        int totalW = timeW + (showAmPm ? (gap + ampmW) : 0);

        const int tx = (MATRIX_WIDTH - totalW) / 2;
        const int ty = (MATRIX_HEIGHT - digitH) / 2;

        const CRGB fg(210, 255, 210);
        const CRGB decodeCol(255, 255, 255);

        int x = tx;

        auto drawSlot = [&](int idx, int dx)
        {
            if (_digits[idx] < 0 && !_decode[idx]) return;
            FillPlate(dx - 1, ty - 1, digitW + 2, digitH + 2);
            if (_decode[idx])
                DrawGlyph2x(dx, ty, _decodeGlyph[idx], decodeCol);
            else if (_digits[idx] >= 0)
                DrawDigit2x(dx, ty, _digits[idx], fg);
        };

        if (!blankLead)
        {
            drawSlot(0, x);
            x += digitW + gap;
        }
        drawSlot(1, x); x += digitW + gap;

        // Colon
        if ((millis() / 500) & 1)
        {
            g()->setPixel(x + 1, ty + 3, fg);
            g()->setPixel(x + 1, ty + 7, fg);
        }
        x += colonW + gap;

        drawSlot(2, x); x += digitW + gap;
        drawSlot(3, x); x += digitW + gap;

        if (showAmPm)
            DrawAmPm(x + 1, ty + 3);
    }

public:
    PatternMatrixRainClock()
        : EffectWithId<PatternMatrixRainClock>("Matrix Rain") {}

    PatternMatrixRainClock(const JsonObjectConst& jsonObject)
        : EffectWithId<PatternMatrixRainClock>(jsonObject) {}

    bool ShouldShowTitle() const { return false; }
    size_t DesiredFramesPerSecond() const override { return 30; }
    bool RequiresDoubleBuffering() const override { return false; }

    void Start() override
    {
        Layout();
        Restart();
        const time_t raw = time(nullptr);
        struct tm t{};
        localtime_r(&raw, &t);
        SyncTime(t);
        _lastMinute = t.tm_min;
        _triggered = false;
        _override = false;
        memset(_decode, 0, sizeof(_decode));
        _decodeAmPm = false;
        _lastUpdate = 0;
        _init = true;
    }

    void Draw() override
    {
        if (!_init) Start();

        if (_cols != MATRIX_WIDTH / _cellW)
            Layout();

        g()->Clear();

        const time_t raw = time(nullptr);
        struct tm t{};
        localtime_r(&raw, &t);

        if (!_override)
            SyncTime(t);

        Update(t);
        DrawRain();
        DrawTime();
    }
};
