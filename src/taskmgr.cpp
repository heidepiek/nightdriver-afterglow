//+--------------------------------------------------------------------------
//
// File:        taskmgr.cpp
//
// NightDriverStrip - (c) 2018 Plummer's Software LLC.  All Rights Reserved.
//
// Description:
//
//    Implementations for NightDriverTaskManager
//
// History:     Feb-25-2026         Created to thin taskmgr.h
//
//---------------------------------------------------------------------------

#include "globals.h"

#include <algorithm>

#include "ledstripeffect.h"
#include "nd_network.h"
#include "nd_panic.h"
#include "taskmgr.h"
#include "values.h"


namespace
{
    void AppendTaskStackUsage(String& output, const char* label, TaskHandle_t handle, size_t stackSizeBytes)
    {
        if (handle == nullptr)
            return;

        const auto freeWords = uxTaskGetStackHighWaterMark(handle);
        const size_t freeBytes = static_cast<size_t>(freeWords) * sizeof(StackType_t);
        const size_t clampedFreeBytes = std::min(freeBytes, stackSizeBytes);
        const size_t usedBytes = stackSizeBytes - clampedFreeBytes;

        if (!output.isEmpty())
            output += ' ';

        output += str_sprintf("%s:%zu/%zu", label, usedBytes, stackSizeBytes);
    }
}


#ifndef CONFIG_FREERTOS_NUMBER_OF_CORES
#define CONFIG_FREERTOS_NUMBER_OF_CORES 2
#endif

TaskManager::~TaskManager()
{
    _monitorStopping.store(true, std::memory_order_release);
    if (_monitorTimer != nullptr)
    {
        esp_timer_stop(_monitorTimer);
        // Wait for any in-flight esp_timer callback to exit before deleting the timer
        // and tearing down TaskManager state.
        while (_monitorInCallback.load(std::memory_order_acquire))
            vTaskDelay(1);
        esp_timer_delete(_monitorTimer);
        _monitorTimer = nullptr;
    }
}

void TaskManager::MonitorTimerCallback(void* arg)
{
    auto* self = static_cast<TaskManager*>(arg);
    self->_monitorInCallback.store(true, std::memory_order_release);
    if (!self->_monitorStopping.load(std::memory_order_acquire))
        self->SampleCPUAndCheckWatchdog();
    self->_monitorInCallback.store(false, std::memory_order_release);
}

void TaskManager::SampleCPUAndCheckWatchdog()
{
    const configRUN_TIME_COUNTER_TYPE nowTotal = portGET_RUN_TIME_COUNTER_VALUE();
    const configRUN_TIME_COUNTER_TYPE totalDelta = static_cast<configRUN_TIME_COUNTER_TYPE>(nowTotal - _prevTotal);
    _prevTotal = nowTotal;

    if (totalDelta > 0)
    {
        const configRUN_TIME_COUNTER_TYPE nowIdle0 = ulTaskGetIdleRunTimeCounterForCore(0);
        const configRUN_TIME_COUNTER_TYPE idle0Delta = static_cast<configRUN_TIME_COUNTER_TYPE>(nowIdle0 - _prevIdle0);
        _prevIdle0 = nowIdle0;
        const float idle0Frac = std::clamp(static_cast<float>(idle0Delta) / static_cast<float>(totalDelta), 0.0f, 1.0f);
        _cpuUsage0.store((1.0f - idle0Frac) * 100.0f, std::memory_order_relaxed);

#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
        const configRUN_TIME_COUNTER_TYPE nowIdle1 = ulTaskGetIdleRunTimeCounterForCore(1);
        const configRUN_TIME_COUNTER_TYPE idle1Delta = static_cast<configRUN_TIME_COUNTER_TYPE>(nowIdle1 - _prevIdle1);
        _prevIdle1 = nowIdle1;
        const float idle1Frac = std::clamp(static_cast<float>(idle1Delta) / static_cast<float>(totalDelta), 0.0f, 1.0f);
        _cpuUsage1.store((1.0f - idle1Frac) * 100.0f, std::memory_order_relaxed);
#endif
    }

    // Software watchdog supervisor check
    if (!g_Values.UpdateStarted)
    {
        const uint32_t now = millis();
        const uint32_t lastLoop = g_Values.LastLoopHeartbeat.load(std::memory_order_relaxed);
        const uint32_t lastDraw = g_Values.LastDrawHeartbeat.load(std::memory_order_relaxed);

        // We use signed 32-bit subtraction (int32_t) to prevent false watchdog triggers.
        // Since the loop/draw threads run on Core 1 and this supervisor runs on Core 0,
        // the other core might write a slightly newer millis() heartbeat after 'now' was
        // sampled here. Under unsigned subtraction, this causes (now - lastLoop) to underflow
        // to a massive value (~4294967295), triggering a false reboot. Casting the delta to
        // int32_t correctly yields a negative difference (e.g. -1 ms), which is safely ignored.
        if (lastLoop != 0 && static_cast<int32_t>(now - lastLoop) > 30000)
        {
            Serial.printf("!!! WATCHDOG DETECTED LOOP THREAD HANG !!! (Last heartbeat: %lu ms ago). Restarting...\n",
                          static_cast<unsigned long>(now - lastLoop));
            ESP.restart();
        }

        if (lastDraw != 0 && static_cast<int32_t>(now - lastDraw) > 30000)
        {
            Serial.printf("!!! WATCHDOG DETECTED DRAW THREAD HANG !!! (Last heartbeat: %lu ms ago). Restarting...\n",
                          static_cast<unsigned long>(now - lastDraw));
            ESP.restart();
        }
    }
}

