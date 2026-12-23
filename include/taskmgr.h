#pragma once

//+--------------------------------------------------------------------------
//
// File:        taskmgr.h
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
//    Keeps track of CPU idle time and other stats using FreeRTOS's built-in
//    per-core idle runtime counters (CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS).
//    A lightweight 1 Hz esp_timer samples each core's idle counter delta and
//    checks the loop/draw software watchdog heartbeats — allowing the real
//    FreeRTOS IDLE tasks to sleep in WFI with zero busy-spinning or starvation.
//
// History:     Jul-12-2018         Davepl      Created
//              Apr-29-2019         Davepl      Adapted from BigBlueLCD project
//
//---------------------------------------------------------------------------

#include "globals.h"

#include <Arduino.h>
#include <atomic>
#include <esp_arduino_version.h>
#include <esp_timer.h>
#include <freertos/task.h>
#include <mutex>
#include <utility>

#include "nd_panic.h"

class LEDStripEffect;

// Stack size for the taskmgr's idle threads
#define DEFAULT_STACK_SIZE (2048 + 512)

#define IDLE_STACK_SIZE    2048
#define DRAWING_STACK_SIZE 4096
#define AUDIO_STACK_SIZE   4096
#define JSON_STACK_SIZE    4096
#define SOCKET_STACK_SIZE  4096
#define NET_STACK_SIZE     8192
#define COLORDATA_STACK_SIZE 4096
#define DEBUG_STACK_SIZE   8192                 // Needs a lot of stack for output if UpdateClockFromWeb is called from debugger
#define REMOTE_STACK_SIZE  4096
#define SCREEN_STACK_SIZE  8192

// TaskManager
//
// TaskManager samples FreeRTOS's per-core idle runtime counters once per second
// via an esp_timer callback (no busy-spin idle tasks) and supervises the loop
// and draw software watchdog heartbeats.

class TaskManager
{
protected:
    static constexpr uint64_t kMonitorIntervalUs = 1000000ULL;

    esp_timer_handle_t _monitorTimer = nullptr;
    std::atomic<bool> _monitorStopping{false};
    std::atomic<bool> _monitorInCallback{false};
    configRUN_TIME_COUNTER_TYPE _prevTotal = 0;
    configRUN_TIME_COUNTER_TYPE _prevIdle0 = 0;
    std::atomic<float> _cpuUsage0{0.0f};
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
    configRUN_TIME_COUNTER_TYPE _prevIdle1 = 0;
    std::atomic<float> _cpuUsage1{0.0f};
#endif

    static void MonitorTimerCallback(void* arg);
    void SampleCPUAndCheckWatchdog();

public:

    float GetCPUUsagePercent(int iCore = -1) const
    {
        if (iCore < 0)
        {
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
            return (_cpuUsage0.load(std::memory_order_relaxed) + _cpuUsage1.load(std::memory_order_relaxed)) / 2.0f;
#else
            return _cpuUsage0.load(std::memory_order_relaxed);
#endif
        }
        else if (iCore == 0)
        {
            return _cpuUsage0.load(std::memory_order_relaxed);
        }
        else if (iCore == 1)
        {
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
            return _cpuUsage1.load(std::memory_order_relaxed);
#else
            return 0.0f;
#endif
        }
        else
        {
            Panic("Invalid core passed to GetCPUUsagePercentCPU");
        }
    }

    TaskManager() = default;
    virtual ~TaskManager();

    // CheckHeap
    //
    // Quick and dirty debug test to make sure the heap has not been corrupted

    static void CheckHeap();

    void begin();
    virtual String GetStackUsageSummary() const;

};

// NightDriverTaskManager
//
// A superclass of the base TaskManager that knows how to start and track the tasks specific to this project

void ScreenUpdateLoopEntry(void *);
void AudioSerialTaskEntry(void *);
void DrawLoopTaskEntry(void *);
void AudioSamplerTaskEntry(void *);
void DebugLoopTaskEntry(void *);
void SocketServerTaskEntry(void *);
void RemoteLoopEntry(void *);
void JSONWriterTaskEntry(void *);
void ColorDataTaskEntry(void *);

#ifdef ENABLE_WIFI_TEST_MODE
#include "wifi_test.h"
#endif


#define DELETE_TASK(handle) if (handle != nullptr) vTaskDelete(handle)

class NightDriverTaskManager : public TaskManager
{
public:

    using EffectTaskFunction = std::function<void(LEDStripEffect&)>;

    struct EffectTaskParams
    {
        EffectTaskFunction function;
        LEDStripEffect* pEffect;

        EffectTaskParams(EffectTaskFunction function, LEDStripEffect* pEffect);
    };

private:

    TaskHandle_t _taskScreen        = nullptr;
    TaskHandle_t _taskNetwork       = nullptr;
    TaskHandle_t _taskDraw          = nullptr;
    TaskHandle_t _taskDebug         = nullptr;
    TaskHandle_t _taskAudio         = nullptr;
    TaskHandle_t _taskRemote        = nullptr;
    TaskHandle_t _taskSocket        = nullptr;
    TaskHandle_t _taskSerial        = nullptr;
    TaskHandle_t _taskColorData     = nullptr;
    TaskHandle_t _taskJSONWriter    = nullptr;
    #ifdef ENABLE_WIFI_TEST_MODE
    TaskHandle_t _taskWiFiTest      = nullptr;
    #endif


    mutable std::mutex _effectTasksMutex;
    std::vector<TaskHandle_t> _vEffectTasks;

    static void EffectTaskEntry(void *pVoid);

public:

    ~NightDriverTaskManager();

    void StartScreenThread();
    void StartSerialThread();
    void StartColorDataThread();
    void StartDrawThread();
    void StartAudioThread();
    void StartNetworkThread();
    void StartDebugThread();
    void StartSocketThread();
    void StartRemoteThread();
    void StartJSONWriterThread();

    #ifdef ENABLE_WIFI_TEST_MODE
    void StartWiFiTestThread()
    {
        Serial.printf(">> Launching WiFi Test Thread.  Mem: %u, LargestBlk: %u, PSRAM Free: %u/%u, \n", ESP.getFreeHeap(), ESP.getMaxAllocHeap(), ESP.getFreePsram(), ESP.getFreePsram());
        xTaskCreatePinnedToCore(WiFiTestLoopEntry, "WiFi Test Loop", NET_STACK_SIZE, nullptr, NET_PRIORITY, &_taskWiFiTest, NET_CORE);
        CheckHeap();
    }
    #endif



    void NotifyJSONWriterThread();
    void NotifyNetworkThread();
    String GetStackUsageSummary() const override;

    // Effect threads run with NET priority and on the NET core by default. It seems a sensible choice
    //   because effect threads tend to pull things from the Internet that they want to show

    TaskHandle_t StartEffectThread(EffectTaskFunction function, LEDStripEffect* pEffect, const char* name, UBaseType_t priority = NET_PRIORITY, BaseType_t core = NET_CORE);
};
