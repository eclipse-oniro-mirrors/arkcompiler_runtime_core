/**
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#include <cstdlib>
#include <iostream>

#include <gtest/gtest.h>

#include "plugins/ets/runtime/ets_coroutine.h"
#include "plugins/ets/runtime/ets_vm.h"
#include "plugins/ets/runtime/types/ets_array.h"
#include "plugins/ets/runtime/types/ets_class.h"
#include "plugins/ets/runtime/types/ets_object.h"
#include "runtime/include/coretypes/array.h"
#include "runtime/include/gc_task.h"
#include "runtime/include/runtime.h"
#include "runtime/include/thread_scopes.h"
#include "runtime/mem/gc/gc.h"

namespace ark::test {

namespace {
// Values mirror the production idle-GC gates defined in PandaEtsVM (ets_vm.h).
// The short idle GC is a young collection: the loop must be predicted to sleep more than 50 ms
// with 4 recorded samples of at least 10 ms idle and at most 1 ms busy time each, and two short
// idle GCs are at least 8 s apart. The long idle GC is a tenured collection: it needs a
// sustained idle window of 15 s in the foreground or 4 s in the background with a bounded share
// of busy time and wakeups, and a busy burst longer than 50 ms interrupts the window.
constexpr int64_t SHORT_SLEEP_MS = 5;
constexpr int64_t GOOD_SLEEP_MS = 2000;
constexpr int64_t BUSY_MS = 50;
constexpr int64_t BURST_BUSY_MS = 60;
constexpr int64_t NO_BUSY_MS = 0;
constexpr int64_t NO_SLEEP_MS = 0;
constexpr int64_t START_TIME_MS = 1000;

// Simulated event loop iteration counts. Every iteration records one sample and advances the
// simulated clock by one idle period; the first iteration also initializes the heap baseline,
// so the 4-sample statistics window opens on the 5th iteration.
constexpr int ITERS_BELOW_SAMPLE_REQUIREMENT = 3;  // One iteration less than the 4 samples required
constexpr int ITERS_TO_FILL_SAMPLE_WINDOW = 5;     // Baseline iteration plus the 4 samples required
// The short idle GC fires once the sample window is open and the heap has grown
constexpr int ITERS_TO_SHORT_TRIGGER = 4;
// Iterations after a short idle GC that are throttled by the 8 s minimal interval
constexpr int ITERS_SHORT_THROTTLED = 2;
// Iterations for the sustained idle window to reach 15 s after the short idle GC fired
constexpr int ITERS_TO_LONG_TRIGGER = 4;
// Iterations for the re-accumulated samples to fire another short idle GC while the long one
// is re-arming; proves the short and long bookkeeping are independent
constexpr int ITERS_SHORT_RETRIGGER = 5;
constexpr int ITERS_LONG_IDLE_FOREGROUND = 9;  // Covers the whole 15 s window with no GC fired
constexpr int ITERS_LONG_IDLE_BACKGROUND = 3;  // The 4 s background window fits into 3 idle periods
}  // namespace

class IdleGcCounter : public mem::GCListener {
public:
    void GCStarted(const GCTask &task, [[maybe_unused]] size_t heapSize) override
    {
        if (task.reason == GCTaskCause::IDLE_YOUNG_CAUSE) {
            ++shortStartedCount_;
        } else if (task.reason == GCTaskCause::IDLE_CAUSE) {
            ++longStartedCount_;
        }
    }

    void GCFinished(const GCTask &task, [[maybe_unused]] size_t heapSizeBeforeGc, size_t heapSize) override
    {
        if (task.reason == GCTaskCause::IDLE_CAUSE) {
            ++longFinishedCount_;
            footprintBeforeGc_ = heapSizeBeforeGc;
            footprintAfterGc_ = heapSize;
        }
    }

    size_t GetShortStartedCount() const
    {
        return shortStartedCount_;
    }

    size_t GetLongStartedCount() const
    {
        return longStartedCount_;
    }

    size_t GetFootprintBeforeGc() const
    {
        return footprintBeforeGc_;
    }

    size_t GetFootprintAfterGc() const
    {
        return footprintAfterGc_;
    }

private:
    size_t shortStartedCount_ {0};
    size_t longStartedCount_ {0};
    size_t longFinishedCount_ {0};
    size_t footprintBeforeGc_ {0};
    size_t footprintAfterGc_ {0};
};

class IdleGcTest : public testing::Test {
public:
    IdleGcTest()
    {
        RuntimeOptions options;
        options.SetCompilerEnableJit(false);
        options.SetShouldLoadBootPandaFiles(true);
        options.SetShouldInitializeIntrinsics(true);
        options.SetGcType("g1-gc");
        options.SetLoadRuntimes({"ets"});
        options.SetGcTriggerType("debug-never");
        options.SetRunGcInPlace(true);

        auto *stdlib = std::getenv("PANDA_STD_LIB");
        if (stdlib == nullptr) {
            std::cerr << "PANDA_STD_LIB env variable should be set and point to etsstdlib.abc" << std::endl;
            std::abort();
        }
        options.SetBootPandaFiles({stdlib});

        Runtime::Create(options);
        GetEtsVm()->GetGC()->AddListener(&counter_);
    }

    ~IdleGcTest() override
    {
        Runtime::Destroy();
    }

    NO_COPY_SEMANTIC(IdleGcTest);
    NO_MOVE_SEMANTIC(IdleGcTest);

    static ets::PandaEtsVM *GetEtsVm()
    {
        return static_cast<ets::PandaEtsVM *>(Runtime::GetCurrent()->GetPandaVM());
    }

    // The total footprint of the allocated garbage is well above the 1 MB minimal heap growth
    // required for the idle GC to be worth triggering
    static constexpr size_t GARBAGE_ARRAY_LENGTH = 8192;
    static constexpr size_t GARBAGE_ARRAY_COUNT = 64;

    // Allocates unreferenced non-movable arrays to grow the heap footprint; a young collection
    // cannot reclaim them, so both idle tiers stay worth triggering
    static void AllocGarbage()
    {
        auto *vm = GetEtsVm();
        const uint8_t *descriptor = vm->GetLanguageContext().GetStringArrayClassDescriptor();
        ets::EtsClass *klass = vm->GetClassLinker()->GetClass(reinterpret_cast<const char *>(descriptor));
        ASSERT_NE(klass, nullptr);
        for (size_t i = 0; i < GARBAGE_ARRAY_COUNT; i++) {
            auto *array = ets::EtsArray::FromEtsObject(ets::EtsObject::FromCoreType(coretypes::Array::Create(
                klass->GetRuntimeClass(), GARBAGE_ARRAY_LENGTH, SpaceType::SPACE_TYPE_NON_MOVABLE_OBJECT)));
            ASSERT_NE(array, nullptr);
        }
    }

    // Simulates one event loop iteration: busyMs of event processing followed by idleMs of sleep
    // with the runner-predicted sleepTimeMs. The first iteration also initializes the heap baseline
    static void SimulateIdleIteration(ets::PandaEtsVM *vm, int64_t *nowMs, int64_t busyMs, int64_t idleMs,
                                      int64_t sleepTimeMs)
    {
        *nowMs += busyMs;
        vm->NotifyIdleState(true, *nowMs, sleepTimeMs);
        *nowMs += idleMs;
        vm->NotifyIdleState(false, *nowMs, NO_SLEEP_MS);
    }

    size_t GetShortIdleGcCount() const
    {
        return counter_.GetShortStartedCount();
    }

    size_t GetLongIdleGcCount() const
    {
        return counter_.GetLongStartedCount();
    }

    size_t GetFootprintBeforeGc() const
    {
        return counter_.GetFootprintBeforeGc();
    }

    size_t GetFootprintAfterGc() const
    {
        return counter_.GetFootprintAfterGc();
    }

private:
    IdleGcCounter counter_;
};

TEST_F(IdleGcTest, NoShortTriggerWhenSleepTooShort)
{
    auto *vm = GetEtsVm();
    ScopedManagedCodeThread managedScope(ManagedThread::GetCurrent());

    int64_t nowMs = START_TIME_MS;
    for (int i = 0; i < ITERS_TO_FILL_SAMPLE_WINDOW; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, SHORT_SLEEP_MS);
    }
    EXPECT_EQ(GetShortIdleGcCount(), 0U);
}

TEST_F(IdleGcTest, NoShortTriggerWithoutEnoughSamples)
{
    auto *vm = GetEtsVm();
    ScopedManagedCodeThread managedScope(ManagedThread::GetCurrent());

    int64_t nowMs = START_TIME_MS;
    for (int i = 0; i < ITERS_BELOW_SAMPLE_REQUIREMENT; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetShortIdleGcCount(), 0U);
    EXPECT_EQ(GetLongIdleGcCount(), 0U);
}

TEST_F(IdleGcTest, NoShortTriggerWhenBusy)
{
    auto *vm = GetEtsVm();
    ScopedManagedCodeThread managedScope(ManagedThread::GetCurrent());

    int64_t nowMs = START_TIME_MS;
    for (int i = 0; i < ITERS_TO_FILL_SAMPLE_WINDOW; i++) {
        SimulateIdleIteration(vm, &nowMs, BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetShortIdleGcCount(), 0U);
}

TEST_F(IdleGcTest, NoTriggerWithoutHeapGrowth)
{
    auto *vm = GetEtsVm();
    ScopedManagedCodeThread managedScope(ManagedThread::GetCurrent());

    int64_t nowMs = START_TIME_MS;
    for (int i = 0; i < ITERS_LONG_IDLE_FOREGROUND; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetShortIdleGcCount(), 0U);
    EXPECT_EQ(GetLongIdleGcCount(), 0U);
}

TEST_F(IdleGcTest, NoTriggerWhenPostponed)
{
    auto *vm = GetEtsVm();
    ScopedManagedCodeThread managedScope(ManagedThread::GetCurrent());

    int64_t nowMs = START_TIME_MS;
    SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    AllocGarbage();

    vm->GetGC()->PostponeGCStart();
    // The fourth iteration opens the sample window, so the short idle GC is fully eligible
    // at 9 s while the postpone is active: only the postpone guard keeps it silent
    for (int i = 0; i < ITERS_TO_SHORT_TRIGGER; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetShortIdleGcCount(), 0U);
    EXPECT_EQ(GetLongIdleGcCount(), 0U);

    // The first iteration after the postpone ends fires the short idle GC
    vm->GetGC()->PostponeGCEnd();
    SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    EXPECT_EQ(GetShortIdleGcCount(), 1U);

    // The short GC rebased lastYoungGcFootprint_ to the post-GC footprint: grow the heap
    // again so the heap-growth gate is open and the following iterations are throttled by
    // the minimal interval only
    AllocGarbage();
    for (int i = 0; i < ITERS_SHORT_THROTTLED; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetShortIdleGcCount(), 1U);
    EXPECT_EQ(GetLongIdleGcCount(), 0U);
}

TEST_F(IdleGcTest, ShortIdleGcIsYoung)
{
    auto *vm = GetEtsVm();
    ScopedManagedCodeThread managedScope(ManagedThread::GetCurrent());

    int64_t nowMs = START_TIME_MS;
    SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    AllocGarbage();

    // The sample window opens on the 5th iteration and the young idle GC fires right there;
    // the long idle window has not accumulated yet, so no tenured GC is triggered
    for (int i = 0; i < ITERS_TO_SHORT_TRIGGER; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetShortIdleGcCount(), 1U);
    EXPECT_EQ(GetLongIdleGcCount(), 0U);

    // The short GC rebased lastYoungGcFootprint_ to the post-GC footprint: grow the heap
    // again so the heap-growth gate is open and the next iterations are throttled by the
    // minimal interval only
    AllocGarbage();
    for (int i = 0; i < ITERS_SHORT_THROTTLED; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetShortIdleGcCount(), 1U);
    EXPECT_EQ(GetLongIdleGcCount(), 0U);
}

TEST_F(IdleGcTest, NoShortRetriggerAfterCooldownWithoutHeapGrowth)
{
    auto *vm = GetEtsVm();
    ScopedManagedCodeThread managedScope(ManagedThread::GetCurrent());

    // One-second idle steps: the 8 s short cooldown expires at 13 s while the 15 s long
    // window (opened at 1 s) is still ineligible, so the young GC baseline is checked
    // without a long GC refreshing it in between
    constexpr int64_t STEP_MS = 1000;
    constexpr int ITERS_TO_OPEN_WINDOW = 4;  // The 4th sample opens the window: the GC fires at 5 s
    constexpr int ITERS_TO_CROSS_COOLDOWN = 8;
    int64_t nowMs = START_TIME_MS;
    SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, STEP_MS, STEP_MS);
    AllocGarbage();

    // The first collection is the young one: the short idle GC fires at 5 s
    for (int i = 0; i < ITERS_TO_OPEN_WINDOW; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, STEP_MS, STEP_MS);
    }
    EXPECT_EQ(GetShortIdleGcCount(), 1U);
    EXPECT_EQ(GetLongIdleGcCount(), 0U);

    // Cross the minimal interval without new allocation: the young-baseline gate keeps the
    // short idle GC silent even past the cooldown, and the long idle window is not mature
    // yet, so only the young baseline is responsible for the silence
    for (int i = 0; i < ITERS_TO_CROSS_COOLDOWN; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, STEP_MS, STEP_MS);
    }
    EXPECT_EQ(GetShortIdleGcCount(), 1U);
    EXPECT_EQ(GetLongIdleGcCount(), 0U);
}

TEST_F(IdleGcTest, NoLongTriggerWhenPostponedInBackground)
{
    auto *vm = GetEtsVm();
    ScopedManagedCodeThread managedScope(ManagedThread::GetCurrent());

    int64_t nowMs = START_TIME_MS;
    // A zero predicted sleep keeps the short tier out of the picture: the long one is
    // under test here
    SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, NO_SLEEP_MS);
    AllocGarbage();
    vm->NotifyBackgroundState(true);

    vm->GetGC()->PostponeGCStart();
    // In the background the long window is 4 s: three iterations mature it while the
    // postpone is active, so the long idle GC is fully eligible and only the postpone
    // guard keeps it silent
    for (int i = 0; i < ITERS_LONG_IDLE_BACKGROUND; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, NO_SLEEP_MS);
    }
    EXPECT_EQ(GetLongIdleGcCount(), 0U);
    EXPECT_EQ(GetShortIdleGcCount(), 0U);

    // The first iteration after the release fires the long idle GC: the window has already
    // matured and the long idle path is checked before the short one
    vm->GetGC()->PostponeGCEnd();
    SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    EXPECT_EQ(GetLongIdleGcCount(), 1U);
    EXPECT_EQ(GetShortIdleGcCount(), 0U);
}

TEST_F(IdleGcTest, LongIdleGcIsTenured)
{
    auto *vm = GetEtsVm();
    ScopedManagedCodeThread managedScope(ManagedThread::GetCurrent());

    int64_t nowMs = START_TIME_MS;
    SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    AllocGarbage();

    // The short idle GC fires first; the young collection does not reclaim the non-movable
    // garbage, so the heap growth gate stays open and the long idle window keeps accumulating
    for (int i = 0; i < ITERS_TO_SHORT_TRIGGER; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetShortIdleGcCount(), 1U);
    EXPECT_EQ(GetLongIdleGcCount(), 0U);

    // The sustained idle window reaches 15 s and the tenured idle GC fires and reclaims the garbage
    for (int i = 0; i < ITERS_TO_LONG_TRIGGER; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetLongIdleGcCount(), 1U);
    EXPECT_EQ(GetShortIdleGcCount(), 1U);
    EXPECT_LT(GetFootprintAfterGc(), GetFootprintBeforeGc());

    // The long idle GC re-arms for 90 s and resets the short-idle samples, so a fresh heap growth
    // only triggers another young collection in the meantime: the two tiers are independent
    AllocGarbage();
    for (int i = 0; i < ITERS_SHORT_RETRIGGER; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetLongIdleGcCount(), 1U);
    EXPECT_EQ(GetShortIdleGcCount(), 2U);
}

TEST_F(IdleGcTest, LongIdleWindowInterruptedByBusyBurst)
{
    auto *vm = GetEtsVm();
    ScopedManagedCodeThread managedScope(ManagedThread::GetCurrent());

    int64_t nowMs = START_TIME_MS;
    SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    AllocGarbage();

    // Every iteration contains a busy burst longer than the window tolerance, so the
    // sustained idle window restarts on each iteration and never accumulates
    for (int i = 0; i < ITERS_LONG_IDLE_FOREGROUND; i++) {
        SimulateIdleIteration(vm, &nowMs, BURST_BUSY_MS, GOOD_SLEEP_MS, NO_SLEEP_MS);
    }
    EXPECT_EQ(GetLongIdleGcCount(), 0U);
}

TEST_F(IdleGcTest, LongIdleWindowResetsWhenMaturedWindowIsTooBusy)
{
    auto *vm = GetEtsVm();
    ScopedManagedCodeThread managedScope(ManagedThread::GetCurrent());

    int64_t nowMs = START_TIME_MS;
    SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    AllocGarbage();

    // A scrolling-like phase: the busy share of each matured window is above the foreground
    // limit (50 ms out of ~2050 ms > 1.5%), but no single burst exceeds the 50 ms restart
    // threshold, so the window only resets on the ratio rejection
    constexpr int ITERS_BUSY_PHASE = 20;
    for (int i = 0; i < ITERS_BUSY_PHASE; i++) {
        SimulateIdleIteration(vm, &nowMs, BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    // Without the rejection reset the accumulated busy history (1 s) needs ~66 s of pure
    // idleness to dilute below the ratio limit, so the pure-idle phase below would not be
    // enough to trigger the GC
    for (int i = 0; i < ITERS_LONG_IDLE_FOREGROUND; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetLongIdleGcCount(), 1U);
    EXPECT_EQ(GetShortIdleGcCount(), 0U);
}

TEST_F(IdleGcTest, BackgroundShortensLongIdleWindow)
{
    auto *vm = GetEtsVm();
    ScopedManagedCodeThread managedScope(ManagedThread::GetCurrent());

    int64_t nowMs = START_TIME_MS;
    SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    AllocGarbage();
    vm->NotifyBackgroundState(true);

    // In the background the sustained idle window is 4 s instead of 15 s
    for (int i = 0; i < ITERS_LONG_IDLE_BACKGROUND; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetLongIdleGcCount(), 1U);
    EXPECT_EQ(GetShortIdleGcCount(), 0U);

    // Back in the foreground the window is 15 s again: the window restarts and the re-arm
    // interval is still running, so a few short iterations do not trigger another long idle GC
    vm->NotifyBackgroundState(false);
    AllocGarbage();
    for (int i = 0; i < ITERS_LONG_IDLE_BACKGROUND; i++) {
        SimulateIdleIteration(vm, &nowMs, NO_BUSY_MS, GOOD_SLEEP_MS, GOOD_SLEEP_MS);
    }
    EXPECT_EQ(GetLongIdleGcCount(), 1U);
}

}  // namespace ark::test
