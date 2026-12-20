#pragma once


//+--------------------------------------------------------------------------
//
// File:        PatternWeather.h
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
//
// Description:
//
//   Gets the weather for a given zip code
//
// History:     Jun-25-202          Davepl          Adapted from own code
//              Nov-15-2023         mggates         Updated to use better weather icons
//
//---------------------------------------------------------------------------

#ifndef PatternWeather_H
#define PatternWeather_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <HTTPClient.h>
#include <map>
#include <mutex>
#include <thread>
#include <UrlEncode.h>

#include "effects.h"

#include "systemcontainer.h"
#include "TJpg_Decoder.h"

#include "types.h"

// Use centralized Apple5x7 font across all targets
extern const GFXfont Apple5x7 PROGMEM;

static constexpr auto WEATHER_INTERVAL = std::chrono::seconds(600);
static constexpr uint32_t WEATHER_CHECK_WIFI_WAIT = 5000;

extern const uint8_t brokenclouds_start[]           asm("_binary_assets_bmp_brokenclouds_jpg_start");
extern const uint8_t brokenclouds_end[]             asm("_binary_assets_bmp_brokenclouds_jpg_end");
extern const uint8_t brokenclouds_night_start[]     asm("_binary_assets_bmp_brokencloudsnight_jpg_start");
extern const uint8_t brokenclouds_night_end[]       asm("_binary_assets_bmp_brokencloudsnight_jpg_end");
extern const uint8_t clearsky_start[]               asm("_binary_assets_bmp_clearsky_jpg_start");
extern const uint8_t clearsky_end[]                 asm("_binary_assets_bmp_clearsky_jpg_end");
extern const uint8_t clearsky_night_start[]         asm("_binary_assets_bmp_clearnight_jpg_start");
extern const uint8_t clearsky_night_end[]           asm("_binary_assets_bmp_clearnight_jpg_end");
extern const uint8_t fewclouds_start[]              asm("_binary_assets_bmp_fewclouds_jpg_start");
extern const uint8_t fewclouds_end[]                asm("_binary_assets_bmp_fewclouds_jpg_end");
extern const uint8_t fewclouds_night_start[]        asm("_binary_assets_bmp_fewcloudsnight_jpg_start");
extern const uint8_t fewclouds_night_end[]          asm("_binary_assets_bmp_fewcloudsnight_jpg_end");
extern const uint8_t mist_start[]                   asm("_binary_assets_bmp_mist_jpg_start");
extern const uint8_t mist_end[]                     asm("_binary_assets_bmp_mist_jpg_end");
extern const uint8_t mist_night_start[]             asm("_binary_assets_bmp_mistnight_jpg_start");
extern const uint8_t mist_night_end[]               asm("_binary_assets_bmp_mistnight_jpg_end");
extern const uint8_t rain_start[]                   asm("_binary_assets_bmp_rain_jpg_start");
extern const uint8_t rain_end[]                     asm("_binary_assets_bmp_rain_jpg_end");
extern const uint8_t rain_night_start[]             asm("_binary_assets_bmp_rainnight_jpg_start");
extern const uint8_t rain_night_end[]               asm("_binary_assets_bmp_rainnight_jpg_end");
extern const uint8_t scatteredclouds_start[]        asm("_binary_assets_bmp_scatteredclouds_jpg_start");
extern const uint8_t scatteredclouds_end[]          asm("_binary_assets_bmp_scatteredclouds_jpg_end");
extern const uint8_t scatteredclouds_night_start[]  asm("_binary_assets_bmp_scatteredcloudsnight_jpg_start");
extern const uint8_t scatteredclouds_night_end[]    asm("_binary_assets_bmp_scatteredcloudsnight_jpg_end");
extern const uint8_t showerrain_start[]             asm("_binary_assets_bmp_showerrain_jpg_start");
extern const uint8_t showerrain_end[]               asm("_binary_assets_bmp_showerrain_jpg_end");
extern const uint8_t showerrain_night_start[]       asm("_binary_assets_bmp_showerrainnight_jpg_start");
extern const uint8_t showerrain_night_end[]         asm("_binary_assets_bmp_showerrainnight_jpg_end");
extern const uint8_t snow_start[]                   asm("_binary_assets_bmp_snow_jpg_start");
extern const uint8_t snow_end[]                     asm("_binary_assets_bmp_snow_jpg_end");
extern const uint8_t snow_night_start[]             asm("_binary_assets_bmp_snownight_jpg_start");
extern const uint8_t snow_night_end[]               asm("_binary_assets_bmp_snownight_jpg_end");
extern const uint8_t thunderstorm_start[]           asm("_binary_assets_bmp_thunderstorm_jpg_start");
extern const uint8_t thunderstorm_end[]             asm("_binary_assets_bmp_thunderstorm_jpg_end");
extern const uint8_t thunderstorm_night_start[]     asm("_binary_assets_bmp_thunderstormnight_jpg_start");
extern const uint8_t thunderstorm_night_end[]       asm("_binary_assets_bmp_thunderstormnight_jpg_end");
static constexpr std::array pszDaysOfWeek = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };

static const std::map<const String, EmbeddedFile, std::less<const String>>& GetWeatherIcons()
{
    static const std::map<const String, EmbeddedFile, std::less<const String>> weatherIcons =
    {
        { "01d", EmbeddedFile(clearsky_start, clearsky_end) },
        { "02d", EmbeddedFile(fewclouds_start, fewclouds_end) },
        { "03d", EmbeddedFile(scatteredclouds_start, scatteredclouds_end) },
        { "04d", EmbeddedFile(brokenclouds_start, brokenclouds_end) },
        { "09d", EmbeddedFile(showerrain_start, showerrain_end) },
        { "10d", EmbeddedFile(rain_start, rain_end) },
        { "11d", EmbeddedFile(thunderstorm_start, thunderstorm_end) },
        { "13d", EmbeddedFile(snow_start, snow_end) },
        { "50d", EmbeddedFile(mist_start, mist_end) },
        { "01n", EmbeddedFile(clearsky_night_start, clearsky_night_end) },
        { "02n", EmbeddedFile(fewclouds_night_start, fewclouds_night_end) },
        { "03n", EmbeddedFile(scatteredclouds_night_start, scatteredclouds_night_end) },
        { "04n", EmbeddedFile(brokenclouds_night_start, brokenclouds_night_end) },
        { "09n", EmbeddedFile(showerrain_night_start, showerrain_night_end) },
        { "10n", EmbeddedFile(rain_night_start, rain_night_end) },
        { "11n", EmbeddedFile(thunderstorm_night_start, thunderstorm_night_end) },
        { "13n", EmbeddedFile(snow_night_start, snow_night_end) },
        { "50n", EmbeddedFile(mist_night_start, mist_night_end) }
    };
    return weatherIcons;
}

/**
 * @brief This class implements the Weather Data effect
 *
 */

class PatternWeather : public EffectWithId<PatternWeather>
{
  private:

    String strLocationName    = "";
    String strLocation        = "";
    String strCountryCode     = "";
    String strLatitude        = "0.0";
    String strLongitude       = "0.0";
    int    dayOfWeek          = 0;
    String iconToday          = "";
    String iconTomorrow       = "";
    const EmbeddedFile* iconTodayFile    = nullptr;
    const EmbeddedFile* iconTomorrowFile = nullptr;
    float  temperature        = 0.0f;
    bool   temperatureIsCelsius = false;
    float  highToday          = 0.0f;
    float  loToday            = 0.0f;
    float  highTomorrow       = 0.0f;
    float  loTomorrow         = 0.0f;

    bool   dataReady          = false;
    size_t readerIndex        = SIZE_MAX;
    std::chrono::system_clock::time_point latestUpdate = std::chrono::system_clock::from_time_t(0);

    // Animation state (drawn on render thread only)
    uint32_t _animFrame = 0;
    int16_t  _scrollPos = 0;

    mutable std::mutex                  _dataMutex;
    std::atomic<bool>                   _isFetching{false};
    std::shared_ptr<std::atomic<bool>>  _isAlive = std::make_shared<std::atomic<bool>>(true);

    /**
     * @brief Should this effect show its title.
     * The weather is obviously weather, and we don't want text overlaid on top of our text
     *
     * @return bool - false No title rquired
     */
    virtual bool ShouldShowTitle() const
    {
        return false;
    }

    /**
     * @brief How many frames per second does this effect want
     *
     * @return size_t - 25 FPS
     */
    size_t DesiredFramesPerSecond() const override
    {
        return 25;
    }

    /**
     * @brief Does this effect requre double buffering support
     *
     * @return bool - false No double buffering needed
     */
    bool RequiresDoubleBuffering() const override
    {
        return false;
    }

    /**
     * @brief Convert Kelvin to Farenheit
     *
     * @param K  Temperature in Kelvin
     * @return float - Farenheit temperature
     */
    static inline float KelvinToFarenheit(float K)
    {
        return (K - 273.15f) * 9.0f/5.0f + 32.0f;
    }

    /**
     * @brief Convert Kelvin to Celsius
     *
     * @param K Temperature in Kelvin
     * @return float - Celsius temperature
     */
    static inline float KelvinToCelsius(float K)
    {
        return K - 273.15f;
    }