void TaskManager::begin()
{
    Serial.printf("Starting TaskManager CPU monitor (FreeRTOS runtime stats)...\n");

    _prevTotal = portGET_RUN_TIME_COUNTER_VALUE();
    _prevIdle0 = ulTaskGetIdleRunTimeCounterForCore(0);
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
    _prevIdle1 = ulTaskGetIdleRunTimeCounterForCore(1);
#endif

    const esp_timer_create_args_t timerArgs = {
        .callback = &TaskManager::MonitorTimerCallback,
        .arg = this,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "taskmgr_mon",
        .skip_unhandled_events = true
    };

    if (esp_timer_create(&timerArgs, &_monitorTimer) != ESP_OK ||
        esp_timer_start_periodic(_monitorTimer, kMonitorIntervalUs) != ESP_OK)
    {
        Panic("Failed to start TaskManager monitor timer!");
    }
}

void TaskManager::CheckHeap()
{
    if (false == heap_caps_check_integrity_all(true))
    {
        Panic("Heap FAILED checks!");
    }
}

String TaskManager::GetStackUsageSummary() const
{
    String output;

    AppendTaskStackUsage(output, "IDLE0", xTaskGetIdleTaskHandleForCore(0), configMINIMAL_STACK_SIZE);
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
    AppendTaskStackUsage(output, "IDLE1", xTaskGetIdleTaskHandleForCore(1), configMINIMAL_STACK_SIZE);
#endif

    return output;
}
// NightDriverTaskManager
//
// A superclass of the base TaskManager that knows how to start and track the tasks specific to this project

NightDriverTaskManager::EffectTaskParams::EffectTaskParams(EffectTaskFunction function, LEDStripEffect* pEffect)
  : function(std::move(function)),
    pEffect(pEffect)
{}

static void CheckTaskCreated(const char* name, BaseType_t rc, TaskHandle_t& handle)
{
    if (rc != pdPASS)
    {
        debugE("Failed to create task '%s' (rc=%ld)", name, static_cast<long>(rc));
        handle = nullptr;
    }
}

NightDriverTaskManager::~NightDriverTaskManager()
{
    std::vector<TaskHandle_t> effectTasksSnapshot;
    {
        std::lock_guard<std::mutex> lock(_effectTasksMutex);
        effectTasksSnapshot.swap(_vEffectTasks);
    }
    for (const auto& task : effectTasksSnapshot)
    {
        if (task != nullptr)
            vTaskDelete(task);
    }

    DELETE_TASK(_taskDraw);
    DELETE_TASK(_taskScreen);
    DELETE_TASK(_taskRemote);
    DELETE_TASK(_taskSerial);
    DELETE_TASK(_taskColorData);
    DELETE_TASK(_taskAudio);
    DELETE_TASK(_taskSocket);
    DELETE_TASK(_taskNetwork);
    DELETE_TASK(_taskJSONWriter);
    DELETE_TASK(_taskDebug);
}

