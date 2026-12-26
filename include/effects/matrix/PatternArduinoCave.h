#pragma once
// ARDUINO CAVE warning sign, HUB75 64x32 / 64x64

#include "effectmanager.h"
#include <algorithm>
#include <cstring>

class PatternArduinoCave : public EffectWithId<PatternArduinoCave>
{
private:
    static constexpr int W = MATRIX_WIDTH;
    static constexpr int H = MATRIX_HEIGHT;
    static constexpr bool TALL = H >= 64;

    uint32_t _start = 0;                  // moment the effect came on screen

    void Px(int x, int y, CRGB c)
    {
        if (x >= 0 && x < W && y >= 0 && y < H) g()->setPixel(x, y, c);
    }

    static const uint8_t * Big(char ch)    // 5x7 font
    {
        static constexpr uint8_t F[15][7] = {
            {16,16,16,16,16,16,31}, {31,16,16,30,16,16,31}, {31,4,4,4,4,4,4},
            {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16}, {14,17,17,31,17,17,17},
            {30,17,17,30,20,18,17}, {30,17,17,17,17,17,30}, {17,17,17,17,17,17,14},
            {31,4,4,4,4,4,31},      {17,25,25,21,19,19,17}, {14,17,16,16,16,17,14},
            {17,17,17,17,17,10,4}, {17,17,17,21,21,27,17}, {14,17,16,23,17,17,14}};
        const char * set = "LETOPARDUINCVWG";
        const char * p = strchr(set, ch);
        return p ? F[p - set] : nullptr;
    }

    static uint16_t Small(char ch)         // 3x5 font
    {
        static constexpr uint16_t F[22] = {
            0b101101110101101, 0b111101101101111, 0b101101101101111, 0b110101101101110,
            0b110101110101110, 0b111010010010111, 0b111100111100111, 0b110101110101101,
            0b101101111111101, 0b010101111101101, 0b101111111101101, 0b101101101101010,
            0b111100111001111, 0b111010010010010, 0b111100101101111, 0b110101101101101,
            0b111001010100111, 0b000000000010100, 0b101101111101101, 0b100100100100111, 0b111100100100111, 0b010010010000010};
        const char * set = "KOUDBIERWAMVSTGNZ,HLC!";
        const char * p = strchr(set, ch);
        return (ch && p) ? F[p - set] : 0;
    }

    void BigText(const char * s, int y0, int sy, CRGB col)
    {
        int width = -1;
        for (const char * p = s; *p; ++p) width += (*p == ' ') ? 4 : 6;
        int x = (W - width) / 2;
        for (; *s; ++s)
        {
            if (const uint8_t * f = Big(*s))
                for (int r = 0; r < 7 * sy; ++r)
                    for (int c = 0; c < 5; ++c)
                        if (f[r / sy] & (16 >> c)) Px(x + c, y0 + r, col);
            x += (*s == ' ') ? 4 : 6;
        }
    }

    // 5 pixel high version of WARNING, so the 64x32 keeps space between lines
    void SlimWarning(int y0, CRGB col)
    {
        static constexpr int ROW[5] = {0, 2, 3, 5, 6};
        int x = 11;
        for (const char * s = "WARNING"; *s; ++s)
        {
            if (const uint8_t * f = Big(*s))
                for (int r = 0; r < 5; ++r)
                    for (int c = 0; c < 5; ++c)
                        if (f[ROW[r]] & (16 >> c)) Px(x + c, y0 + r, col);
            x += (*s == ' ') ? 4 : 6;
        }
    }

    void Scroll(const char * s, int y0, CRGB col, uint32_t t)
    {
        int x = W - (int)(t / 80);
        for (; *s; ++s, x += 4)
        {
            const uint16_t bits = Small(*s);
            for (int i = 0; i < 15; ++i)
            {
                const int px = x + i % 3;
                if (px >= 3 && px < W - 3 && (bits & (1 << (14 - i)))) Px(px, y0 + i / 3, col);
            }
        }
    }

    void CenterSmall(const char * s, int y0, CRGB col)
    {
        int x = (W - ((int)strlen(s) * 4 - 1)) / 2;
        for (; *s; ++s, x += 4)
        {
            const uint16_t bits = Small(*s);
            for (int i = 0; i < 15; ++i)
                if (bits & (1 << (14 - i))) Px(x + i % 3, y0 + i / 3, col);
        }
    }

