#pragma once

//+--------------------------------------------------------------------------
//
// File:        PatternManCaveClock.h
//
// NightDriverStrip / Afterglow / Mesmerizer
//
// Description:
//
//   Neon "MAN / CAVE" sign with real double letters (letter inside a letter)
//   on a visible brick wall that catches the neon light, clock below with
//   blinking red LED (left) and blue capacitor (right).
//   HUB75 64x32 / 64x64, 12/24h.
//
//---------------------------------------------------------------------------

#include "effectmanager.h"
#include <cstring>
#include <ctime>
#include <cstdlib>

class PatternManCaveClock : public EffectWithId<PatternManCaveClock>
{
private:
    static constexpr int W = MATRIX_WIDTH;
    static constexpr int H = MATRIX_HEIGHT;
    static constexpr int Y_OFFSET = (H > 32) ? (H - 32) / 2 : 0;

    static constexpr int GW = 7;
    static constexpr int GH = 7;
    static constexpr int BOX = GW + 4;                 // letter + outer letter
    static constexpr int PITCH = BOX + 1;
    static constexpr int ROW1_Y = Y_OFFSET;
    static constexpr int ROW2_Y = Y_OFFSET + BOX + 1;
    static constexpr int CLOCK_Y = Y_OFFSET + 25;

    // Squared distance from each pixel to the nearest inner letter stroke
    uint8_t _dist[W * H];

    static constexpr uint8_t O_M[7] = {
        0b1000001, 0b1100011, 0b1010101, 0b1001001,
        0b1000001, 0b1000001, 0b1000001
    };
    static constexpr uint8_t O_A[7] = {
        0b0011100, 0b0100010, 0b1000001, 0b1111111,
        0b1000001, 0b1000001, 0b1000001
    };
    static constexpr uint8_t O_N[7] = {
        0b1000001, 0b1100001, 0b1010001, 0b1001001,
        0b1000101, 0b1000011, 0b1000001
    };
    static constexpr uint8_t O_C[7] = {
        0b0011110, 0b0100001, 0b1000000, 0b1000000,
        0b1000000, 0b0100001, 0b0011110
    };
    static constexpr uint8_t O_V[7] = {
        0b1000001, 0b1000001, 0b1000001, 0b1000001,
        0b0100010, 0b0010100, 0b0001000
    };
    static constexpr uint8_t O_E[7] = {
        0b1111111, 0b1000000, 0b1000000, 0b1111110,
        0b1000000, 0b1000000, 0b1111111
    };

    static constexpr uint8_t DIGIT3x5[10][5] = {
        {0b111, 0b101, 0b101, 0b101, 0b111},
        {0b010, 0b110, 0b010, 0b010, 0b111},
        {0b111, 0b001, 0b111, 0b100, 0b111},
        {0b111, 0b001, 0b111, 0b001, 0b111},
        {0b101, 0b101, 0b111, 0b001, 0b001},
        {0b111, 0b100, 0b111, 0b001, 0b111},
        {0b111, 0b100, 0b111, 0b101, 0b111},
        {0b111, 0b001, 0b010, 0b010, 0b010},
        {0b111, 0b101, 0b111, 0b101, 0b111},
        {0b111, 0b101, 0b111, 0b001, 0b111}
    };

    static constexpr int BLANK_DIGIT = -1;

    static const uint8_t * GlyphFor(char ch)
    {
        switch (ch)
        {
            case 'M': return O_M;
            case 'A': return O_A;
            case 'N': return O_N;
            case 'C': return O_C;
            case 'V': return O_V;
            case 'E': return O_E;
            default:  return O_A;
        }
    }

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

    // Record how far every nearby pixel is from this letter's strokes
    void AddLetter(int x0, int y0, char ch)
    {
        const uint8_t * rows = GlyphFor(ch);
        for (int r = 0; r < GH; ++r)
            for (int c = 0; c < GW; ++c)
            {
                if (!(rows[r] & (0b1000000 >> c))) continue;
                for (int oy = -4; oy <= 4; ++oy)
                    for (int ox = -4; ox <= 4; ++ox)
                    {
                        const int px = x0 + 2 + c + ox;
                        const int py = y0 + 2 + r + oy;
                        if (px < 0 || px >= W || py < 0 || py >= H) continue;
                        const uint8_t d = ox * ox + oy * oy;
                        if (d < _dist[py * W + px]) _dist[py * W + px] = d;
                    }
            }
    }

