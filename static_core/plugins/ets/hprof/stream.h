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

#ifndef PANDA_PLUGINS_ETS_HPROF_STREAM_H
#define PANDA_PLUGINS_ETS_HPROF_STREAM_H

#include <cstdint>

#include "libarkbase/macros.h"

namespace ark::ets::hprof {
class Stream {
public:
    Stream() = default;
    virtual ~Stream() = default;
    NO_COPY_SEMANTIC(Stream);
    NO_MOVE_SEMANTIC(Stream);

    virtual void EndOfStream() = 0;

    // Get chunk's size
    virtual uint64_t GetSize() = 0;

    // Writes the chunk of data into the stream
    virtual bool WriteChunk(char *data, int32_t size) = 0;
    virtual bool WriteBinBlock(char *data, int32_t size) = 0;
    virtual bool Good() = 0;
};
}  // namespace ark::ets::hprof
#endif  // PANDA_PLUGINS_ETS_HPROF_STREAM_H
