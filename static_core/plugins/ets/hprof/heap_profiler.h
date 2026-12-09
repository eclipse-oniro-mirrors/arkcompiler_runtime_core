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

#ifndef PANDA_PLUGINS_ETS_HPROF_HEAP_PROFILER_H
#define PANDA_PLUGINS_ETS_HPROF_HEAP_PROFILER_H

#include "plugins/ets/hprof/string_hashmap.h"
#include "runtime/include/tooling/pt_thread.h"

namespace ark::ets::hprof {
using NodeId = uint32_t;
using PtThread = tooling::PtThread;

struct DumpSnapShotOption {
    bool captureNumericValue = false;  // heapdump add numeric object.
};

class EntryIdMap {
public:
    EntryIdMap() = default;
    ~EntryIdMap() = default;
    NO_COPY_SEMANTIC(EntryIdMap);
    NO_MOVE_SEMANTIC(EntryIdMap);

    static constexpr uint64_t SEQ_STEP = 2;
    std::pair<bool, NodeId> FindId(ObjectHeader *objectHeader);
    NodeId FindOrInsertNodeId(ObjectHeader *objectHeader);
    bool InsertId(ObjectHeader *objectHeader, NodeId id);
    bool EraseId(ObjectHeader *objectHeader);

    NodeId GetNextId()
    {
        nextId_ += SEQ_STEP;
        return nextId_ - SEQ_STEP;
    }
    NodeId GetLastId() const
    {
        return nextId_ - SEQ_STEP;
    }
    size_t GetIdCount() const
    {
        return idMap_.size();
    }
    std::unordered_map<ObjectHeader *, NodeId> &GetIdMap()
    {
        return idMap_;
    }
    NodeId GetId() const
    {
        return nextId_;
    }
    void SetId(NodeId id)
    {
        nextId_ = id;
    }
    void Clear()
    {
        idMap_.clear();
    }

private:
    NodeId nextId_ {3U};  // 1 is reversed for the SyntheticRoot
    std::unordered_map<ObjectHeader *, NodeId> idMap_ {};
};

class HeapProfiler {
public:
    static HeapProfiler &GetInstance()
    {
        static HeapProfiler instance;
        return instance;
    }

    static PANDA_PUBLIC_API bool DumpHeapSnapshot(const DumpSnapShotOption &option, int32_t fd);
    static PANDA_PUBLIC_API bool DumpHeapSnapshot(PtThread thread, const DumpSnapShotOption &option, int32_t fd);
    static PANDA_PUBLIC_API void DisableHeapProfiler();

    EntryIdMap *GetEntryIdMap()
    {
        return &entryIdMap_;
    }
    StringHashMap *GetStringTable()
    {
        return &stringTable_;
    }
    void Reset()
    {
        entryIdMap_.Clear();
        stringTable_.Clear();
    }

private:
    HeapProfiler() = default;
    ~HeapProfiler() = default;
    NO_COPY_SEMANTIC(HeapProfiler);
    NO_MOVE_SEMANTIC(HeapProfiler);

    EntryIdMap entryIdMap_;
    StringHashMap stringTable_;
};
}  // namespace ark::ets::hprof
#endif  // PANDA_PLUGINS_ETS_HPROF_HEAP_PROFILER_H
