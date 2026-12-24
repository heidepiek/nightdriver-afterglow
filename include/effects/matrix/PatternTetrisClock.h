#pragma once

//+--------------------------------------------------------------------------
//
// File:        PatternTetrisClock.h
//
// NightDriverStrip / Afterglow / Mesmerizer
//
// Description:
//
//   Self-playing Tetris clock for HUB75 64x32 matrices.
//
//   Left side : 10x20 Tetris board (1 px cells) with a simple AI that
//               places pieces automatically.
//   Right side: HH:MM time (and optional seconds / score).
//
//   Logic adapted from ClockFaces.ino (TFT 480x320 Tetris clock).
//
//---------------------------------------------------------------------------

#include "effectmanager.h"
#include <cstring>
#include <ctime>

class PatternTetrisClock : public EffectWithId<PatternTetrisClock>
{
private:
    // ---- Board geometry (fits 64x32 with time on the right) ----
    static constexpr int BW   = 10;          // board width  (cells)
    static constexpr int BH   = 20;          // board height (cells)
    static constexpr int CELL = 1;           // pixels per cell
    static constexpr int BX   = 2;           // board left
    static constexpr int BY   = (MATRIX_HEIGHT - BH * CELL) / 2; // vertically centered
    static constexpr int PW   = 4;           // max piece size
    static constexpr int PIECES = 7;

    // Bit helpers
    static constexpr uint16_t TBIT(int b) { return (uint16_t)(1u << b); }
    static constexpr uint16_t FULL_ROW = (1u << BW) - 1;

    // Piece graphics: 7 pieces × 4 rotations × 4 rows  (bit 0 = leftmost)
    // Same layout as ClockFaces.ino
    static constexpr uint8_t gfx[7 * 4 * 4] = {
        // O (square)
        0b00000011, 0b00000011, 0b00000000, 0b00000000,
        0b00000011, 0b00000011, 0b00000000, 0b00000000,
        0b00000011, 0b00000011, 0b00000000, 0b00000000,
        0b00000011, 0b00000011, 0b00000000, 0b00000000,
        // I (long)
        0b00000001, 0b00000001, 0b00000001, 0b00000001,
        0b00001111, 0b00000000, 0b00000000, 0b00000000,
        0b00000001, 0b00000001, 0b00000001, 0b00000001,
        0b00001111, 0b00000000, 0b00000000, 0b00000000,
        // S
        0b00000010, 0b00000011, 0b00000001, 0b00000000,
        0b00000011, 0b00000110, 0b00000000, 0b00000000,
        0b00000010, 0b00000011, 0b00000001, 0b00000000,
        0b00000011, 0b00000110, 0b00000000, 0b00000000,
        // Z
        0b00000001, 0b00000011, 0b00000010, 0b00000000,
        0b00000110, 0b00000011, 0b00000000, 0b00000000,
        0b00000001, 0b00000011, 0b00000010, 0b00000000,
        0b00000110, 0b00000011, 0b00000000, 0b00000000,
        // L
        0b00000011, 0b00000001, 0b00000001, 0b00000000,
        0b00000001, 0b00000111, 0b00000000, 0b00000000,
        0b00000010, 0b00000010, 0b00000011, 0b00000000,
        0b00000111, 0b00000100, 0b00000000, 0b00000000,
        // J
        0b00000001, 0b00000001, 0b00000011, 0b00000000,
        0b00000100, 0b00000111, 0b00000000, 0b00000000,
        0b00000011, 0b00000010, 0b00000010, 0b00000000,
        0b00000111, 0b00000001, 0b00000000, 0b00000000,
        // T
        0b00000001, 0b00000011, 0b00000001, 0b00000000,
        0b00000010, 0b00000111, 0b00000000, 0b00000000,
        0b00000010, 0b00000011, 0b00000010, 0b00000000,
        0b00000111, 0b00000010, 0b00000000, 0b00000000,
    };

