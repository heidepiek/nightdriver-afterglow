#pragma once
// 1970s barometer with live pressure, temperature and humidity from OpenWeather, HUB75 64x32 / 64x64

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <UrlEncode.h>
#include <atomic>
#include <cmath>
#include <memory>

#include "effects.h"
#include "systemcontainer.h"
#include "types.h"

class PatternBarometer : public EffectWithId<PatternBarometer>
{
private:
    static constexpr int W = MATRIX_WIDTH;
    static constexpr int H = MATRIX_HEIGHT;
    static constexpr bool TALL = H >= 64;
    static constexpr uint32_t REFRESH_MS = 10UL * 60UL * 1000UL;

    struct Shared                                        // also owned by the fetch task
    {
        std::atomic<int> hPa{0};                         // 0 = no data yet
        std::atomic<int> humidity{0};                    // %
        std::atomic<int> kelvin10{0};                    // temperature in 0.1 K
        std::atomic<int> error{0};                       // shown while there is no data
        std::atomic<bool> busy{false};
    };
    std::shared_ptr<Shared> _data = std::make_shared<Shared>();
    size_t _reader = SIZE_MAX;
    uint32_t _asked = 0;
    float _needle = 1013;

    // Returns the HTTP status and fills the document on success
    template <class Doc>
    static int GetJson(const String & url, Doc & doc)
    {
        HTTPClient http;
        http.begin(url);
        const int code = http.GET();
        if (code == 200)
            deserializeJson(doc, http.getString());
        http.end();
        return code;
    }

    // Same two steps as the Weather effect: find the coordinates, then ask the weather there.
    // Error codes: 1 = no API key, 2 = location not found, otherwise the HTTP status.
    static int Read(Shared & data)
    {
        auto & config = g_ptrSystem->GetDeviceConfig();
        const String key = config.GetOpenWeatherAPIKey();
        if (key.isEmpty())
            return 1;

        const bool zip = config.IsLocationZip();
        String url = "http://api.openweathermap.org/geo/1.0/";
        url += zip ? "zip?zip=" : "direct?limit=1&q=";
        url += urlEncode(config.GetLocation()) + "," + urlEncode(config.GetCountryCode());
        url += "&appid=" + urlEncode(key);

        auto place = CreateJsonDocument();
        int code = GetJson(url, place);
        if (code != 200)
            return code;
        JsonObject spot = zip ? place.template as<JsonObject>() : place[0].template as<JsonObject>();
        const String lat = spot["lat"].template as<String>();
        const String lon = spot["lon"].template as<String>();
        if (lat.isEmpty() || lat == "null")
            return 2;

        url = "http://api.openweathermap.org/data/2.5/weather?lat=";
        url += lat + "&lon=" + lon + "&appid=" + urlEncode(key);
        auto doc = CreateJsonDocument();
        code = GetJson(url, doc);
        if (code != 200)
            return code;

        const int pressure = doc["main"]["pressure"];
        if (pressure <= 800)
            return 2;
        const int humidity = doc["main"]["humidity"];
        const float kelvin = doc["main"]["temp"];
        data.humidity = humidity;
        data.kelvin10 = (int)(kelvin * 10);
        data.hPa = pressure;
        return 0;
    }

    static void Fetch(void * arg)
    {
        {
            std::unique_ptr<std::shared_ptr<Shared>> data(static_cast<std::shared_ptr<Shared> *>(arg));
            const int result = Read(**data);
            (*data)->error = result;
            if (result)
                debugE("Barometer: no data, error %d", result);
            (*data)->busy = false;
        }
        vTaskDelete(NULL);
    }

    void StartFetch()
    {
        if (!nd_network::IsNetworkConnected() || _data->busy.exchange(true))
            return;
        auto copy = new std::shared_ptr<Shared>(_data);
        if (xTaskCreatePinnedToCore(Fetch, "BaroFetch", 8192, copy, 1, nullptr, 1) != pdPASS)
        {
            delete copy;
            _data->busy = false;
        }
    }

    void Px(int x, int y, CRGB c)
    {
        if (x >= 0 && x < W && y >= 0 && y < H) g()->setPixel(x, y, c);
    }