    // First the scrolling line, then the blinking warning, and repeat
    void BottomLine()
    {
        static constexpr const char * MSG = "TINKERING WITH ELECTRONICS";
        const uint32_t scrollMs = (strlen(MSG) * 4 + W) * 80;
        const uint32_t blinkMs = 6 * 600;              // 6 blinks of 0.6 s
        const uint32_t t = (millis() - _start) % (scrollMs + blinkMs);

        if (t < scrollMs)
        {
            Scroll(MSG, TALL ? 53 : 25, CRGB(255, 60, 160), t);
            return;
        }

        const uint32_t b = t - scrollMs;
        if (b % 600 >= 400) return;                    // off part of a blink
        const CRGB red(255, 30, 0);
        if (TALL)
        {
            CenterSmall("NO DUMMIES", 48, red);
            CenterSmall("ALLOWED!!", 55, red);
        }
        else
        {
            CenterSmall(b < blinkMs / 2 ? "NO DUMMIES" : "ALLOWED!!", 25, red);
        }
    }

    // Yellow/black stripes, 2 pixels wide, moving clockwise
    void HazardBorder()
    {
        const int shift = (millis() / 120) % 8;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                const int d = std::min(std::min(x, W - 1 - x), std::min(y, H - 1 - y));
                if (d > 1) continue;
                int p;
                if (y == d)              p = x;
                else if (x == W - 1 - d) p = W + y;
                else if (y == H - 1 - d) p = W + H + (W - 1 - x);
                else                     p = 2 * W + H + (H - 1 - y);
                const bool yellow = ((p + d - shift + 8) % 8) < 4;
                Px(x, y, yellow ? CRGB(255, 190, 0) : CRGB(0, 0, 0));
            }
    }

    void Beacon(int x, int y)              // 7x7 flashing light
    {
        const bool on = (millis() / 350) & 1;
        const CRGB lamp = on ? CRGB(255, 110, 0) : CRGB(80, 30, 0);
        for (int r = 1; r < 5; ++r)
            for (int c = 1; c < 6; ++c)
                if (!(r == 1 && (c == 1 || c == 5))) Px(x + c, y + r, lamp);
        for (int c = 0; c < 7; ++c) Px(x + c, y + 5, CRGB(110, 110, 120));
        for (int c = 0; c < 7; ++c) Px(x + c, y + 6, CRGB(60, 60, 70));
        if (on)
        {
            Px(x + 3, y - 1, lamp); Px(x - 1, y + 2, lamp); Px(x + 7, y + 2, lamp);
        }
    }

    void Beer(int x, int y)                // mug with foam and a rising bubble
    {
        for (int r = 2; r < 7; ++r)
            for (int c = 0; c < 5; ++c) Px(x + c, y + r, CRGB(230, 140, 0));
        for (int c = 0; c < 5; ++c) Px(x + c, y + 1, CRGB(255, 255, 230));
        Px(x + 1, y, CRGB(255, 255, 230)); Px(x + 3, y, CRGB(255, 255, 230));
        const CRGB glass(130, 150, 170);
        Px(x + 5, y + 3, glass); Px(x + 6, y + 4, glass); Px(x + 5, y + 5, glass);
        Px(x + 2, y + 6 - (millis() / 250) % 5, CRGB(255, 230, 120));
    }

public:
    PatternArduinoCave() : EffectWithId<PatternArduinoCave>("Arduino Cave") {}
    PatternArduinoCave(const JsonObjectConst & json) : EffectWithId<PatternArduinoCave>(json) {}

    void Start() override
    {
        _start = millis();
    }

    void Draw() override
    {
        g()->Clear();
        HazardBorder();

        const CRGB teal(0, 220, 200), white(255, 255, 255);
        const int sy = TALL ? 2 : 1;
        const int nameY = TALL ? 15 : 9;
        const int caveY = TALL ? 32 : 17;

        const CRGB red(255, 30, 0);
        if (TALL) BigText("WARNING", 5, 1, red);
        else      SlimWarning(3, red);
        BigText("ARDUINO", nameY, sy, teal);
        BigText("CAVE", caveY, sy, white);

        const int iconY = caveY + (TALL ? 4 : 0);
        Beacon(8, iconY);
        Beer(49, iconY);

        BottomLine();
    }
};
