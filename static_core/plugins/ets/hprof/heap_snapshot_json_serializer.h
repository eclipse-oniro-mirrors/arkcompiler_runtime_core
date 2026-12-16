/**
 * Copyright (c) 2025-2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef PANDA_PLUGINS_ETS_HPROF_HEAP_SNAPSHOT_JSON_SERIALIZER_H
#define PANDA_PLUGINS_ETS_HPROF_HEAP_SNAPSHOT_JSON_SERIALIZER_H

#include <string_view>

#include "libarkbase/utils/logger.h"
#include "plugins/ets/hprof/file_stream.h"

namespace ark::ets::hprof {
class HeapSnapshot;
class TraceNode;

class StreamWriter {
public:
    explicit StreamWriter(Stream *stream) : stream_(stream), chunkSize_(stream->GetSize()), chunk_(chunkSize_) {}

    void WriteString(const std::string &str)
    {
        auto len = str.size();
        ASSERT(len <= static_cast<size_t>(INT_MAX));
        if (len == 0) {
            return;
        }
        const char *cur = str.c_str();
        size_t offset = 0;
        while (offset < len) {
            int dstSize = chunkSize_ - current_;
            int writeSize = std::min(static_cast<int>(len - offset), dstSize);
            ASSERT(writeSize > 0);
            // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
            if (memcpy_s(chunk_.data() + current_, dstSize, cur + offset, writeSize) != EOK) {
                LOG(FATAL, DFX) << "memcpy_s failed";
            }
            offset += writeSize;
            current_ += writeSize;
            MaybeWriteChunk();
        }
    }

    void WriteChar(char c)
    {
        ASSERT(c != '\0');
        ASSERT(current_ < chunkSize_);
        chunk_[current_++] = c;
        MaybeWriteChunk();
    }

    void WriteNumber(uint64_t num)
    {
        WriteString(std::to_string(num));
    }

    bool End()
    {
        if (current_ > 0) {
            WriteChunk();
        }
        stream_->EndOfStream();
        return success_;
    }

private:
    void MaybeWriteChunk()
    {
        ASSERT(current_ <= chunkSize_);
        if (current_ == chunkSize_) {
            WriteChunk();
        }
    }

    void WriteChunk()
    {
        success_ = success_ && stream_->WriteChunk(chunk_.data(), current_);
        current_ = 0;
    }

    Stream *stream_ {nullptr};
    int chunkSize_ {0};
    std::vector<char> chunk_;
    int current_ {0};
    bool success_ {true};
};

class HeapSnapshotJsonSerializer {
public:
    explicit HeapSnapshotJsonSerializer() = default;
    ~HeapSnapshotJsonSerializer() = default;
    NO_MOVE_SEMANTIC(HeapSnapshotJsonSerializer);
    NO_COPY_SEMANTIC(HeapSnapshotJsonSerializer);
    static bool Serialize(HeapSnapshot *snapshot, Stream *stream);

private:
    static constexpr char ASCII_US = 31;
    static constexpr char ASCII_DEL = 127;

    // For ConvertUtf8ToUnicodeChar
    static constexpr int32_t INVALID_UTF8 = -1;
    static constexpr uint8_t BIT_MASK_1 = 0x80;
    static constexpr uint8_t BIT_MASK_2 = 0xC0;
    static constexpr uint8_t BIT_MASK_3 = 0xE0;
    static constexpr uint8_t BIT_MASK_4 = 0xF0;
    static constexpr uint8_t BIT_MASK_5 = 0xF8;
    static constexpr size_t MASK_4BIT = 0x0f;
    static constexpr size_t MASK_5BIT = 0x1f;
    static constexpr size_t MASK_6BIT = 0x3f;
    static constexpr size_t DATA_WIDTH = 6;
    enum UtfLength : uint8_t { ONE = 1, TWO = 2, THREE = 3, FOUR = 4 };
    enum UtfOffset : uint8_t { SIX = 6, TEN = 10, TWELVE = 12, EIGHTEEN = 18 };

    static std::pair<int32_t, size_t> ConvertUtf8ToUnicodeChar(const uint8_t *utf8, size_t maxLen);

    static void SerializeSnapshotHeader(HeapSnapshot *snapshot, StreamWriter *writer);
    static void SerializeNodes(HeapSnapshot *snapshot, StreamWriter *writer);
    static void SerializeEdges(HeapSnapshot *snapshot, StreamWriter *writer);
    static void SerializeTraceFunctionInfo(HeapSnapshot *snapshot, StreamWriter *writer);
    static void SerializeTraceTree(HeapSnapshot *snapshot, StreamWriter *writer);
    static void SerializeSamples(HeapSnapshot *snapshot, StreamWriter *writer);
    static void SerializeLocations(StreamWriter *writer);
    static void SerializeStringTable(HeapSnapshot *snapshot, StreamWriter *writer);
    static void SerializeString(std::string *str, StreamWriter *writer);
    static size_t SerializeUtf8Char(std::string_view value, StreamWriter *writer);
    static void SerializeUnicodeChar(uint32_t unicodeChar, StreamWriter *writer);
    static void SerializerSnapshotClosure(StreamWriter *writer);
};
}  // namespace ark::ets::hprof
#endif  // PANDA_PLUGINS_ETS_HPROF_HEAP_SNAPSHOT_JSON_SERIALIZER_H