    // Classic Tetris colours (index 0 unused, 1..7 = piece+1)
    static constexpr CRGB colors[8] = {
        CRGB::Black,
        CRGB::Yellow,   // O
        CRGB::Cyan,     // I
        CRGB::Green,    // S
        CRGB::Red,      // Z
        CRGB::Orange,   // L
        CRGB::Blue,     // J
        CRGB::Purple    // T
    };

    uint16_t _board[BH]{};                 // occupancy bits
    uint8_t  _boardCol[BH][BW]{};          // colour index per cell
    uint8_t  _piece = 0, _rot = 0;
    int8_t   _x = 3, _y = 0;
    uint16_t _score = 0;
    int8_t   _targetX = 3;
    uint8_t  _targetRot = 0;

    unsigned long _lastStep = 0;
    static constexpr unsigned long STEP_MS = 120;  // gravity / AI tick

    // ---- Collision / placement ----

    bool Collision(int8_t xd, int8_t yd, uint8_t r) const
    {
        for (uint8_t iy = 0; iy < PW; ++iy)
        {
            uint8_t row = gfx[(_piece * 4 + r) * PW + iy];
            for (uint8_t ix = 0; ix < PW; ++ix)
            {
                if (!(row & TBIT(ix))) continue;
                int nx = _x + xd + ix;
                int ny = _y + yd + iy;
                if (ny >= BH) return true;
                if (nx < 0 || nx >= BW) return true;
                if (ny >= 0 && (_board[ny] & TBIT(nx))) return true;
            }
        }
        return false;
    }

    void LockPiece()
    {
        for (uint8_t iy = 0; iy < PW; ++iy)
        {
            uint8_t row = gfx[(_piece * 4 + _rot) * PW + iy];
            for (uint8_t ix = 0; ix < PW; ++ix)
            {
                if (!(row & TBIT(ix))) continue;
                int nx = _x + ix;
                int ny = _y + iy;
                if (ny < 0 || ny >= BH || nx < 0 || nx >= BW) continue;
                _board[ny] |= TBIT(nx);
                _boardCol[ny][nx] = _piece + 1;
            }
        }
    }

    void ClearLines()
    {
        for (int iy = BH - 1; iy >= 0; --iy)
        {
            if (_board[iy] != FULL_ROW) continue;
            _score += 100;
            for (int jy = iy; jy > 0; --jy)
            {
                _board[jy] = _board[jy - 1];
                memcpy(_boardCol[jy], _boardCol[jy - 1], BW);
            }
            _board[0] = 0;
            memset(_boardCol[0], 0, BW);
            ++iy;   // re-check same row
        }
    }

    static uint8_t PieceHeight(uint8_t piece, uint8_t r)
    {
        if (piece == 0) return 2;
        if (piece == 1) return (r == 0 || r == 2) ? 4 : 1;
        return (r == 0 || r == 2) ? 3 : 2;
    }

    // Simple AI: maximise placement depth, lightly penalise holes
    void Decide()
    {
        int bestScore = -9999;
        uint8_t bestX = 0, bestR = 0;

        for (uint8_t r = 0; r < 4; ++r)
        {
            uint8_t ph = PieceHeight(_piece, r);
            for (int8_t col = -2; col < BW; ++col)
            {
                // Drop from top
                int dropY = 0;
                bool hit = false;
                for (int y = 0; y < BH; ++y)
                {
                    // temporary position test
                    int8_t saveX = _x, saveY = _y;
                    _x = col; _y = 0;
                    if (Collision(0, y, r))
                    {
                        dropY = y - 1;
                        hit = true;
                        _x = saveX; _y = saveY;
                        break;
                    }
                    _x = saveX; _y = saveY;
                }
                if (!hit) dropY = BH - 1;
                if (dropY < 0) continue;

                int sc = (int)ph + dropY;
                if (sc > bestScore)
                {
                    bestScore = sc;
                    bestX = (uint8_t)constrain(col, 0, BW - 1);
                    bestR = r;
                }
            }
        }
        _targetX   = bestX;
        _targetRot = bestR;
    }

