//+--------------------------------------------------------------------------
//
// File:        jsonserializer.cpp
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
//   Implementations for some of the functions declared in jsonserializer.h
//
// History:     Apr-18-2023         Rbergen     Created
//---------------------------------------------------------------------------

#include "globals.h"


#include <functional>
#include <memory>
#include "userfs.h"

#include "jsonserializer.h"
#include "soundanalyzer.h"
#include "systemcontainer.h"
#include "taskmgr.h"

#if USE_PSRAM

    struct JsonPsramAllocator : ArduinoJson::Allocator
    {
        void* allocate(size_t size) override
        {
            return ps_malloc(size);
        }

        void deallocate(void* pointer) override
        {
            free(pointer);
        }

        void* reallocate(void* ptr, size_t new_size) override {
            return ps_realloc(ptr, new_size);
        }
    };

    JsonDocument CreateJsonDocument()
    {
        static auto jsonPsramAllocator = JsonPsramAllocator();

        return JsonDocument(&jsonPsramAllocator);
    }

#else

    JsonDocument CreateJsonDocument()
    {
        return JsonDocument();
    }

#endif

// SetIfNotOverflowed
//
// This function attempts to set the content of a JsonObject from a JsonDocument, provided the document
// has not overflowed. It takes three parameters:
// - A reference to a JsonDocument (jsonDoc).
// - A reference to a JsonObject (jsonObject).
// - An optional C-string (location) that indicates the location in the code where the function is called.
//
// If the JsonDocument has overflowed, the function logs an error message (including the location if provided)
// and returns false. If the document has not overflowed, the function sets the JsonObject's content to the
// document's content and returns true.

bool SetIfNotOverflowed(JsonDocument& jsonDoc, JsonObject& jsonObject, const char* location)
{
    if (jsonDoc.overflowed())
    {
        if (location)
            debugE("JSON document overflowed at: %s", location);
        else
            debugE("JSON document overflowed");

        return false;
    }

    return jsonObject.set(jsonDoc.as<JsonObjectConst>());
}

namespace ArduinoJson
{
    bool Converter<CRGB>::toJson(const CRGB& color, JsonVariant dst)
    {
        return dst.set(toUint32(color));
    }

    CRGB Converter<CRGB>::fromJson(JsonVariantConst src)
    {
        return CRGB(src.as<uint32_t>());
    }

    bool Converter<CRGB>::checkJson(JsonVariantConst src)
    {
        return src.is<uint32_t>();
    }

    bool Converter<CRGBPalette16>::toJson(const CRGBPalette16& palette, JsonVariant dst)
    {
        auto doc = CreateJsonDocument();

        JsonArray colors = doc.to<JsonArray>();

        for (auto& color: palette.entries)
        {
            if (!colors.add(color))
                return false;
        }

        return dst.set(doc);
    }

    CRGBPalette16 Converter<CRGBPalette16>::fromJson(JsonVariantConst src)
    {
        CRGB colors[16]{};
        size_t colorIndex = 0;

        JsonArrayConst componentsArray = src.as<JsonArrayConst>();
        for (JsonVariantConst value : componentsArray)
        {
            if (colorIndex >= 16)
                break;
            colors[colorIndex++] = value.as<CRGB>();
        }

        return CRGBPalette16(colors);
    }

    bool Converter<CRGBPalette16>::checkJson(JsonVariantConst src)
    {
        return src.is<JsonArrayConst>() && src.as<JsonArrayConst>().size() == 16;
    }
}

struct JSONWriter::WriterEntry
{
    std::atomic_bool flag = false;
    std::function<void()> writer;

    explicit WriterEntry(std::function<void()> writer) :
        writer(std::move(writer))
    {}
};

JSONWriter::JSONWriter() {}
JSONWriter::~JSONWriter() {}

bool BoolFromText(const String& text)
{
    return text == "true" || strtol(text.c_str(), nullptr, 10);
}

bool LoadJSONFile(const String & fileName, JsonDocument& jsonDoc)
{
    bool jsonReadSuccessful = false;

    auto file = UserFS.open(fileName);
    if (!file)
    {
        const String bakFileName = fileName + ".bak";
        if (UserFS.exists(bakFileName))
        {
            debugW("Primary JSON file %s missing; recovering backup %s", fileName.c_str(), bakFileName.c_str());
            if (UserFS.rename(bakFileName, fileName))
                file = UserFS.open(fileName);
            else
                file = UserFS.open(bakFileName);
        }
    }

    if (file)
    {
        if (file.size() > 0)
        {
            debugI("Attempting to read JSON file %s", fileName.c_str());

            DeserializationError error = deserializeJson(jsonDoc, file);

            if (error == DeserializationError::NoMemory)
            {
                debugW("Out of memory reading JSON from file %s", fileName.c_str());
            }
            else if (error == DeserializationError::Ok)
            {
                jsonReadSuccessful = true;
            }
            else
            {
                debugW("Error with code %d occurred while deserializing JSON from file %s", to_value(error.code()), fileName.c_str());
            }
        }

        file.close();
    }

    return jsonReadSuccessful;
}

