#pragma once

//+--------------------------------------------------------------------------
//
// File:        PatternClock.h
//
// NightDriverStrip - (c) 2018 Plummer's Software LLC.  All Rights Reserved.
//
// This file is part of the NightDriver software project.
//
//    NightDriver is free software: you can redistribute it and/or modify
//    it under the terms of the GNU General Public License as published by
//    the Free Software Foundation, either version 3 of the License, or
//    (at your option) any later version.
//
//    NightDriver is distributed in the hope that it will be useful,
//    but WITHOUT ANY WARRANTY; without even the implied warranty of
//    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//    GNU General Public License for more details.
//
//    You should have received a copy of the GNU General Public License
//    along with Nightdriver.  It is normally found in copying.txt
//    If not, see <https://www.gnu.org/licenses/>.
//
// Description:
//
//   Effect code to draw an analog clock
//
// History:     Aug-01-2022         Davepl      For David S.
//
//---------------------------------------------------------------------------



// Description:
//
// This file defines the PatternClock class, a subclass of LEDStripEffect.
// The class is designed to render a clock effect on an LED matrix. It
// includes functionality to display time with hour, minute, and second
// hands, along with tick marks for each hour. The clock's appearance and
// behavior are customizable through various methods.

#include <chrono>
#include <ctime>

class PatternClock : public EffectWithId<PatternClock>
{
  public:

    static constexpr float kRadToDeg = 57.29577951f;

    PatternClock() : EffectWithId<PatternClock>("Clock") {}
    PatternClock(const JsonObjectConst& jsonObject) : EffectWithId<PatternClock>(jsonObject) {}

    bool RequiresDoubleBuffering() const override
    {
        return false;
    }

    virtual size_t DesiredFramesPerSecond() const override
    {
        return 60;
    }

    void Draw() override
    {
        // Get the hours, minutes, seconds, and sub-second sixtieths from a single clock read
        const auto now = std::chrono::system_clock::now();
        const auto sinceEpoch = now.time_since_epoch();
        const auto currentSeconds = std::chrono::duration_cast<std::chrono::seconds>(sinceEpoch);
        const auto subSecondUs = std::chrono::duration_cast<std::chrono::microseconds>(sinceEpoch - currentSeconds).count();
        const time_t currentTime = static_cast<time_t>(currentSeconds.count());

        struct tm localTime{};
        localtime_r(&currentTime, &localTime);
        auto hours   = localTime.tm_hour;
        auto minutes = localTime.tm_min;
        auto seconds = localTime.tm_sec;
        auto sixtieths = subSecondUs * 60 / 1000000;

        // Size the clock to the shorter matrix dimension so both rings fit without edge clipping
        constexpr int minDim      = (MATRIX_WIDTH < MATRIX_HEIGHT) ? MATRIX_WIDTH : MATRIX_HEIGHT;
        constexpr int centerX     = MATRIX_WIDTH / 2;
        constexpr int centerY     = MATRIX_HEIGHT / 2;
        constexpr int outerRadius = minDim / 2 - 1;
        constexpr int faceRadius  = outerRadius - 1;

        g()->Clear();
        g()->DrawSafeCircle(centerX, centerY, 1, CRGB::Blue);

        // Draw the hour ticks inside the clock face every 30 degrees

        for (int z = 0; z < 360; z = z + 30)
        {
            // Begin at 0° and stop before 360°
            float angle = z / kRadToDeg; // Convert degrees to radians
            int x2 = centerX + static_cast<int>(roundf(sinf(angle) * (faceRadius - 4)));
            int y2 = centerY - static_cast<int>(roundf(cosf(angle) * (faceRadius - 4)));
            int x3 = centerX + static_cast<int>(roundf(sinf(angle) * (faceRadius - 1)));
            int y3 = centerY - static_cast<int>(roundf(cosf(angle) * (faceRadius - 1)));
            g()->drawLine(x2, y2, x3, y3, CRGB::Red);
        }

        g()->DrawSafeCircle(centerX, centerY, faceRadius, CRGB::Blue);
        g()->DrawSafeCircle(centerX, centerY, outerRadius, CRGB::Green);

        // Draw the second hand

        float angle = (seconds * 6) / kRadToDeg; // Convert degrees to radians
        int x3 = centerX + static_cast<int>(roundf(sinf(angle) * (faceRadius - 2)));
        int y3 = centerY - static_cast<int>(roundf(cosf(angle) * (faceRadius - 2)));
        g()->drawLine(centerX, centerY, x3, y3, CRGB::White);

        // Draw the minute hand

        angle = (minutes * 6) / kRadToDeg; // Convert degrees to radians
        x3 = centerX + static_cast<int>(roundf(sinf(angle) * (faceRadius - 3)));
        y3 = centerY - static_cast<int>(roundf(cosf(angle) * (faceRadius - 3)));
        g()->drawLine(centerX, centerY, x3, y3, CRGB::Yellow);

        // Draw the hour hand

        angle = (hours * 30 + int((minutes / 12) * 6)) / kRadToDeg; // Convert degrees to radians
        x3 = centerX + static_cast<int>(roundf(sinf(angle) * (faceRadius / 2.0f)));
        y3 = centerY - static_cast<int>(roundf(cosf(angle) * (faceRadius / 2.0f)));
        g()->drawLine(centerX, centerY, x3, y3, CRGB::Yellow);

        // Draw the sixtieths pixel

        angle = (sixtieths * 6) / kRadToDeg; // Convert degrees to radians
        int x2 = centerX + static_cast<int>(roundf(sinf(angle) * (faceRadius - 1)));
        int y2 = centerY - static_cast<int>(roundf(cosf(angle) * (faceRadius - 1)));
        x3 = centerX + static_cast<int>(roundf(sinf(angle) * faceRadius));
        y3 = centerY - static_cast<int>(roundf(cosf(angle) * faceRadius));
        g()->drawLine(x2, y2, x3, y3, CRGB::White);

    }
};