    void Spawn()
    {
        _piece = random8(PIECES);
        _rot   = 0;
        _x     = 3;
        _y     = 0;
        if (Collision(0, 0, _rot))
        {
            // Game over → clear board, keep score visible briefly
            memset(_board, 0, sizeof(_board));
            memset(_boardCol, 0, sizeof(_boardCol));
            _score = 0;
        }
        Decide();
    }

    void Step()
    {
        // Move / rotate toward AI target
        if (_x < _targetX && !Collision(1, 0, _rot))  ++_x;
        else if (_x > _targetX && !Collision(-1, 0, _rot)) --_x;

        if (_rot != _targetRot && !Collision(0, 0, (_rot + 1) % 4))
            _rot = (_rot + 1) % 4;

        if (Collision(0, 1, _rot))
        {
            LockPiece();
            _score += 5;
            ClearLines();
            Spawn();
        }
        else
        {
            ++_y;
        }
    }

    // ---- Drawing ----

    void DrawCell(int cx, int cy, CRGB col)
    {
        int px = BX + cx * CELL;
        int py = BY + cy * CELL;
        if (CELL <= 1)
            g()->setPixel(px, py, col);
        else
            g()->fillRect(px, py, CELL - (CELL > 1 ? 1 : 0), CELL - (CELL > 1 ? 1 : 0),
                          g()->to16bit(col));
    }

    void DrawBoard()
    {
        // Border
        const CRGB border(40, 40, 60);
        for (int y = 0; y < BH; ++y)
        {
            g()->setPixel(BX - 1, BY + y, border);
            g()->setPixel(BX + BW, BY + y, border);
        }
        for (int x = -1; x <= BW; ++x)
            g()->setPixel(BX + x, BY + BH, border);

        // Settled blocks
        for (int y = 0; y < BH; ++y)
            for (int x = 0; x < BW; ++x)
                if (_board[y] & TBIT(x))
                    DrawCell(x, y, colors[_boardCol[y][x]]);

        // Falling piece
        for (uint8_t iy = 0; iy < PW; ++iy)
        {
            uint8_t row = gfx[(_piece * 4 + _rot) * PW + iy];
            for (uint8_t ix = 0; ix < PW; ++ix)
            {
                if (!(row & TBIT(ix))) continue;
                int nx = _x + ix;
                int ny = _y + iy;
                if (ny >= 0 && ny < BH && nx >= 0 && nx < BW)
                    DrawCell(nx, ny, colors[_piece + 1]);
            }
        }
    }

    static bool Is24Hour()
    {
        return g_ptrSystem->GetDeviceConfig().Use24HourClock();
    }

