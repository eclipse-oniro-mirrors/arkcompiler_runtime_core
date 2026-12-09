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

#include "plugins/ets/hprof/heap_profiler.h"
#include "plugins/ets/hprof/heap_snapshot.h"
#include "plugins/ets/hprof/heap_snapshot_json_serializer.h"
#include "runtime/include/panda_vm.h"
#include "runtime/mem/rendezvous.h"

namespace ark::ets::hprof {
std::pair<bool, NodeId> EntryIdMap::FindId(ObjectHeader *objectHeader)
{
    const auto it = idMap_.find(objectHeader);
    if (it == idMap_.end()) {
        // return nextId if entry not exits
        return std::make_pair(false, GetNextId());
    }
    return std::make_pair(true, it->second);
}

NodeId EntryIdMap::FindOrInsertNodeId(ObjectHeader *objectHeader)
{
    const auto it = idMap_.find(objectHeader);
    if (it != idMap_.end()) {
        return it->second;
    }
    NodeId id = GetNextId();
    idMap_.emplace(objectHeader, id);
    return id;
}

bool EntryIdMap::InsertId(ObjectHeader *objectHeader, NodeId id)
{
    auto [iter, inserted] = idMap_.insert_or_assign(objectHeader, id);
    return inserted;
}

bool EntryIdMap::EraseId(ObjectHeader *objectHeader)
{
    return idMap_.erase(objectHeader) > 0;
}

/* static */
bool HeapProfiler::DumpHeapSnapshot(const DumpSnapShotOption &option, int32_t fd)
{
    return DumpHeapSnapshot(PtThread(ManagedThread::GetCurrent()), option, fd);
}

/* static */
bool HeapProfiler::DumpHeapSnapshot(PtThread thread, const DumpSnapShotOption &option, int32_t fd)
{
    if (fd < 0) {
        return false;
    }
    FileDescriptorStream fdStream(fd);
    auto *current = ManagedThread::GetCurrent();
    if (current == nullptr || current != thread.GetManagedThread()) {
        return false;
    }
    auto *vm = current->GetVM();
    if (vm == nullptr || vm->GetGC() == nullptr ||
        vm->GetLanguageContext().GetLanguage() != panda_file::SourceLang::ETS) {
        return false;
    }

    ScopedChangeMutatorStatus running(current, MutatorStatus::RUNNING);
    if (!vm->GetGC()->WaitForGCInManaged(GCTask(GCTaskCause::EXPLICIT_CAUSE))) {
        return false;
    }
    ScopedSuspendAllThreadsRunning suspend(vm->GetRendezvous());
    HeapProfiler &heapProfiler = GetInstance();
    HeapSnapshot snapshot(heapProfiler.GetEntryIdMap(), heapProfiler.GetStringTable(), option);
    bool result = snapshot.BuildUp() && HeapSnapshotJsonSerializer::Serialize(&snapshot, &fdStream);
    DisableHeapProfiler();
    return result;
}

/* static */
void HeapProfiler::DisableHeapProfiler()
{
    HeapProfiler &heapProfiler = GetInstance();
    heapProfiler.Reset();
}
}  // namespace ark::ets::hprof