void NightDriverTaskManager::EffectTaskEntry(void *pVoid)
{
    std::unique_ptr<EffectTaskParams> pTaskParams(static_cast<EffectTaskParams *>(pVoid));

    EffectTaskFunction function = pTaskParams->function;
    LEDStripEffect* pEffect = pTaskParams->pEffect;

    // Release the unique_ptr and let it clean up before we invoke the actual function.
    // unique_ptr handles cleanup when falling out of scope, but since this function runs
    // indefinitely, we should explicitly reset it here to free memory early.
    pTaskParams.reset();

    function(*pEffect);
}

void NightDriverTaskManager::StartScreenThread()
{
    #if USE_SCREEN
        Serial.print( str_sprintf(">> Launching Screen Thread.  Mem: %zu, LargestBlk: %zu, PSRAM Free: %zu/%zu, ", (size_t)ESP.getFreeHeap(), (size_t)ESP.getMaxAllocHeap(), (size_t)ESP.getFreePsram(), (size_t)ESP.getPsramSize()) );
        CheckTaskCreated("Screen Loop", xTaskCreatePinnedToCore(ScreenUpdateLoopEntry, "Screen Loop", SCREEN_STACK_SIZE, nullptr, SCREEN_PRIORITY, &_taskScreen, SCREEN_CORE), _taskScreen);
        CheckHeap();
    #endif
}

void NightDriverTaskManager::StartSerialThread()
{
    #if ENABLE_AUDIOSERIAL
        Serial.print( str_sprintf(">> Launching Serial Thread.  Mem: %zu, LargestBlk: %zu, PSRAM Free: %zu/%zu, ", (size_t)ESP.getFreeHeap(), (size_t)ESP.getMaxAllocHeap(), (size_t)ESP.getFreePsram(), (size_t)ESP.getPsramSize()) );
        CheckTaskCreated("Audio Serial Loop", xTaskCreatePinnedToCore(AudioSerialTaskEntry, "Audio Serial Loop", DEFAULT_STACK_SIZE, nullptr, AUDIOSERIAL_PRIORITY, &_taskSerial, AUDIOSERIAL_CORE), _taskSerial);
        CheckHeap();
    #endif
}

void NightDriverTaskManager::StartColorDataThread()
{
    #if COLORDATA_SERVER_ENABLED
        Serial.print( str_sprintf(">> Launching ColorData Thread.  Mem: %zu, LargestBlk: %zu, PSRAM Free: %zu/%zu, ", (size_t)ESP.getFreeHeap(), (size_t)ESP.getMaxAllocHeap(), (size_t)ESP.getFreePsram(), (size_t)ESP.getPsramSize()) );
        CheckTaskCreated("ColorData Loop", xTaskCreatePinnedToCore(ColorDataTaskEntry, "ColorData Loop", 4096, nullptr, COLORDATA_PRIORITY, &_taskColorData, COLORDATA_CORE), _taskColorData);
        CheckHeap();
    #endif
}

void NightDriverTaskManager::StartDrawThread()
{
    Serial.print( str_sprintf(">> Launching Drawing Thread.  Mem: %zu, LargestBlk: %zu, PSRAM Free: %zu/%zu, ", (size_t)ESP.getFreeHeap(), (size_t)ESP.getMaxAllocHeap(), (size_t)ESP.getFreePsram(), (size_t)ESP.getPsramSize()) );
    CheckTaskCreated("Draw Loop", xTaskCreatePinnedToCore(DrawLoopTaskEntry, "Draw Loop", DRAWING_STACK_SIZE, nullptr, DRAWING_PRIORITY, &_taskDraw, DRAWING_CORE), _taskDraw);
    CheckHeap();
}