    /**
     * @brief Convert Kelvin temperature to local units
     * based on the device configuration flag Use Celsius
     *
     * @param K Temperature in Kelvin
     * @return float - temperature in selected units
     */
    static inline float KelvinToLocal(float K)
    {
        if (g_ptrSystem->GetDeviceConfig().UseCelsius())
            return KelvinToCelsius(K);
        else
            return KelvinToFarenheit(K);
    }

    /**
     * @brief Update the latitude and longitude for the
     * selected city or zip code from the device configuration
     *
     * @return bool - true if the lat/log location is updated
     */
    bool updateCoordinates()
    {
        HTTPClient http;
        String url;

        if (!HasLocationChanged())
            return false;

        const String configLocation = g_ptrSystem->GetDeviceConfig().GetLocation();
        const String configCountryCode = g_ptrSystem->GetDeviceConfig().GetCountryCode();
        const bool configLocationIsZip = g_ptrSystem->GetDeviceConfig().IsLocationZip();

        if (configLocationIsZip)
            url = "http://api.openweathermap.org/geo/1.0/zip"
                "?zip=" + urlEncode(configLocation) + "," + urlEncode(configCountryCode) + "&appid=" + urlEncode(g_ptrSystem->GetDeviceConfig().GetOpenWeatherAPIKey());
        else
            url = "http://api.openweathermap.org/geo/1.0/direct"
                "?q=" + urlEncode(configLocation) + "," + urlEncode(configCountryCode) + "&limit=1&appid=" + urlEncode(g_ptrSystem->GetDeviceConfig().GetOpenWeatherAPIKey());

        http.begin(url);
        int httpResponseCode = http.GET();

        if (httpResponseCode <= 0)
        {
            debugE("Error fetching coordinates for location: %s", configLocation.c_str());
            http.end();
            return false;
        }

        auto doc = CreateJsonDocument();
        deserializeJson(doc, http.getString());
        JsonObject coordinates = configLocationIsZip ? doc.as<JsonObject>() : doc[0].as<JsonObject>();

        String lat = coordinates["lat"].as<String>();
        String lon = coordinates["lon"].as<String>();

        http.end();

        {
            std::lock_guard<std::mutex> lock(_dataMutex);
            strLatitude = lat;
            strLongitude = lon;
            strLocation = configLocation;
            strCountryCode = configCountryCode;
        }

        return true;
    }

    /**
     * @brief Get the forcast for Tomorrow from the API
     *
     * Tommorow's expected high and low temperatures,
     * and an icon for tomorrow's weather forcast
     *
     * @param highTemp address to store the high temperature
     * @param lowTemp address to store the low temperature
     * @return bool - true if valid weather data retrieved
     */
    bool getTomorrowTemps(float& highTemp, float& lowTemp)
    {
        HTTPClient http;
        String lat, lon, loc, country;
        {
            std::lock_guard<std::mutex> lock(_dataMutex);
            lat = strLatitude;
            lon = strLongitude;
            loc = strLocation;
            country = strCountryCode;
        }

        String url = "http://api.openweathermap.org/data/2.5/forecast"
            "?lat=" + lat + "&lon=" + lon + "&cnt=16&appid=" + urlEncode(g_ptrSystem->GetDeviceConfig().GetOpenWeatherAPIKey());
        http.begin(url);
        int httpResponseCode = http.GET();

        if (httpResponseCode > 0)
        {
            // Needs to be this large to process all the returned JSON
            auto doc = CreateJsonDocument();
            deserializeJson(doc, http.getString());
            JsonArray list = doc["list"];

            // Get tomorrow's date
            auto tomorrow = std::chrono::system_clock::now() + std::chrono::hours(24);
            auto tomorrowTime = std::chrono::system_clock::to_time_t(tomorrow);
            auto tomorrowLocal = localtime(&tomorrowTime);
            char dateStr[11];
            strftime(dateStr, sizeof(dateStr), "%Y-%m-%d", tomorrowLocal);

            float dailyMinimum = 999.0;
            float dailyMaximum = 0.0;
            int slot = 0;

            String newIconTomorrow = "";
            const EmbeddedFile* newIconTomorrowFile = nullptr;

            // Look for the temperature data for tomorrow
            for (size_t i = 0; i < list.size(); ++i)
            {
                JsonObject entry = list[i];

                // convert the entry UTC to localtime
                time_t entryTime = entry["dt"];
                tm* entryLocal = localtime(&entryTime);
                char entryStr[11];
                strftime(entryStr, sizeof(entryStr), "%Y-%m-%d", entryLocal);

                // if it is tomorrow then figure out the min and max and get the icon
                if (strcmp(dateStr, entryStr) == 0)
                {
                    slot++;
                    JsonObject main = entry["main"];

                    // Identify the maximum of the 3 hour maximum temperature
                    float entryMaximum = main["temp_max"];
                    dailyMaximum = std::max(dailyMaximum, entryMaximum);

                    // Identify the minimum of the 3 hour mimimum temperatures
                    float entryMinimum = main["temp_min"];
                    if (entryMinimum > 0)
                        dailyMinimum = std::min(dailyMinimum, entryMinimum);

                    // Use the noon slot for the icon
                    if (slot == 4)
                    {
                        newIconTomorrow = entry["weather"][0]["icon"].as<String>();
                        auto dictEntry = GetWeatherIcons().find(newIconTomorrow);
                        newIconTomorrowFile = (dictEntry != GetWeatherIcons().end()) ? &dictEntry->second : nullptr;
                    }
                }
            }

            highTemp        = KelvinToLocal(dailyMaximum);
            lowTemp         = KelvinToLocal(dailyMinimum);

            {
                std::lock_guard<std::mutex> lock(_dataMutex);
                iconTomorrow = newIconTomorrow;
                iconTomorrowFile = newIconTomorrowFile;
            }

            debugI("Got tomorrow's temps: Lo %d, Hi %d, Icon %s", (int)lowTemp, (int)highTemp, newIconTomorrow.c_str());

            http.end();
            return true;
        }
        else
        {
            debugE("Error fetching forecast data for location: %s in country: %s", loc.c_str(), country.c_str());
            http.end();
            return false;
        }
    }