    // Tiny 3x5 "AM" / "PM" (same style as Pac-Man / Mouse / Flip clocks)
    void DrawAmPm(int x, int y, bool pm)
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
                        g()->setPixel(x + i * 4 + col, y + row, color);
    }

    void DrawTime()
    {
        const time_t raw = time(nullptr);
        struct tm t{};
        localtime_r(&raw, &t);

        const bool use24 = Is24Hour();
        int hour = t.tm_hour;
        if (!use24)
        {
            hour %= 12;
            if (hour == 0)
                hour = 12;              // 00:xx = 12 AM, 12:xx = 12 PM
        }

        // Simple 3x5 pixel font for digits
        static constexpr uint8_t font3x5[10][5] = {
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
        };

        auto drawDigit = [&](int x, int y, int d, CRGB col)
        {
            if (d < 0 || d > 9) return;
            for (int row = 0; row < 5; ++row)
                for (int colb = 0; colb < 3; ++colb)
                    if (font3x5[d][row] & (0b100 >> colb))
                        g()->setPixel(x + colb, y + row, col);
        };

        // Scale 2x for readability
        auto drawDigit2x = [&](int x, int y, int d, CRGB col)
        {
            if (d < 0 || d > 9) return;
            for (int row = 0; row < 5; ++row)
                for (int colb = 0; colb < 3; ++colb)
                    if (font3x5[d][row] & (0b100 >> colb))
                    {
                        g()->setPixel(x + colb * 2,     y + row * 2,     col);
                        g()->setPixel(x + colb * 2 + 1, y + row * 2,     col);
                        g()->setPixel(x + colb * 2,     y + row * 2 + 1, col);
                        g()->setPixel(x + colb * 2 + 1, y + row * 2 + 1, col);
                    }
        };

        // ------------------------------------------------------------------
        // Layout on a 64-wide panel:
        //   board cells  x = BX .. BX+BW-1  (= 2..11)
        //   right border x = BX+BW          (= 12)
        //   free strip   x = 13 .. 63
        //
        // Center HH:MM (or H:MM) in the free strip. In 12h mode leave a
        // fixed slot on the far right for AM/PM so the digits sit in the
        // true middle between the board and that AM/PM slot.
        // ------------------------------------------------------------------
        // Free strip right of the board. Center the whole group:
        //   [H?]H : MM AM/PM  as one block. AM/PM tight after minutes.
        const int freeL = BX + BW + 2;              // 14
        const int freeR = MATRIX_WIDTH;             // 64
        const bool blankLead = (!use24 && (hour / 10) == 0);

        // H:MM ≈ 26, HH:MM ≈ 34; AM/PM = 2 gap + 7
        const int timeW = blankLead ? 26 : 34;
        const int ampmW = use24 ? 0 : 9;
        const int groupW = timeW + ampmW;
        const int tx = freeL + (freeR - freeL - groupW) / 2;
        const int ty = (MATRIX_HEIGHT >= 64) ? 12 : 4;
        const CRGB fg = CRGB::White;
        const CRGB dim(80, 80, 100);

        const int hTens = hour / 10;
        const int hOnes = hour % 10;
        int x = tx;
        if (!blankLead)
        {
            drawDigit2x(x, ty, hTens, fg);
            x += 8;
        }
        drawDigit2x(x, ty, hOnes, fg);
        x += 6;

        // Blinking colon (two dots)
        const int colonX = x + 1;
        if ((millis() / 500) & 1)
        {
            g()->setPixel(colonX, ty + 3, fg);
            g()->setPixel(colonX, ty + 7, fg);
        }
        x = colonX + 3;

        drawDigit2x(x, ty, t.tm_min / 10, fg);
        const int minX = x;
        x += 8;
        drawDigit2x(x, ty, t.tm_min % 10, fg);
        x += 6;   // past last minute digit

        // AM/PM tight after minutes; whole group is already centered
        if (!use24)
            DrawAmPm(x + 2, ty + 5, t.tm_hour >= 12);

        // Seconds under the minutes
        drawDigit(minX,     ty + 14, t.tm_sec / 10, dim);
        drawDigit(minX + 4, ty + 14, t.tm_sec % 10, dim);

        // Score along the bottom of the free strip
        int sx = freeL;
        int sy = MATRIX_HEIGHT - 6;
        uint16_t sc = _score;
        if (sc > 9999) sc = 9999;
        drawDigit(sx + 12, sy, (sc / 1000) % 10, dim);
        drawDigit(sx + 16, sy, (sc / 100)  % 10, dim);
        drawDigit(sx + 20, sy, (sc / 10)   % 10, dim);
        drawDigit(sx + 24, sy,  sc         % 10, dim);
    }

public:
    PatternTetrisClock()
        : EffectWithId<PatternTetrisClock>("Tetris Clock") {}

    PatternTetrisClock(const JsonObjectConst& jsonObject)
        : EffectWithId<PatternTetrisClock>(jsonObject) {}

    bool ShouldShowTitle() const { return false; }
    size_t DesiredFramesPerSecond() const override { return 30; }
    bool RequiresDoubleBuffering() const override { return false; }

    void Start() override
    {
        memset(_board, 0, sizeof(_board));
        memset(_boardCol, 0, sizeof(_boardCol));
        _score = 0;
        _lastStep = 0;
        Spawn();
    }

    void Draw() override
    {
        g()->Clear();

        unsigned long now = millis();
        if (now - _lastStep >= STEP_MS)
        {
            _lastStep = now;
            Step();
        }

        DrawBoard();
        DrawTime();
    }
};