void NightDriverTaskManager::StartAudioThread()
{
    #if ENABLE_AUDIO
        Serial.print( str_sprintf(">> Launching Audio Thread.  Mem: %zu, LargestBlk: %zu, PSRAM Free: %zu/%zu, ", (size_t)ESP.getFreeHeap(), (size_t)ESP.getMaxAllocHeap(), (size_t)ESP.getFreePsram(), (size_t)ESP.getPsramSize()) );
        CheckTaskCreated("Audio Sampler Loop", xTaskCreatePinnedToCore(AudioSamplerTaskEntry, "Audio Sampler Loop", AUDIO_STACK_SIZE, nullptr, AUDIO_PRIORITY, &_taskAudio, AUDIO_CORE), _taskAudio);
        CheckHeap();
    #endif
}

void NightDriverTaskManager::StartNetworkThread()
{
    #if ENABLE_WIFI
        Serial.print( str_sprintf(">> Launching Network Thread.  Mem: %zu, LargestBlk: %zu, PSRAM Free: %zu/%zu, ", (size_t)ESP.getFreeHeap(), (size_t)ESP.getMaxAllocHeap(), (size_t)ESP.getFreePsram(), (size_t)ESP.getPsramSize()) );
        CheckTaskCreated("NetworkHandlingLoop", xTaskCreatePinnedToCore(NetworkHandlingLoopEntry, "NetworkHandlingLoop", NET_STACK_SIZE, nullptr, NET_PRIORITY, &_taskNetwork, NET_CORE), _taskNetwork);
        CheckHeap();
    #endif
}

void NightDriverTaskManager::StartDebugThread()
{
    #if ENABLE_WIFI
        Serial.print( str_sprintf(">> Launching Debug Thread.  Mem: %zu, LargestBlk: %zu, PSRAM Free: %zu/%zu, ", (size_t)ESP.getFreeHeap(), (size_t)ESP.getMaxAllocHeap(), (size_t)ESP.getFreePsram(), (size_t)ESP.getPsramSize()) );
        CheckTaskCreated("Debug Loop", xTaskCreatePinnedToCore(DebugLoopTaskEntry, "Debug Loop", DEBUG_STACK_SIZE, nullptr, DEBUG_PRIORITY, &_taskDebug, DEBUG_CORE), _taskDebug);
        CheckHeap();
    #endif
}

void NightDriverTaskManager::StartSocketThread()
{
    #if INCOMING_WIFI_ENABLED
        Serial.print( str_sprintf(">> Launching Socket Thread.  Mem: %zu, LargestBlk: %zu, PSRAM Free: %zu/%zu, ", (size_t)ESP.getFreeHeap(), (size_t)ESP.getMaxAllocHeap(), (size_t)ESP.getFreePsram(), (size_t)ESP.getPsramSize()) );
        CheckTaskCreated("Socket Server Loop", xTaskCreatePinnedToCore(SocketServerTaskEntry, "Socket Server Loop", SOCKET_STACK_SIZE, nullptr, SOCKET_PRIORITY, &_taskSocket, SOCKET_CORE), _taskSocket);
        CheckHeap();
    #endif
}

void NightDriverTaskManager::StartRemoteThread()
{
    #if ENABLE_REMOTE
        Serial.print( str_sprintf(">> Launching Remote Thread.  Mem: %zu, LargestBlk: %zu, PSRAM Free: %zu/%zu, ", (size_t)ESP.getFreeHeap(), (size_t)ESP.getMaxAllocHeap(), (size_t)ESP.getFreePsram(), (size_t)ESP.getPsramSize()) );
        CheckTaskCreated("IR Remote Loop", xTaskCreatePinnedToCore(RemoteLoopEntry, "IR Remote Loop", REMOTE_STACK_SIZE, nullptr, REMOTE_PRIORITY, &_taskRemote, REMOTE_CORE), _taskRemote);
        CheckHeap();
    #endif
}

void NightDriverTaskManager::StartJSONWriterThread()
{
    Serial.print( str_sprintf(">> Launching JSON Writer Thread.  Mem: %zu, LargestBlk: %zu, PSRAM Free: %zu/%zu, ", (size_t)ESP.getFreeHeap(), (size_t)ESP.getMaxAllocHeap(), (size_t)ESP.getFreePsram(), (size_t)ESP.getPsramSize()) );
    CheckTaskCreated("JSON Writer Loop", xTaskCreatePinnedToCore(JSONWriterTaskEntry, "JSON Writer Loop", JSON_STACK_SIZE, nullptr, JSONWRITER_PRIORITY, &_taskJSONWriter, JSONWRITER_CORE), _taskJSONWriter);
    CheckHeap();
}

