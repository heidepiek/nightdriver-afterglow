#pragma once

#include "effectmanager.h"

// Falling snowflakes for a 2D LED matrix (e.g. Mesmerizer 64x32).
//
// Each snowflake falls from the top (y=0) to the bottom (y=MATRIX_HEIGHT-1)
// with a slight sinusoidal horizontal drift.  Small flakes are a single
// pixel; large flakes (25 % of spawns) draw a 5-pixel "+" cross for a
// chunkier look.  DimAll() each frame provides a soft fading trail.
//
// Contributed by Harrie (heidepiek).

class PatternSMSnow : public EffectWithId<PatternSMSnow>
{
  private:
    static constexpr size_t kMaxFlakes   = 60;
    static constexpr int    kAccumFrames = 10; // frames a flake rests at the bottom before resetting

    struct Snowflake
    {
        float   x = 0.0f;            // current X position (fractional for smooth horizontal drift)
        float   y = 0.0f;            // current Y position (fractional for smooth fall)
        float   speedY = 0.2f;       // fall rate in pixels per frame (0.15 - 0.45)
        float   driftPhase = 0.0f;   // current phase for sinusoidal horizontal sway (radians)
        float   driftSpeed = 0.04f;  // how quickly driftPhase advances each frame
        float   driftAmp   = 0.08f;  // peak horizontal drift in pixels per frame
        uint8_t brightness = 200;    // 160 - 255
        bool    large = false;       // true -> 5-pixel cross; false -> single pixel
        bool    resting = false;     // true while resting on the bottom row
        int     accumCounter = 0;    // frames spent resting at the bottom
    };

    std::array<Snowflake, kMaxFlakes> _flakes{};

    static void resetFlake(Snowflake& f)
    {
        // Stagger Y start positions so flakes don't all enter at once
        f.x            = static_cast<float>(random8(MATRIX_WIDTH));
        f.y            = -static_cast<float>(random8(MATRIX_HEIGHT));
        f.speedY       = 0.15f + (static_cast<float>(random8(100)) / 333.0f); // 0.15 - 0.45
        f.driftPhase   = static_cast<float>(random16(628)) / 100.0f;            // 0 - 2pi
        f.driftSpeed   = 0.03f + (static_cast<float>(random8(100)) / 1667.0f);  // 0.03 - 0.09 rad/frame
        f.driftAmp     = f.speedY * (0.2f + static_cast<float>(random8(100)) / 333.0f); // 20-50% of fall speed
        f.brightness   = random8(160, 255);
        f.large        = (random8(4) == 0);                                     // ~25 % large
        f.resting      = false;
        f.accumCounter = 0;
    }

    void addPixelIfValid(int x, int y, const CRGB& color) const
    {
        if (g()->isValidPixel(x, y))
            g()->leds[XY(x, y)] += color;
    }

    void drawFlake(const Snowflake& f) const
    {
        const int ix = static_cast<int>(f.x);
        const int iy = static_cast<int>(f.y);

        if (!g()->isValidPixel(ix, iy))
            return;

        // Pale ice-blue: hue~148, low saturation, variable brightness
        const CRGB color = CHSV(148, 60, f.brightness);

        g()->leds[XY(ix, iy)] += color;

        if (f.large)
        {
            addPixelIfValid(ix - 1, iy, color);
            addPixelIfValid(ix + 1, iy, color);
            addPixelIfValid(ix, iy - 1, color);
            addPixelIfValid(ix, iy + 1, color);
        }
    }

  public:
    PatternSMSnow() : EffectWithId<PatternSMSnow>("Snow") {}
    PatternSMSnow(const JsonObjectConst& jsonObject) : EffectWithId<PatternSMSnow>(jsonObject) {}

    void Start() override
    {
        g()->Clear();
        for (auto& f : _flakes)
            resetFlake(f);
    }

    void Draw() override
    {
        // Dim previous frame so flakes leave a short fading trail
        g()->DimAll(210);

        for (auto& f : _flakes)
        {
            // Skip flakes that haven't entered the top of the matrix yet
            if (f.y < 0.0f)
            {
                f.y += f.speedY;
                continue;
            }

            if (f.resting)
            {
                // Rest at the bottom row for kAccumFrames, then recycle
                if (++f.accumCounter >= kAccumFrames)
                    resetFlake(f);
                drawFlake(f);
                continue;
            }

            // Update horizontal drift
            f.driftPhase += f.driftSpeed;
            f.x          += std::sinf(f.driftPhase) * f.driftAmp;

            // Wrap X so flakes never disappear off the sides
            if (f.x < 0.0f)
                f.x += static_cast<float>(MATRIX_WIDTH);
            if (f.x >= static_cast<float>(MATRIX_WIDTH))
                f.x -= static_cast<float>(MATRIX_WIDTH);

            // Advance downward
            f.y += f.speedY;

            if (f.y >= static_cast<float>(MATRIX_HEIGHT))
            {
                f.y = static_cast<float>(MATRIX_HEIGHT - 1);
                f.resting = true;
                f.accumCounter = 1;
            }

            drawFlake(f);
        }
    }
};