    void Text(const char * s, int x, int y, int scale, CRGB c)
    {
        static constexpr uint16_t F[22] = {
            0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001111001111,
            0b101101111001001, 0b111100111001111, 0b111100111101111, 0b111001001001001,
            0b111101111101111, 0b111101111001111,
            0b110101110101101, 0b010101111101101, 0b111010010010111, 0b110101101101101,
            0b111100100100111, 0b101101111101101, 0b111100101101111, 0b111100111100111,
            0b111100111100100, 0b111101111100100, 0b101001010100101, 0b000000111000000};
        static const char SET[] = "0123456789RAINCHGEFP%-";
        for (; *s; ++s, x += 4 * scale)
        {
            const char * p = strchr(SET, *s);
            if (!p) continue;
            for (int i = 0; i < 15; ++i)
                if (F[p - SET] & (1 << (14 - i)))
                    for (int j = 0; j < scale * scale; ++j)
                        Px(x + (i % 3) * scale + j % scale, y + (i / 3) * scale + j / scale, c);
        }
    }

    // Thermometer and water drop, both 5 x 7
    void Thermometer(int x, int y)
    {
        for (int j = 0; j < 5; ++j) Px(x + 2, y + j, j < 2 ? CRGB(200, 200, 210) : CRGB(230, 30, 10));
        Px(x + 1, y, CRGB(200, 200, 210)); Px(x + 3, y, CRGB(200, 200, 210));
        for (int i = 1; i <= 3; ++i) { Px(x + i, y + 5, CRGB(230, 30, 10)); Px(x + i, y + 6, CRGB(230, 30, 10)); }
    }

    void Drop(int x, int y)
    {
        static constexpr uint8_t D[7] = {4, 4, 14, 14, 31, 31, 14};
        for (int j = 0; j < 7; ++j)
            for (int i = 0; i < 5; ++i)
                if (D[j] & (16 >> i)) Px(x + i, y + j, CRGB(30, 120, 255));
    }

    void Dial()
    {
        const int cx = TALL ? 31 : 21, cy = TALL ? 25 : 23;
        const float ax = TALL ? 25.3f : 21.3f, ay = TALL ? 25.3f : 23.3f;

        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                const float nx = (x - cx) / ax, ny = (y - cy) / ay;
                const float rho = sqrtf(nx * nx + ny * ny);
                float angle = atan2f(ny, nx) * 57.2958f;          // screen degrees
                if (angle < 90) angle += 360;

                CRGB c(30, 14, 4);                                // wall
                if (!TALL && y > cy && x <= 42) c = CRGB(80, 34, 8);      // wooden foot
                else if ((TALL || y <= cy) && rho <= 1.0f)
                {
                    c = rho > 0.90f ? CRGB(120, 55, 12)
                      : rho > 0.83f ? CRGB(220, 165, 40) : CRGB(238, 222, 180);
                    if (rho > 0.68f && rho <= 0.80f && angle >= 150 && angle <= 390)
                        c = angle < 230 ? CRGB(40, 90, 200)       // rain
                          : angle < 310 ? CRGB(70, 150, 90)       // changeable
                                        : CRGB(235, 150, 20);     // fair
                }
                Px(x, y, c);
            }

        // Little cloud with drops on the left, sun on the right
        const int kx = TALL ? 19 : 12, ky = TALL ? 22 : 17;
        const int sx = TALL ? 43 : 30, sy = TALL ? 22 : 16;
        for (int i = -4; i <= 4; ++i)
            for (int j = -1; j <= 2; ++j)
                if (abs(i) + abs(j) <= 4) Px(kx + i, ky + j, CRGB(90, 110, 150));
        for (int i = -2; i <= 2; ++i)
            for (int j = -3; j <= 2; ++j)
                if (i * i + j * j <= 9) Px(kx + i, ky + j, CRGB(90, 110, 150));
        Px(kx - 2, ky + 4, CRGB(30, 90, 220));
        Px(kx + 1, ky + 4, CRGB(30, 90, 220));
        for (int i = -2; i <= 2; ++i)
            for (int j = -2; j <= 2; ++j)
                if (i * i + j * j <= 5) Px(sx + i, sy + j, CRGB(240, 160, 0));
        for (int k = 0; k < 8; ++k)
            Px(sx + (int)lroundf(4 * cosf(k * 0.785f)), sy + (int)lroundf(4 * sinf(k * 0.785f)), CRGB(240, 160, 0));