void NightDriverTaskManager::NotifyJSONWriterThread()
{
    if (_taskJSONWriter == nullptr)
        return;

    debugW(">> Notifying JSON Writer Thread");
    // Wake up the writer invoker task if it's sleeping, or request another write cycle if it isn't
    xTaskNotifyGive(_taskJSONWriter);
}

void NightDriverTaskManager::NotifyNetworkThread()
{
    if (_taskNetwork == nullptr)
        return;

    debugW(">> Notifying Network Thread");
    // Wake up the network task if it's sleeping, or request another read cycle if it isn't
    xTaskNotifyGive(_taskNetwork);
}

String NightDriverTaskManager::GetStackUsageSummary() const
{
    String output = TaskManager::GetStackUsageSummary();

    AppendTaskStackUsage(output, "Draw", _taskDraw, DRAWING_STACK_SIZE);
    AppendTaskStackUsage(output, "Audio", _taskAudio, AUDIO_STACK_SIZE);
    AppendTaskStackUsage(output, "Net", _taskNetwork, NET_STACK_SIZE);
    AppendTaskStackUsage(output, "Sock", _taskSocket, SOCKET_STACK_SIZE);
    AppendTaskStackUsage(output, "Dbg", _taskDebug, DEBUG_STACK_SIZE);
    AppendTaskStackUsage(output, "Json", _taskJSONWriter, JSON_STACK_SIZE);
    AppendTaskStackUsage(output, "Remote", _taskRemote, REMOTE_STACK_SIZE);
    AppendTaskStackUsage(output, "Screen", _taskScreen, SCREEN_STACK_SIZE);
    AppendTaskStackUsage(output, "Serial", _taskSerial, DEFAULT_STACK_SIZE);
    AppendTaskStackUsage(output, "Color", _taskColorData, 4096);

    std::vector<TaskHandle_t> effectTasksSnapshot;
    {
        std::lock_guard<std::mutex> lock(_effectTasksMutex);
        effectTasksSnapshot = _vEffectTasks;
    }
    for (const auto& effectTask : effectTasksSnapshot)
    {
        const char* taskName = pcTaskGetName(effectTask);
        AppendTaskStackUsage(output, taskName ? taskName : "Effect", effectTask, DEFAULT_STACK_SIZE);
    }

    return output;
}

// Effect threads run with NET priority and on the NET core by default. It seems a sensible choice
//   because effect threads tend to pull things from the Internet that they want to show

TaskHandle_t NightDriverTaskManager::StartEffectThread(EffectTaskFunction function, LEDStripEffect* pEffect, const char* name, UBaseType_t priority, BaseType_t core)
{
    // We use a unique_ptr here to manage lifetime, and release() to cross the thread/task boundary.
    // The EffectTaskEntry method recaptures it in a unique_ptr to delete it as soon as it can.
    auto pTaskParams = std::make_unique<EffectTaskParams>(std::move(function), pEffect);
    TaskHandle_t effectTask = nullptr;

    Serial.print( str_sprintf(">> Launching %s Effect Thread.  Mem: %zu, LargestBlk: %zu, PSRAM Free: %zu/%zu, ", name, (size_t)ESP.getFreeHeap(), (size_t)ESP.getMaxAllocHeap(), (size_t)ESP.getFreePsram(), (size_t)ESP.getPsramSize()) );

    if (xTaskCreatePinnedToCore(EffectTaskEntry, name, DEFAULT_STACK_SIZE, pTaskParams.get(), priority, &effectTask, core) == pdPASS)
    {
        // Ownership transferred to the new task immediately on pdPASS.
        pTaskParams.release();
        std::lock_guard<std::mutex> lock(_effectTasksMutex);
        _vEffectTasks.push_back(effectTask);
    }
    else
    {
        debugE("Failed to create effect task '%s'", name ? name : "(null)");
    }

    CheckHeap();

    return effectTask;
}