    /**
     * @brief Get the Weather Data from the API
     *
     * Current temperature, expected high and low temperatures,
     * and an icon for the current weather
     *
     * @return bool - true if valid weather data retrieved
     */
    bool getWeatherData()
    {
        HTTPClient http;
        String lat, lon, loc, country;
        {
            std::lock_guard<std::mutex> lock(_dataMutex);
            lat = strLatitude;
            lon = strLongitude;
            loc = strLocation;
            country = strCountryCode;
        }

        String url = "http://api.openweathermap.org/data/2.5/weather"
            "?lat=" + lat + "&lon=" + lon + "&appid=" + urlEncode(g_ptrSystem->GetDeviceConfig().GetOpenWeatherAPIKey());
        http.begin(url);
        int httpResponseCode = http.GET();
        if (httpResponseCode > 0)
        {
            auto jsonDoc = CreateJsonDocument();
            deserializeJson(jsonDoc, http.getString());

            const bool useCelsius = g_ptrSystem->GetDeviceConfig().UseCelsius();
            const float rawTemp = jsonDoc["main"]["temp"];
            const float rawHigh = jsonDoc["main"]["temp_max"];
            const float rawLo   = jsonDoc["main"]["temp_min"];
            float newTemp = useCelsius ? KelvinToCelsius(rawTemp) : KelvinToFarenheit(rawTemp);
            float newHigh = useCelsius ? KelvinToCelsius(rawHigh) : KelvinToFarenheit(rawHigh);
            float newLo   = useCelsius ? KelvinToCelsius(rawLo)   : KelvinToFarenheit(rawLo);

            String newIconToday = jsonDoc["weather"][0]["icon"].as<String>();
            auto dictEntry = GetWeatherIcons().find(newIconToday);
            const EmbeddedFile* newIconFile = (dictEntry != GetWeatherIcons().end()) ? &dictEntry->second : nullptr;
            const char * pszName = jsonDoc["name"];

            {
                std::lock_guard<std::mutex> lock(_dataMutex);
                iconToday = newIconToday;
                iconTodayFile = newIconFile;
                temperature = newTemp;
                temperatureIsCelsius = useCelsius;
                highToday   = newHigh;
                loToday     = newLo;
                if (0 < jsonDoc["main"]["temp"])
                    dataReady = true;
                if (pszName)
                    strLocationName = pszName;
            }

            debugI("Got today's temps: Now %d Lo %d, Hi %d, Icon %s", (int)newTemp, (int)newLo, (int)newHigh, newIconToday.c_str());

            http.end();
            return true;
        }
        else
        {
            debugE("Error fetching Weather data for location: %s in country: %s", loc.c_str(), country.c_str());
            http.end();
            return false;
        }
    }

    /**
     * @brief Hook called from the Network Reader Thread
     * This drives the collection of the weather data.
     *
     */
    void DoUpdateWeather()
    {
        if (!nd_network::IsNetworkConnected())
        {
            debugW("WiFi not connected, skipping Weather update.");
            return;
        }

        std::shared_ptr<std::atomic<bool>> isAlive = _isAlive;

        // Only try to update if we have an API Key
        if (!g_ptrSystem->GetDeviceConfig().GetOpenWeatherAPIKey().isEmpty())
        {
            if (!*isAlive) return;
            updateCoordinates();

            if (!*isAlive) return;
            float hiTom = 0.0f;
            float loTom = 0.0f;
            if (getWeatherData())
            {
                if (!*isAlive) return;
                if (getTomorrowTemps(hiTom, loTom))
                {
                    if (!*isAlive) return;
                    std::lock_guard<std::mutex> lock(_dataMutex);
                    highTomorrow = hiTom;
                    loTomorrow   = loTom;
                }
            }
        }
    }

