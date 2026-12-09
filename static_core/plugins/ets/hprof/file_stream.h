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

#ifndef PANDA_PLUGINS_ETS_HPROF_FILE_STREAM_H
#define PANDA_PLUGINS_ETS_HPROF_FILE_STREAM_H

#include <fstream>
#include <string>

#include "libarkbase/mem/mem.h"
#include "plugins/ets/hprof/stream.h"

namespace ark::ets::hprof {
class FileStream final : public Stream {
public:
    explicit FileStream(const std::string &fileName);
    ~FileStream() override;
    NO_COPY_SEMANTIC(FileStream);
    NO_MOVE_SEMANTIC(FileStream);

    void EndOfStream() override;

    // Get size of chunk
    uint64_t GetSize() override
    {
        static constexpr int FILE_CHUNK_SIZE = 1_MB;
        return FILE_CHUNK_SIZE;
    }

    // Writes the chunk of data into the stream
    bool WriteChunk(char *data, int32_t size) override;
    bool WriteBinBlock(char *data, int32_t size) override
    {
        return WriteChunk(data, size);
    }
    bool Good() override;

private:
    void Initialize(const std::string &fileName);
    std::pair<bool, std::string> FilePathValid(const std::string &fileName);
    std::fstream fileStream_;
};

class FileDescriptorStream final : public Stream {
public:
    explicit FileDescriptorStream(int32_t fd) : fd_(fd) {}
    ~FileDescriptorStream() override;
    NO_COPY_SEMANTIC(FileDescriptorStream);
    NO_MOVE_SEMANTIC(FileDescriptorStream);

    void EndOfStream() override;

    // Get chunk's size
    uint64_t GetSize() override
    {
        static constexpr int FILE_CHUNK_SIZE = 1_MB;
        return FILE_CHUNK_SIZE;
    }

    // Writes the chunk of data into the stream
    bool WriteChunk(char *data, int32_t size) override;
    bool WriteBinBlock(char *data, int32_t size) override;
    bool Good() override;

private:
    int32_t fd_;
};
}  // namespace ark::ets::hprof
#endif  // PANDA_PLUGINS_ETS_HPROF_FILE_STREAM_H