        // Needle: 975 hPa far left, 1050 hPa far right
        float part = (_needle - 975) / 75.0f;
        part = part < 0 ? 0 : part > 1 ? 1 : part;
        const float a = (150 + part * 240) * 0.0174533f;
        const int length = TALL ? 15 : 12;
        for (int i = 0; i <= length; ++i)
            Px(cx + (int)lroundf(i * cosf(a)), cy + (int)lroundf(i * sinf(a)), CRGB(190, 20, 10));
        for (int i = -2; i <= 2; ++i)
            for (int j = -2; j <= 2; ++j)
                if (i * i + j * j <= 5) Px(cx + i, cy + j, CRGB(220, 165, 40));
    }

public:
    PatternBarometer() : EffectWithId<PatternBarometer>("Barometer") {}
    PatternBarometer(const JsonObjectConst & json) : EffectWithId<PatternBarometer>(json) {}

    ~PatternBarometer()
    {
        g_ptrSystem->GetNetworkReader().CancelReader(_reader);
    }

    bool Init(std::vector<std::shared_ptr<GFXBase>> & gfx) override
    {
        if (!LEDStripEffect::Init(gfx))
            return false;
        _reader = g_ptrSystem->GetNetworkReader().RegisterReader([this] { StartFetch(); });
        return true;
    }

    bool ShouldShowTitle() const override { return false; }

    void Draw() override
    {
        const uint32_t now = millis();
        const int hPa = _data->hPa;
        // Every 10 minutes, or every 30 seconds while there is no data
        if (_asked == 0 || now - _asked >= (hPa ? REFRESH_MS : 30000UL))
        {
            _asked = now ? now : 1;
            g_ptrSystem->GetNetworkReader().FlagReader(_reader);
        }

        // Glide to the measured value; swing gently while waiting
        const float target = hPa ? hPa : 1013 + 20 * sinf(now / 900.0f);
        _needle += (target - _needle) * 0.05f;

        g()->Clear();
        Dial();

        const char * word = !hPa ? "" : hPa < 1000 ? "RAIN" : hPa < 1025 ? "CHANGE" : "FAIR";
        const int wordX = (TALL ? 32 : 22) - ((int)strlen(word) * 4 - 1) / 2;
        Text(word, wordX, TALL ? 35 : 27, 1, TALL ? CRGB(40, 22, 10) : CRGB(238, 222, 180));

        // Readings below (64x64) or beside (64x32) the barometer
        const CRGB amber(255, 170, 30), blue(120, 190, 255), cream(235, 205, 140);
        char temp[8] = "--", hum[8] = "--", press[10] = "----";
        const bool celsius = g_ptrSystem->GetDeviceConfig().UseCelsius();
        if (hPa)
        {
            const float c = _data->kelvin10 / 10.0f - 273.15f;
            snprintf(temp, sizeof(temp), "%d", (int)lroundf(celsius ? c : c * 1.8f + 32));
            snprintf(hum, sizeof(hum), "%d%%", (int)_data->humidity);
            snprintf(press, sizeof(press), "%d", hPa);
        }

        else if (_data->error != 0)                           // why there is no data, e.g. E401
            snprintf(press, sizeof(press), "E%d", (int)_data->error);

        const int tx = TALL ? 9 : 43, ty = TALL ? 50 : 2;
        const int hx = TALL ? 39 : 43, hy = TALL ? 50 : 12;
        Thermometer(tx, ty);
        Text(temp, tx + 6, ty + 1, 1, amber);
        const int after = tx + 6 + (int)strlen(temp) * 4;     // degree sign and unit
        const bool tight = !TALL && strlen(temp) > 2;         // 100 F or -10: drop the degree sign
        if (!tight) Px(after, ty + 1, amber);
        Text(celsius ? "C" : "F", tight ? after : after + 2, ty + 1, 1, amber);
        Drop(hx, hy);
        Text(hum, hx + 6, hy + 1, 1, blue);

        if (TALL)
        {
            Text(press, 18, 59, 1, cream);
            Text("HPA", 35, 59, 1, cream);
        }
        else
            Text(press, 46, 23, 1, cream);
    }
};