    void UpdateWeather()
    {
        if (_isFetching.exchange(true))
        {
            debugI("Weather update already in progress, skipping.");
            return;
        }

        debugI("Starting async update of weather...");

        struct FetchParams
        {
            PatternWeather* self;
            std::shared_ptr<std::atomic<bool>> isAlive;
        };

        auto params = std::make_unique<FetchParams>(FetchParams{this, _isAlive});

        TaskHandle_t taskHandle = nullptr;
        BaseType_t result = xTaskCreatePinnedToCore(
            [](void* arg) {
                {
                    auto p = std::unique_ptr<FetchParams>(static_cast<FetchParams*>(arg));
                    std::shared_ptr<std::atomic<bool>> isAlive = p->isAlive;
                    PatternWeather* self = p->self;

                    if (*isAlive)
                    {
                        self->DoUpdateWeather();
                    }
                    self->_isFetching = false;
                }
                vTaskDelete(NULL);
            },
            "WeatherFetchTask",
            8192,
            params.get(),
            1, // low priority background task
            &taskHandle,
            1  // app core
        );

        if (result == pdPASS)
        {
            params.release(); // Task took ownership
        }
        else
        {
            _isFetching = false;
            debugE("Failed to create WeatherFetchTask");
        }
    }

    /**
     * @brief Determine if the device configuration has changed the
     * location selection
     *
     * @return bool - true if the location has changed
     */
    bool HasLocationChanged() const
    {
        std::lock_guard<std::mutex> lock(_dataMutex);
        bool locationChanged = g_ptrSystem->GetDeviceConfig().GetLocation() != strLocation;
        bool countryChanged = g_ptrSystem->GetDeviceConfig().GetCountryCode() != strCountryCode;

        return locationChanged || countryChanged;
    }

public:

    /**
     * @brief Construct a new Pattern Weather object
     *
     */
    PatternWeather() : EffectWithId<PatternWeather>("Weather") {}

    /**
     * @brief Construct a new Pattern Weather object
     *
     * @param jsonObject Configuration JSON Object
     */
    PatternWeather(const JsonObjectConst&  jsonObject) : EffectWithId<PatternWeather>(jsonObject) {}