    void AddWord(const char * word, int y0)
    {
        const int len = strlen(word);
        const int x0 = (W - (len * PITCH - 1)) / 2;
        for (int i = 0; i < len; ++i)
            AddLetter(x0 + i * PITCH, y0, word[i]);
    }

    // Brick colour with per-brick variation, lit top edge and shaded bottom
    static CRGB BrickColor(int x, int y)
    {
        const int wy = y - Y_OFFSET + 64;              // keep positive
        const int row = wy / 4;
        const int sx = x + ((row & 1) ? 4 : 0);
        if ((wy % 4) == 3 || (sx % 8) == 7)
            return CRGB(38, 32, 30);                   // mortar

        const int v = ((sx / 8) * 37 + row * 91) % 5;  // 0..4
        CRGB col(62 + v * 9, 16 + v * 2, 6);
        if ((wy % 4) == 0) { col.r += 16; col.g += 6; col.b += 3; }
        if ((wy % 4) == 2) { col.r -= 16; col.g -= 4; }
        return col;
    }

    void DrawWallAndSign(CRGB core, CRGB outer)
    {
        memset(_dist, 255, sizeof(_dist));
        AddWord("MAN", ROW1_Y);
        AddWord("CAVE", ROW2_Y);

        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                const uint8_t d = _dist[y * W + x];
                CRGB col = BrickColor(x, y);

                if (d == 0)
                    col = core;                        // inner letter
                else if (d <= 2)
                    col = CRGB(0, 8, 14);              // dark gap
                else if (d <= 5)
                    col = outer;                       // letter around it
                else if (d <= 10)                      // neon light on the wall
                {
                    col.r = col.r / 2 + outer.r / 6;
                    col.g = col.g / 2 + outer.g / 6;
                    col.b = col.b / 2 + outer.b / 6;
                }
                g()->setPixel(x, y, col);
            }
    }

    void DrawDigit3x5(int x0, int y0, int d, CRGB col)
    {
        if (d < 0 || d > 9) return;
        for (int r = 0; r < 5; ++r)
            for (int c = 0; c < 3; ++c)
                if (DIGIT3x5[d][r] & (0b100 >> c))
                    g()->setPixel(x0 + c, y0 + r, col);
    }

    void DrawLed(int x0, int y0, bool lit)
    {
        g()->setPixel(x0 + 1, y0 + 6, CRGB(90, 90, 90));
        g()->setPixel(x0 + 3, y0 + 6, CRGB(90, 90, 90));
        g()->setPixel(x0 + 1, y0 + 5, CRGB(70, 70, 70));
        g()->setPixel(x0 + 3, y0 + 5, CRGB(70, 70, 70));

        CRGB rim(50, 50, 55);
        g()->setPixel(x0 + 0, y0 + 2, rim);
        g()->setPixel(x0 + 4, y0 + 2, rim);
        g()->setPixel(x0 + 1, y0 + 4, rim);
        g()->setPixel(x0 + 2, y0 + 4, rim);
        g()->setPixel(x0 + 3, y0 + 4, rim);

        if (lit)
        {
            CRGB led(255, 200, 0);                 // LED: yellow
            CRGB ledBright(255, 255, 120);
            CRGB ledGlow(120, 80, 0);
            for (int dy = 0; dy <= 4; ++dy)
                for (int dx = 0; dx <= 4; ++dx)
                    if (abs(dx - 2) + abs(dy - 2) == 3)
                        g()->setPixel(x0 + dx, y0 + dy, ledGlow);
            g()->setPixel(x0 + 2, y0 + 0, led);
            g()->setPixel(x0 + 1, y0 + 1, led);
            g()->setPixel(x0 + 2, y0 + 1, ledBright);
            g()->setPixel(x0 + 3, y0 + 1, led);
            g()->setPixel(x0 + 1, y0 + 2, led);
            g()->setPixel(x0 + 2, y0 + 2, ledBright);
            g()->setPixel(x0 + 3, y0 + 2, led);
            g()->setPixel(x0 + 1, y0 + 3, led);
            g()->setPixel(x0 + 2, y0 + 3, led);
            g()->setPixel(x0 + 3, y0 + 3, led);
        }
        else
        {
            CRGB glass(200, 200, 210);
            CRGB glassDim(120, 120, 130);
            g()->setPixel(x0 + 2, y0 + 0, glassDim);
            g()->setPixel(x0 + 1, y0 + 1, glassDim);
            g()->setPixel(x0 + 2, y0 + 1, glass);
            g()->setPixel(x0 + 3, y0 + 1, glassDim);
            g()->setPixel(x0 + 1, y0 + 2, glassDim);
            g()->setPixel(x0 + 2, y0 + 2, glass);
            g()->setPixel(x0 + 3, y0 + 2, glassDim);
            g()->setPixel(x0 + 1, y0 + 3, glassDim);
            g()->setPixel(x0 + 2, y0 + 3, glassDim);
            g()->setPixel(x0 + 3, y0 + 3, glassDim);
        }
    }

    void DrawCapacitor(int x0, int y0)
    {
        CRGB blue(40, 100, 220);
        CRGB blueHi(80, 160, 255);
        CRGB blueLo(20, 50, 120);
        CRGB metal(140, 140, 150);
        for (int dy = 1; dy <= 4; ++dy)
            for (int dx = 1; dx <= 5; ++dx)
                g()->setPixel(x0 + dx, y0 + dy, blue);
        g()->setPixel(x0 + 2, y0 + 2, blueHi);
        g()->setPixel(x0 + 2, y0 + 3, blueHi);
        for (int dx = 1; dx <= 5; ++dx)
        {
            g()->setPixel(x0 + dx, y0 + 0, blueLo);
            g()->setPixel(x0 + dx, y0 + 5, blueLo);
        }
        g()->setPixel(x0 + 5, y0 + 1, CRGB(200, 200, 220));
        g()->setPixel(x0 + 5, y0 + 2, CRGB(200, 200, 220));
        g()->setPixel(x0 + 2, y0 + 6, metal);
        g()->setPixel(x0 + 4, y0 + 6, metal);
    }