bool SaveToJSONFile(const String & fileName, IJSONSerializable& object)
{
    auto jsonDoc = CreateJsonDocument();
    auto jsonObject = jsonDoc.to<JsonObject>();

    if (!object.SerializeToJSON(jsonObject))
    {
        debugE("Could not serialize object to JSON, skipping write to %s!", fileName.c_str());
        return false;
    }

    const size_t expectedBytes = measureJson(jsonDoc);
    if (expectedBytes == 0)
    {
        debugE("Serialized JSON for %s is empty, skipping write!", fileName.c_str());
        return false;
    }

    const String tmpFileName = fileName + ".tmp";

#if ENABLE_AUDIO
    g_Analyzer.Pause();
#endif
    auto file = UserFS.open(tmpFileName, FILE_WRITE);

    if (!file)
    {
        debugE("Unable to open temp file %s to write JSON!", tmpFileName.c_str());
#if ENABLE_AUDIO
        g_Analyzer.Resume();
#endif
        return false;
    }

    size_t bytesWritten = serializeJson(jsonDoc, file);
    debugI("Number of bytes written to JSON file %s: %zu (expected %zu)", fileName.c_str(), (size_t)bytesWritten, (size_t)expectedBytes);

    file.flush();
    file.close();

    if (bytesWritten != expectedBytes)
    {
        debugE("Incomplete JSON write to %s (%zu/%zu bytes), keeping previous file!", fileName.c_str(), (size_t)bytesWritten, (size_t)expectedBytes);
        UserFS.remove(tmpFileName);
#if ENABLE_AUDIO
        g_Analyzer.Resume();
#endif
        return false;
    }

    const String bakFileName = fileName + ".bak";
    bool hasBackup = false;
    if (UserFS.exists(fileName))
    {
        UserFS.remove(bakFileName);
        if (!UserFS.rename(fileName, bakFileName))
        {
            debugE("Unable to back up %s to %s before replacing!", fileName.c_str(), bakFileName.c_str());
            UserFS.remove(tmpFileName);
#if ENABLE_AUDIO
            g_Analyzer.Resume();
#endif
            return false;
        }
        hasBackup = true;
    }

    const bool renamed = UserFS.rename(tmpFileName, fileName);
    if (!renamed)
    {
        debugE("Unable to replace %s with %s!", fileName.c_str(), tmpFileName.c_str());
        UserFS.remove(tmpFileName);
        if (hasBackup)
            UserFS.rename(bakFileName, fileName);
#if ENABLE_AUDIO
        g_Analyzer.Resume();
#endif
        return false;
    }

    if (hasBackup)
        UserFS.remove(bakFileName);

#if ENABLE_AUDIO
    g_Analyzer.Resume();
#endif

    return true;
}

bool RemoveJSONFile(const String & fileName)
{
#if ENABLE_AUDIO
    g_Analyzer.Pause();
#endif
    // Remove any leftover backup FIRST so a concurrent LoadJSONFile() cannot
    // recover the backup between removing the primary and checking for .bak.
    const String bakFileName = fileName + ".bak";
    bool bakRemoved = true;
    if (UserFS.exists(bakFileName))
        bakRemoved = UserFS.remove(bakFileName);
    const bool primaryRemoved = UserFS.remove(fileName);
#if ENABLE_AUDIO
    g_Analyzer.Resume();
#endif
    return primaryRemoved && bakRemoved;
}

size_t JSONWriter::RegisterWriter(const std::function<void()>& writer)
{
    // Add a writer to the collection. Returns the index of the added writer, for use with FlagWriter()

    std::lock_guard<std::mutex> lock(writersMutex);
    // Add the writer with its flag unset
    writers.push_back(std::make_shared<WriterEntry>(writer));
    return writers.size() - 1;
}

void JSONWriter::FlagWriter(size_t index)
{
    // Flag a writer for invocation and wake up the task that calls them
    std::shared_ptr<WriterEntry> entry;
    {
        std::lock_guard<std::mutex> lock(writersMutex);
        // Check if we received a valid writer index
        if (index >= writers.size())
            return;
        entry = writers[index];
    }

    entry->flag.store(true);
    latestFlagMs.store(millis());

    g_ptrSystem->GetTaskManager().NotifyJSONWriterThread();
}

void JSONWriter::FlushWrites(bool halt)
{
    // Flush pending writes now

    flushRequested.store(true);
    haltWrites.store(halt);

    g_ptrSystem->GetTaskManager().NotifyJSONWriterThread();
}

// JSONWriterTaskEntry
//
// Invoke functions that write serialized JSON objects to UserFS at request, with some delay
void IRAM_ATTR JSONWriterTaskEntry(void *)
{
    for(;;)
    {
        TickType_t notifyWait = portMAX_DELAY;

        for (;;)
        {
            // Wait until we're woken up by a writer being flagged, or until we've reached the hold point
            ulTaskNotifyTake(pdTRUE, notifyWait);

            if (!g_ptrSystem->HasJSONWriter())
                continue;

            auto& jsonWriter = g_ptrSystem->GetJSONWriter();

            // If a flush was requested then we execute pending writes now
            if (jsonWriter.flushRequested.load())
            {
                jsonWriter.flushRequested.store(false);
                break;
            }

            // If writes are halted, we don't do anything
            if (jsonWriter.haltWrites.load())
                continue;

            unsigned long holdUntil = jsonWriter.latestFlagMs.load() + JSON_WRITER_DELAY;
            unsigned long now = millis();
            if (now >= holdUntil)
                break;

            notifyWait = pdMS_TO_TICKS(holdUntil - now);
        }

        std::vector<std::shared_ptr<JSONWriter::WriterEntry>> writersSnapshot;
        {
            auto& jsonWriter = g_ptrSystem->GetJSONWriter();
            std::lock_guard<std::mutex> lock(jsonWriter.writersMutex);
            writersSnapshot = jsonWriter.writers;
        }
        for (auto &entryPtr : writersSnapshot)
        {
            auto& entry = *entryPtr;
            // Unset flag before we do the actual write. This makes that we don't miss another flag raise if it happens while reading
            if (entry.flag.exchange(false))
                entry.writer();
        }
    }
}

uint32_t toUint32(const CRGB& color)
{
    return (uint32_t)((color.r << 16) | (color.g << 8) | color.b);
}
