/**
 * Copyright (c) 2025-2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "plugins/ets/hprof/heap_snapshot.h"
#include "runtime/include/runtime.h"
#include "runtime/include/thread_scopes.h"

namespace ark::test {
using DumpSnapShotOption = ark::ets::hprof::DumpSnapShotOption;
using PtThread = ark::tooling::PtThread;
using HeapProfiler = ark::ets::hprof::HeapProfiler;
using HeapSnapshot = ark::ets::hprof::HeapSnapshot;

class HeapSnapshotTest : public testing::Test {
public:
    void SetUp() override
    {
        RuntimeOptions options;
        options.SetShouldLoadBootPandaFiles(true);
        options.SetLoadRuntimes({"ets"});

        auto stdlib = std::getenv("PANDA_STD_LIB");
        if (stdlib == nullptr) {
            LOG(FATAL, DFX) << "PANDA_STD_LIB env variable should be set and point to etsstdlib.abc";
        }
        auto pandafile = std::getenv("ARK_GTEST_ABC_PATH");
        if (pandafile == nullptr) {
            LOG(FATAL, DFX) << "ARK_ETS_GTEST_ABC_PATH env variable should be set and point to call_backtrace.abc";
        }
        options.SetBootPandaFiles({stdlib});
        options.SetPandaFiles({pandafile});

        bool success = Runtime::Create(options);
        ASSERT_TRUE(success) << "Cannot create Runtime";
    }

    void TearDown() override
    {
        Runtime::Destroy();
    }
};

TEST_F(HeapSnapshotTest, DumpHeapSnapshotTest)
{
    const std::string fileName = "DumpHeapSnapshotTest.heapsnapshot";
    const mode_t fileMode = S_IRUSR | S_IWUSR;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    int fd = open(fileName.c_str(), O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, fileMode);
    ASSERT_GE(fd, 0);

    DumpSnapShotOption option;
    ManagedThread *thread = ManagedThread::GetCurrent();
    PtThread ptThread(thread);
    bool result = HeapProfiler::DumpHeapSnapshot(ptThread, option, fd);
    ASSERT_TRUE(result) << "DumpHeapSnapshot failed";
}

TEST_F(HeapSnapshotTest, RejectsInvalidThreadAndClosesDescriptor)
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    int fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
    ASSERT_GE(fd, 0);
    EXPECT_FALSE(HeapProfiler::DumpHeapSnapshot(PtThread::NONE, {}, fd));
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    int status = fcntl(fd, F_GETFD);
    const int error = errno;
    EXPECT_EQ(status, -1);
    EXPECT_EQ(error, EBADF);
}

TEST_F(HeapSnapshotTest, ReportsSnapshotWriteFailure)
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    int fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
    ASSERT_GE(fd, 0);
    EXPECT_FALSE(HeapProfiler::DumpHeapSnapshot({}, fd));
}

TEST_F(HeapSnapshotTest, MakeSnapshotTest)
{
    PandaVM *vm = ManagedThread::GetCurrent()->GetVM();
    {
        ScopedManagedCodeThread sm(ManagedThread::GetCurrent());
        // run full GC
        GCTask task(GCTaskCause::EXPLICIT_CAUSE);
        vm->GetGC()->WaitForGCInManaged(task);
    }
    vm->GetRendezvous()->SafepointBegin();

    HeapProfiler &heapProfiler = HeapProfiler::GetInstance();
    DumpSnapShotOption option;
    auto snapshot = std::make_unique<HeapSnapshot>(heapProfiler.GetEntryIdMap(), heapProfiler.GetStringTable(), option);

    snapshot->BuildUp();
    const size_t nodeCount = snapshot->GetNodeCount();
    const size_t edgeCount = snapshot->GetEdgeCount();

    HeapProfiler::DisableHeapProfiler();
    vm->GetRendezvous()->SafepointEnd();

    ASSERT_GT(nodeCount, 0U);
    ASSERT_GT(edgeCount, 0U);
}
}  // namespace ark::test