public:
    PatternManCaveClock()
        : EffectWithId<PatternManCaveClock>("Man Cave")
    {
    }

    PatternManCaveClock(const JsonObjectConst & jsonObject)
        : EffectWithId<PatternManCaveClock>(jsonObject)
    {
    }

    void Start() override {}

    void Draw() override
    {
        g()->Clear();

        const CRGB core(0, 230, 255);                  // inner letter: cyan
        CRGB outer(255, 0, 140);                       // outer letter: pink

        // Short neon flicker of the outer tubes every 7 seconds
        const uint32_t phase = millis() % 7000;
        if (phase < 60 || (phase > 140 && phase < 190))
            outer = CRGB(90, 0, 50);

        DrawWallAndSign(core, outer);

        time_t raw = time(nullptr);
        struct tm t{};
        localtime_r(&raw, &t);

        int tens, ones;
        HourDigits(t.tm_hour, tens, ones);
        int d0 = tens, d1 = ones, d2 = t.tm_min / 10, d3 = t.tm_min % 10;
        const bool blank = (d0 == BLANK_DIGIT);

        int clockW = blank ? 13 : 17;                  // actual drawn width
        if (!Is24Hour()) clockW += 9;
        int cx = (W - clockW) / 2;
        const int cy = CLOCK_Y;
        const CRGB dcol(0, 230, 255);             // same cyan as the letters

        // Dark plate so the time stays readable on the bricks
        for (int y = cy - 1; y <= cy + 5; ++y)
            for (int x = cx - 2; x <= cx + clockW + 1; ++x)
                g()->setPixel(x, y, CRGB(0, 0, 0));

        auto put = [&](int d) {
            if (d >= 0) DrawDigit3x5(cx, cy, d, dcol);
            cx += 4;
        };

        if (!blank) put(d0);
        put(d1);

        if ((millis() / 500) & 1)
        {
            g()->setPixel(cx, cy + 1, dcol);
            g()->setPixel(cx, cy + 3, dcol);
        }
        cx += 2;
        put(d2);
        put(d3);

        if (!Is24Hour())
        {
            static constexpr uint8_t A[5] = {0b010, 0b101, 0b111, 0b101, 0b101};
            static constexpr uint8_t P[5] = {0b110, 0b101, 0b110, 0b100, 0b100};
            static constexpr uint8_t M[5] = {0b101, 0b111, 0b101, 0b101, 0b101};
            const uint8_t * L = (t.tm_hour >= 12) ? P : A;
            const CRGB ac(255, 0, 140);             // same pink as the letters
            const int ax = cx + 1;
            for (int r = 0; r < 5; ++r)
                for (int c = 0; c < 3; ++c)
                {
                    if (L[r] & (0b100 >> c)) g()->setPixel(ax + c, cy + r, ac);
                    if (M[r] & (0b100 >> c)) g()->setPixel(ax + 4 + c, cy + r, ac);
                }
        }

        DrawLed(2, cy - 1, (millis() / 400) & 1);
        DrawCapacitor(W - 9, cy - 1);
    }
};