    /**
     * @brief Destroy the Pattern Weather object
     * Cancel the Network Reader thread for this index
     */
    ~PatternWeather()
    {
        *_isAlive = false;
        g_ptrSystem->GetNetworkReader().CancelReader(readerIndex);
        while (_isFetching)
        {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }

    /**
     * @brief
     *
     * @param gfx Graphic Base engine
     * @return bool - true if successfully initialized
     */
    bool Init(std::vector<std::shared_ptr<GFXBase>>& gfx) override
    {
        if (!LEDStripEffect::Init(gfx))
            return false;

        // Register a Network Reader task with no interval.  Will manually flag in Draw()
        readerIndex = g_ptrSystem->GetNetworkReader().RegisterReader([this] { UpdateWeather(); });

        return true;
    }

    // Map a temperature to a hue-based color: cold=blue -> mild=green -> warm=orange -> hot=red
    static CRGB tempToColor(float temp, bool isCelsius)
    {
        if (temp < (isCelsius ?  0.0f : 32.0f)) return CRGB( 80,  80, 255);  // freezing - blue
        if (temp < (isCelsius ? 10.0f : 50.0f)) return CRGB(  0, 180, 255);  // cold     - cyan
        if (temp < (isCelsius ? 18.0f : 65.0f)) return CRGB(  0, 230, 120);  // mild     - green
        if (temp < (isCelsius ? 27.0f : 80.0f)) return CRGB(255, 220,   0);  // warm     - yellow
        if (temp < (isCelsius ? 35.0f : 95.0f)) return CRGB(255, 120,   0);  // hot      - orange
        return                                         CRGB(255,  30,   0);  // very hot - red
    }

    // Draw a weather-condition animation overlaid on one icon panel.
    void drawWeatherAnimation(int16_t startX, int16_t startY, int16_t w, int16_t h, const String& icon) const
    {
        if (w <= 0 || h <= 0 || icon.length() < 2)
            return;

        const String cond     = icon.substring(0, 2);
        const int16_t endX    = startX + w;
        const int16_t endY    = startY + h;
        const bool isNight    = (icon.length() > 2 && icon[2] == 'n');

        auto addPixel = [&](int16_t x, int16_t y, const CRGB& color)
        {
            if (x >= startX && x < endX && y >= startY && y < endY && g()->isValidPixel(x, y))
                g()->leds[XY(x, y)] += color;
        };

        if (cond == "09" || cond == "10") // Rain / shower rain
        {
            for (int i = 0; i < 6; i++)
            {
                const int16_t rx = startX + (i * 5 + 2) % w;
                const int16_t ry = startY + static_cast<int16_t>((_animFrame * 2 + i * 5) % h);
                addPixel(rx, ry,     CRGB(0, 60, 160));
                addPixel(rx, ry - 1, CRGB(0, 20,  60));
            }
        }
        else if (cond == "13") // Snow
        {
            for (int i = 0; i < 4; i++)
            {
                const int16_t fx = startX + static_cast<int16_t>((i * 8 + 1 + (_animFrame / 6 + i) % 3) % w);
                const int16_t fy = startY + static_cast<int16_t>((_animFrame + i * 7) % h);
                addPixel(fx, fy, CRGB(160, 160, 255));
            }
        }
        else if (cond == "11") // Thunderstorm: rain + periodic lightning bolt
        {
            for (int i = 0; i < 5; i++)
            {
                const int16_t rx = startX + (i * 6 + 1) % w;
                const int16_t ry = startY + static_cast<int16_t>((_animFrame * 2 + i * 4) % h);
                addPixel(rx, ry, CRGB(0, 25, 80));
            }
            const uint32_t phase = _animFrame % 80;
            if (phase < 4)
            {
                const uint8_t bright = (phase < 2) ? 255 : 180;
                const int16_t bx = startX + w / 2;
                for (int16_t by = startY + 1; by < startY + 9 && by < endY; by++)
                {
                    const int16_t px = bx + ((by & 1) ? 1 : -1);
                    if (g()->isValidPixel(px, by))
                        g()->leds[XY(px, by)] = CRGB(bright, bright, static_cast<uint8_t>(bright * 4 / 5));
                }
            }
        }
        else if (cond == "01") // Clear sky
        {
            if (isNight)
            {
                const int16_t halfH = std::max<int16_t>(1, h / 2);
                for (int i = 0; i < 4; i++)
                {
                    const uint8_t twinkle = beatsin8(18 + i * 11, 0, 150, static_cast<uint16_t>(i * 64));
                    const int16_t sx = startX + (i * 9 + 4) % w;
                    const int16_t sy = startY + (i * 4 + 1) % halfH;
                    addPixel(sx, sy, CRGB(twinkle, twinkle, twinkle));
                }
            }
            else
            {
                const uint8_t glow = beatsin8(10, 0, 90);
                const int16_t cx = startX + w / 2;
                const int16_t cy = startY + h / 3;
                addPixel(cx,     cy, CRGB(glow, glow / 2, 0));
                addPixel(cx + 1, cy, CRGB(glow / 2, glow / 4, 0));
            }
        }
        else if (cond == "50") // Mist / fog: slow drifting horizontal bands
        {
            const int16_t quarterH = std::max<int16_t>(1, h / 4);
            for (int row = 0; row < 3; row++)
            {
                const int16_t fy = startY + 3 + row * quarterH + static_cast<int16_t>((_animFrame / 8) % quarterH);
                if (fy < startY || fy >= endY)
                    continue;
                const int16_t shift = static_cast<int16_t>((_animFrame / 4 + row * 7) % w);
                for (int16_t fx = 0; fx < w; fx++)
                    addPixel(startX + (fx + shift) % w, fy, CRGB(30, 35, 40));
            }
        }
    }

    /**
     * @brief This handles the drawing of the weather data.
     * It also triggers the network reader on intervals.
     * Will tell the user if there is no API Key configured
     *
     */
    void Draw() override
    {
        _animFrame++;

        const int fontHeight = 7;
        const int fontWidth  = 5;
        const int xHalf      = MATRIX_WIDTH / 2 - 1;

        auto now = std::chrono::system_clock::now();

        auto secondsSinceLastUpdate = now - latestUpdate;

        // If location and/or country have changed, trigger an update regardless of timer, but
        // not more than once every half a minute
        if (secondsSinceLastUpdate >= WEATHER_INTERVAL || (HasLocationChanged() && secondsSinceLastUpdate >= std::chrono::seconds(30)))
        {
            latestUpdate = now;

            debugI("Triggering thread to check weather now...");
            // Trigger the weather reader.
            g_ptrSystem->GetNetworkReader().FlagReader(readerIndex);
        }

        // Thread-safe local snapshot of weather state for rendering
        const EmbeddedFile* localIconTodayFile = nullptr;
        const EmbeddedFile* localIconTomorrowFile = nullptr;
        String localIconTodayStr;
        String localIconTomorrowStr;
        String localShowLocation;
        String localLocationName;
        bool localDataReady = false;
        float localTemp = 0.0f;
        bool localTempIsCelsius = false;
        float localHighToday = 0.0f;
        float localLoToday = 0.0f;
        float localHighTomorrow = 0.0f;
        float localLoTomorrow = 0.0f;

        {
            std::lock_guard<std::mutex> lock(_dataMutex);
            localIconTodayFile = iconTodayFile;
            localIconTomorrowFile = iconTomorrowFile;
            localIconTodayStr = iconToday;
            localIconTomorrowStr = iconTomorrow;
            localShowLocation = strLocation;
            localLocationName = strLocationName;
            localDataReady = dataReady;
            localTemp = temperature;
            localTempIsCelsius = temperatureIsCelsius;
            localHighToday = highToday;
            localLoToday = loToday;
            localHighTomorrow = highTomorrow;
            localLoTomorrow = loTomorrow;
        }

        g()->fillScreen(BLACK16);

        // Helper to paint the animated gradient header column at x (rows 0-8)
        const uint8_t pulse = beatsin8(12, 55, 130);
        auto drawHeaderColumn = [&](int x)
        {
            const uint8_t t  = static_cast<uint8_t>((x * 255) / std::max(1, MATRIX_WIDTH - 1));
            const uint8_t bv = lerp8by8(pulse, pulse / 2, t);
            const uint8_t rv = lerp8by8(0,     pulse / 5, t);
            const uint8_t gv = lerp8by8(0,     pulse / 9, t);
            const CRGB hc(rv, gv, bv);
            for (int y = 0; y <= 8 && y < MATRIX_HEIGHT; y++)
                g()->leds[XY(x, y)] = hc;
        };

        // Animated gradient header bar (rows 0-8): slow breathing blue-to-indigo gradient
        for (int x = 0; x < MATRIX_WIDTH; x++)
            drawHeaderColumn(x);

        g()->setFont(&Apple5x7);

        // Prepare current temperature text so we can reserve its right-side box cleanly
        String strTemp;
        int tempX = MATRIX_WIDTH;
        int marqueeRight = MATRIX_WIDTH;
        if (localDataReady)
        {
            strTemp = String(static_cast<int>(localTemp));
            tempX = MATRIX_WIDTH - fontWidth * static_cast<int>(strTemp.length()) - 1;
            marqueeRight = std::max(0, tempX - 2);
        }

        // Print the town/city name (truncated or scrolling, masked out of the temperature box)
        const bool noKey = g_ptrSystem->GetDeviceConfig().GetOpenWeatherAPIKey().isEmpty();
        if (noKey)
        {
            g()->setTextColor(g()->to16bit(CRGB(255, 80, 0)));
            g()->setCursor(1, fontHeight);
            g()->print("NO API KEY");
        }
        else
        {
            const int maxCityChars = std::max(0, (marqueeRight - 2) / fontWidth);

            String name = localLocationName.isEmpty() ? localShowLocation : localLocationName;
            name.toUpperCase();

            g()->setTextColor(WHITE16);
            if (static_cast<int>(name.length()) <= maxCityChars)
            {
                g()->setCursor(1, fontHeight);
                g()->print(name);
            }
            else
            {
                if (_scrollPos <= -static_cast<int16_t>(name.length() * fontWidth))
                    _scrollPos = marqueeRight;
                else if (_animFrame % 4 == 0)
                    _scrollPos--;

                g()->setTextWrap(false);
                g()->setCursor(_scrollPos, fontHeight);
                g()->print(name);
            }
        }

        // Repaint the header gradient over the reserved temperature box so scrolling text
        // never bleeds into or behind the current temperature digits.
        if (localDataReady)
        {
            for (int x = marqueeRight; x < MATRIX_WIDTH; x++)
                drawHeaderColumn(x);

            g()->setCursor(tempX, fontHeight);
            g()->setTextColor(g()->to16bit(tempToColor(localTemp, localTempIsCelsius)));
            g()->print(strTemp);
        }

        // Draw the weather icons (centered inside each half-panel on tall panels like 64x64)
        const int16_t iconAreaTop    = 10;
        const int16_t iconAreaBottom = MATRIX_HEIGHT - (2 * fontHeight + 2);
        const int16_t iconSize       = 16;
        const int16_t iconY          = (MATRIX_HEIGHT > 32)
                                           ? (iconAreaTop + std::max<int16_t>(0, (iconAreaBottom - iconAreaTop - iconSize) / 2))
                                           : iconAreaTop;
        const int16_t leftIconX      = (MATRIX_HEIGHT > 32) ? std::max(0, (xHalf - iconSize) / 2) : 0;
        const int16_t rightIconX     = (MATRIX_HEIGHT > 32) ? (xHalf + 1 + std::max(0, (MATRIX_WIDTH - xHalf - 1 - iconSize) / 2)) : (xHalf + 1);

        if (localIconTodayFile)
        {
            if (JDR_OK != TJpgDec.drawJpg(leftIconX, iconY, localIconTodayFile->contents, localIconTodayFile->length))
                debugW("Could not display icon %s", localIconTodayStr.c_str());
        }

        if (localIconTomorrowFile)
        {
            if (JDR_OK != TJpgDec.drawJpg(rightIconX, iconY, localIconTomorrowFile->contents, localIconTomorrowFile->length))
                debugW("Could not display icon %s", localIconTomorrowStr.c_str());
        }

        // Condition-specific animations overlaid on icons
        if (localDataReady)
        {
            const int16_t iconH = MATRIX_HEIGHT - 10;
            drawWeatherAnimation(0,         10, xHalf,                    iconH, localIconTodayStr);
            drawWeatherAnimation(xHalf + 1, 10, MATRIX_WIDTH - xHalf - 1, iconH, localIconTomorrowStr);
        }
        else if (!noKey)
        {
            // Loading: three pulsing dots centered between header (0..8) and day labels
            const int dotAreaTop    = 9;
            const int dotAreaBottom = MATRIX_HEIGHT - fontHeight - 1;
            if (dotAreaBottom >= dotAreaTop)
            {
                const int dotY  = std::min(MATRIX_HEIGHT - 1, std::max(0, (dotAreaTop + dotAreaBottom) / 2));
                const int dotX0 = MATRIX_WIDTH / 2 - 4;
                for (int d = 0; d < 3; d++)
                {
                    const uint8_t db = beatsin8(8, 40, 200, static_cast<uint16_t>(d * 85));
                    const int dx = dotX0 + d * 4;
                    if (g()->isValidPixel(dx, dotY))
                        g()->leds[XY(dx, dotY)] = CRGB(0, db / 2, db);
                }
            }
        }

        // Animated vertical divider
        for (int y = 9; y < MATRIX_HEIGHT; y++)
        {
            const uint8_t bright = beatsin8(18, 70, 190, static_cast<uint16_t>(y * 18));
            g()->leds[XY(xHalf, y)] = CRGB(0, bright / 10, bright / 2);
        }

        // Figure out which day of the week it is
        const time_t today = time(nullptr);
        struct tm todayTime = {};
        localtime_r(&today, &todayTime);
        const char* pszToday    = pszDaysOfWeek[todayTime.tm_wday];
        const char* pszTomorrow = pszDaysOfWeek[(todayTime.tm_wday + 1) % 7];

        // Draw the day of the week and tomorrow's day as well
        g()->setTextColor(WHITE16);
        g()->setCursor(1, MATRIX_HEIGHT);
        g()->print(pszToday);
        g()->setCursor(xHalf + 2, MATRIX_HEIGHT);
        g()->print(pszTomorrow);

        // Hi / Lo temperatures - warm orange for Hi, cool blue for Lo
        if (localDataReady)
        {
            const int yHi = MATRIX_HEIGHT - fontHeight;
            const int yLo = MATRIX_HEIGHT;

            String strHiToday(static_cast<int>(localHighToday));
            String strLoToday(static_cast<int>(localLoToday));
            String strHiTomor(static_cast<int>(localHighTomorrow));
            String strLoTomor(static_cast<int>(localLoTomorrow));

            g()->setTextColor(g()->to16bit(CRGB(255, 130, 0)));
            g()->setCursor(xHalf - fontWidth * static_cast<int>(strHiToday.length()), yHi);
            g()->print(strHiToday);

            g()->setTextColor(g()->to16bit(CRGB(80, 160, 255)));
            g()->setCursor(xHalf - fontWidth * static_cast<int>(strLoToday.length()), yLo);
            g()->print(strLoToday);

            g()->setTextColor(g()->to16bit(CRGB(255, 130, 0)));
            g()->setCursor(MATRIX_WIDTH - fontWidth * static_cast<int>(strHiTomor.length()) - 1, yHi);
            g()->print(strHiTomor);

            g()->setTextColor(g()->to16bit(CRGB(80, 160, 255)));
            g()->setCursor(MATRIX_WIDTH - fontWidth * static_cast<int>(strLoTomor.length()) - 1, yLo);
            g()->print(strLoTomor);
        }
    }
};

#endif
