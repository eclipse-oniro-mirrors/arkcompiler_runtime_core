/**
 * Copyright (c) 2021-2026 Huawei Device Co., Ltd.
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

#ifndef PANDA_PLUGINS_ETS_RUNTIME_ETS_VM_H_
#define PANDA_PLUGINS_ETS_RUNTIME_ETS_VM_H_

#include <array>
#include <atomic>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include <libarkfile/include/source_lang_enum.h>

#include "include/mem/panda_smart_pointers.h"
#include "jit/profile_saver_worker.h"
#include "libarkbase/macros.h"
#include "libarkbase/mem/mem.h"
#include "libarkbase/utils/expected.h"
#include "libarkbase/os/mutex.h"
#include "libarkbase/taskmanager/task_manager_common.h"
#include "runtime/include/compiler_interface.h"
#include "runtime/include/external_callback_poster.h"
#include "runtime/include/gc_task.h"
#include "runtime/include/language_context.h"
#include "runtime/include/managed_thread.h"
#include "runtime/include/mem/panda_containers.h"
#include "runtime/include/mem/panda_string.h"
#include "runtime/include/method.h"
#include "runtime/include/object_header.h"
#include "runtime/include/panda_vm.h"
#include "runtime/include/runtime_options.h"
#include "runtime/include/runtime.h"
#include "runtime/mem/gc/gc_stats.h"
#include "runtime/mem/gc/gc_trigger.h"
#include "runtime/mem/gc/gc.h"
#include "runtime/mem/gc/reference-processor/reference_processor.h"
#include "runtime/mem/heap_manager.h"
#include "runtime/mem/memory_manager.h"
#include "runtime/mem/refstorage/global_object_storage.h"
#include "runtime/mem/rendezvous.h"
#include "runtime/monitor_pool.h"
#include "runtime/string_table.h"
#include "runtime/thread_manager.h"
#include "plugins/ets/runtime/ets_class_linker.h"
#include "plugins/ets/runtime/ets_coroutine.h"
#include "plugins/ets/runtime/ets_execution_context.h"
#include "plugins/ets/runtime/mem/ets_gc_stat.h"
#include "runtime/execution/coroutines/coroutine_manager.h"
#include "plugins/ets/runtime/ani/ani.h"
#include "plugins/ets/runtime/ani/verify/ani_verifier.h"
#include "plugins/ets/runtime/ets_native_library_provider.h"
#include "plugins/ets/runtime/ets_platform_types.h"
#include "plugins/ets/runtime/types/ets_object.h"
#include "plugins/ets/runtime/ets_handle_scope.h"
#include "plugins/ets/runtime/ets_handle.h"
#include "plugins/ets/runtime/mem/root_provider.h"
#include "plugins/ets/runtime/ets_object_state_table.h"
#include "plugins/ets/runtime/ets_stdlib_cache.h"
#include "plugins/ets/runtime/unhandled_manager/unhandled_object_manager.h"

namespace ark {
class StackfulCoroutineStateInfoTable;
}  // namespace ark

namespace ark::ets {
class EtsAbcRuntimeLinker;
class EtsFinalizableWeakRef;
class FinalizationRegistryManager;
class EtsVmOutOfMemoryListener;

using WalkEventLoopCallback = std::function<void(void *, void *)>;

class PandaEtsVM final : public PandaVM, public ani_vm {  // NOLINT(fuchsia-multiple-inheritance)
public:
    static Expected<PandaEtsVM *, PandaString> Create(Runtime *runtime, const RuntimeOptions &options);
    static bool Destroy(PandaEtsVM *vm);

    ~PandaEtsVM() override;

    PANDA_PUBLIC_API static PandaEtsVM *GetCurrent();

    /**
     * @brief Create TaskManager if needed and set it to runtime
     * @note It's temporary solution, TaskManager will be created outside VM in the future
     *
     * @param options runtime options
     *
     * @return true if TaskManager was created, false - otherwise
     */
    static bool CreateTaskManagerIfNeeded(const RuntimeOptions &options);

    bool Initialize() override;
    bool InitializeFinish() override;

    void PreStartup() override;
    void PreZygoteFork() override;
    void PostZygoteFork() override;
    void InitializeGC() override;
    void StartGC() override;
    void StopGC() override;
    void VisitVmRoots(const GCRootVisitor &visitor) override;
    void UpdateAndSweepVmRefs(const ReferenceUpdater &updater) override;
    void UninitializeThreads() override;
    void StopListeners() override;
    /**
     * @brief Internally creates and initializes the ANI Verifier.
     * @param useWorkaround Whether to enable compatibility mode for legacy SDKs.
     * @note This workaround logic should be removed once all invalid ANI usages in the
     * SDKs are fixed; removal is tracked in #34764.
     */
    void CreateANIVerifier(bool useWorkaround);

    void HandleReferences(const GCTask &task, const mem::GC::ReferenceClearPredicateT &pred) override;
    void HandleGCRoutineInMutator() override;
    void HandleGCFinished() override;

    const RuntimeOptions &GetOptions() const override
    {
        return Runtime::GetOptions();
    }

    LanguageContext GetLanguageContext() const override
    {
        return Runtime::GetCurrent()->GetLanguageContext(panda_file::SourceLang::ETS);
    }

    coretypes::String *ResolveString(const panda_file::File &pf, panda_file::File::EntityId id) override
    {
        coretypes::String *str = GetStringTable()->GetInternalStringFast(pf, id);
        if (str != nullptr) {
            return str;
        }
        str = GetStringTable()->GetOrInternInternalString(pf, id, GetLanguageContext());
        return str;
    }

    coretypes::String *ResolveString(Frame *frame, panda_file::File::EntityId id) override
    {
        return PandaEtsVM::ResolveString(*frame->GetMethod()->GetPandaFile(), id);
    }

    coretypes::String *CreateString(Method *ctor, ObjectHeader *obj) override;

    Runtime *GetRuntime() const
    {
        return runtime_;
    }

    mem::HeapManager *GetHeapManager() const override
    {
        ASSERT(mm_ != nullptr);
        return mm_->GetHeapManager();
    }

    mem::MemStatsType *GetMemStats() const override
    {
        ASSERT(mm_ != nullptr);
        return mm_->GetMemStats();
    }

    mem::GC *GetGC() const override
    {
        ASSERT(mm_ != nullptr);
        return mm_->GetGC();
    }

    mem::GCTrigger *GetGCTrigger() const override
    {
        ASSERT(mm_ != nullptr);
        return mm_->GetGCTrigger();
    }

    mem::GCStats *GetGCStats() const override
    {
        ASSERT(mm_ != nullptr);
        return mm_->GetGCStats();
    }

    AsyncStackSnapshotHandlePtr CloneCurrentAsyncDebuggerStack() const override;

    EtsClassLinker *GetClassLinker() const
    {
        return classLinker_.get();
    }

    EtsClassLinkerExtension *GetEtsClassLinkerExtension() const
    {
        return classLinker_.get()->GetEtsClassLinkerExtension();
    }

    mem::GlobalObjectStorage *GetGlobalObjectStorage() const override
    {
        ASSERT(mm_ != nullptr);
        return mm_->GetGlobalObjectStorage();
    }

    mem::ReferenceProcessor *GetReferenceProcessor() const override
    {
        ASSERT(referenceProcessor_ != nullptr);
        return referenceProcessor_;
    }

    StringTable *GetStringTable() const override
    {
        return stringTable_;
    }

    MonitorPool *GetMonitorPool() const override
    {
        return monitorPool_;
    }

    ManagedThread *GetAssociatedThread() const override
    {
        return ManagedThread::GetCurrent();
    }

    ThreadManager *GetThreadManager() const override
    {
        return jobManager_;
    }

    FinalizationRegistryManager *GetFinalizationRegistryManager() const
    {
        return finalizationRegistryManager_;
    }

    JobManager *GetJobManager() const
    {
        return jobManager_;
    }

    PandaString GetCoroutineInfo() const;

    PandaUniquePtr<StackfulCoroutineStateInfoTable> GetCoroutineStateInfo() const;

    void DumpForSigQuit(std::ostream &os) const override;

    Rendezvous *GetRendezvous() const override
    {
        return rendezvous_;
    }

    CompilerInterface *GetCompiler() const override
    {
        return compiler_;
    }

    UnhandledObjectManager *GetUnhandledObjectManager() const
    {
        return unhandledObjectManager_;
    }

    ProfileSaverWorker *GetProfileSaverWorker() const override
    {
        return saverWorker_;
    }

    const StdlibCache *GetStdlibCache() const
    {
        return stdLibCache_.get();
    }

    PANDA_PUBLIC_API ObjectHeader *GetOOMErrorObject() override;

    PANDA_PUBLIC_API ObjectHeader *GetNullValue() const;

    compiler::RuntimeInterface *GetCompilerRuntimeInterface() const override
    {
        return runtimeIface_;
    }

    bool LoadNativeLibrary(ani_env *env, const PandaString &name, bool shouldVerifyPermission,
                           const PandaString &fileName);

    static PandaEtsVM *FromAniVM(ani_vm *vm)
    {
        return static_cast<PandaEtsVM *>(vm);
    }

    [[noreturn]] static void Abort(const char *message = nullptr);

    std::mt19937 &GetRandomEngine()
    {
        ASSERT(randomEngine_);
        return *randomEngine_;
    }

    bool IsStaticProfileEnabled() const override
    {
        return true;
    }

    void CleanupCompiledFrameResources(Frame *frame) override
    {
        auto *executionCtx = EtsExecutionContext::GetCurrent();
        auto *ifaces = executionCtx->GetExternalIfaceTable();
        if (ifaces->GetClearInteropHandleScopesFunction()) {
            ifaces->GetClearInteropHandleScopesFunction()(frame);
        }
    }

    os::memory::Mutex &GetAniBindMutex()
    {
        return aniBindMutex_;
    }

    bool IsVerifyANI() const
    {
        return aniVerifier_.get() != nullptr;
    }

    ani::verify::ANIVerifier *GetANIVerifier()
    {
        return aniVerifier_.get();
    }

    os::memory::Mutex &GetAtomicsMutex()
    {
        return atomicsMutex_;
    }

    bool SupportGCSinglePassCompaction() const override
    {
        return true;
    }

    EtsFinalizableWeakRef *RegisterFinalizerForObject(EtsExecutionContext *executionCtx,
                                                      const EtsHandle<EtsObject> &object, void (*finalizer)(void *),
                                                      void *finalizerArg);

    bool UnregisterFinalizerForObject(EtsExecutionContext *executionCtx, EtsFinalizableWeakRef *weakRef);

    void CleanFinalizableReferenceList();

    void BeforeShutdown() override;

    /**
     * @brief Method creates CallbackPosterFactory with your implementation. Here we use template to avoid
     * usage of InternalAllocator outside the virtual machine.
     */
    template <class FactoryImpl, class... Args>
    void CreateCallbackPosterFactory(Args... args)
    {
        static_assert(std::is_base_of_v<CallbackPosterFactoryIface, FactoryImpl>);
        static_assert(std::is_constructible_v<FactoryImpl, Args...>);
        ASSERT(callbackPosterFactory_ == nullptr);
        callbackPosterFactory_ = MakePandaUnique<FactoryImpl>(args...);
    }

    /// @brief Method creates CallBackPoster using factory.
    PandaUniquePtr<CallbackPoster> CreateCallbackPoster()
    {
        if (callbackPosterFactory_ == nullptr) {
            return nullptr;
        }
        return callbackPosterFactory_->CreatePoster();
    }

    using RunEventLoopFunction = std::function<bool(ark::EventLoopRunMode)>;

    void SetRunEventLoopFunction(RunEventLoopFunction &&cb)
    {
        ASSERT(!runEventLoop_);
        runEventLoop_ = std::move(cb);
    }

    bool RunEventLoop(ark::EventLoopRunMode mode) override
    {
        if (!runEventLoop_) {
            return false;
        }

        return runEventLoop_(mode);
    }

    using GetEventLoopBackendTimeoutFunction = std::function<int64_t()>;

    void SetGetEventLoopBackendTimeoutFunction(GetEventLoopBackendTimeoutFunction &&cb)
    {
        ASSERT(!getEventLoopBackendTimeout_);
        getEventLoopBackendTimeout_ = std::move(cb);
    }

    int64_t GetEventLoopBackendTimeout()
    {
        if (!getEventLoopBackendTimeout_) {
            return EVENT_LOOP_TIMEOUT_PROVIDER_MISSING;
        }

        return getEventLoopBackendTimeout_();
    }

    using WalkEventLoopFunction = std::function<void(WalkEventLoopCallback &, void *)>;
    void SetWalkEventLoopFunction(WalkEventLoopFunction &&cb)
    {
        ASSERT(!walkEventLoop_);
        walkEventLoop_ = std::move(cb);
    }

    void WalkEventLoop(WalkEventLoopCallback &callback, void *args)
    {
        if (walkEventLoop_) {
            walkEventLoop_(callback, args);
        }
    }

    EtsObjectStateTable *GetEtsObjectStateTable() const
    {
        return objStateTable_.get();
    }

    void FreeInternalResources() override
    {
        objStateTable_->DeflateInfo();
    }

    uint64_t GetFullGCLongTimeCount() const
    {
        ASSERT(fullGCLongTimeListener_);
        return fullGCLongTimeListener_->GetFullGCLongTimeCount();
    }

    PANDA_PUBLIC_API void AddRootProvider(mem::RootProvider *provider);
    PANDA_PUBLIC_API void RemoveRootProvider(mem::RootProvider *provider);

    /// @brief Create application `AbcRuntimeLinker` in managed scope.
    ClassLinkerContext *CreateApplicationRuntimeLinker(const PandaVector<PandaString> &abcFiles);

    /// @brief print stack and exit the program
    void HandleUncaughtException() override;

    void PostForkStart() override;
    void PostForkEnd() override;
    void NotifyColdStartJustFinish();
    void NotifyStartupFinished();
    bool IsPostFork() const override
    {
        return isPostFork_;
    };

    void NotifyIdleState(bool isIdleStart, int64_t timestamp, int64_t sleepTime);

    // Entry for the host idle observer: serializes with VM teardown, so an in-flight
    // notification cannot touch a destroyed VM
    void HandleIdleNotify(bool isIdleStart, int64_t timestamp, int64_t sleepTime);

    void NotifyBackgroundState(bool isInBackground);

protected:
    bool CheckEntrypointSignature(Method *entrypoint) override;
    Expected<int, Runtime::Error> InvokeEntrypointImpl(Method *entrypoint,
                                                       const std::vector<std::string> &args) override;

private:
    void InitializeRandomEngine()
    {
        ASSERT(!randomEngine_);
        std::random_device rd;
        randomEngine_.emplace(rd());
    }

    void InitializeANI(const RuntimeOptions &options);

    bool TryTriggerShortIdleGc(int64_t timestamp, int64_t sleepTime);

    bool TryTriggerLongIdleGc(int64_t timestamp);

    void RestartLongIdleWindow(int64_t timestamp);

    void UpdateIdleGcBaseline(size_t postGcFootprint);

    void UpdateYoungGcBaseline(size_t postGcFootprint);

    // Releases the pending startup wait-list tasks before the GC is stopped, so VM teardown
    // does not block waiting for their expiry
    void ReleaseStartupWaitListTasks();

    class IdleGcBaselineListener : public mem::GCListener {
    public:
        explicit IdleGcBaselineListener(PandaEtsVM *vm) : vm_(vm) {}

        ~IdleGcBaselineListener() override = default;

        void GCFinished(const GCTask &task, size_t heapSizeBeforeGc, size_t heapSize) override;

        NO_COPY_SEMANTIC(IdleGcBaselineListener);
        NO_MOVE_SEMANTIC(IdleGcBaselineListener);

    private:
        PandaEtsVM *vm_ {nullptr};
    };

    explicit PandaEtsVM(Runtime *runtime, const RuntimeOptions &options, mem::MemoryManager *mm);

    // Fallback time to ease the startup GC restrain if no cold-start-finished event arrives
    static constexpr uint64_t DISABLE_GC_DURATION_MS = 2ULL * 1000;
    // Total time of the startup GC restrain from fork, the restrained target footprint expires after it
    static constexpr uint64_t STARTUP_RESTRAIN_DURATION_MS = 8ULL * 1000;
    // The GC target footprint is set to the heap size limit divided by this value
    // during the just-finished startup phase
    static constexpr size_t JUST_FINISH_STARTUP_FOOTPRINT_DIV = 4;

    // The average idle and busy durations of the last recorded event loop iterations
    static constexpr int64_t IDLE_GC_MIN_AVG_IDLE_MS = 10;
    static constexpr int64_t IDLE_GC_MAX_AVG_BUSY_MS = 1;
    static constexpr size_t IDLE_GC_SAMPLE_COUNT = 4;
    // The short idle GC is a young generation collection. The loop must be predicted to sleep at
    // least this long, which corresponds to the delayed short-idle confirmation of the dynamic runtime
    static constexpr int64_t IDLE_YOUNG_GC_CONFIRM_SLEEP_MS = 50;
    // Minimum interval between two short idle GCs
    static constexpr int64_t IDLE_YOUNG_GC_INTERVAL_MS = 8ULL * 1000;
    // The long idle GC is a tenured collection. It requires the loop to stay idle for a sustained
    // window, shorter in the background, like the long-idle confirmation of the dynamic runtime
    static constexpr int64_t LONG_IDLE_WINDOW_FOREGROUND_MS = 15ULL * 1000;
    static constexpr int64_t LONG_IDLE_WINDOW_BACKGROUND_MS = 4ULL * 1000;
    // Allowed share of busy time inside the long idle window; the dynamic runtime requires an idle
    // ratio of at least 0.985 in the foreground and 0.6 in the background
    static constexpr double LONG_IDLE_BUSY_RATIO_FOREGROUND = 0.015;
    static constexpr double LONG_IDLE_BUSY_RATIO_BACKGROUND = 0.4;
    // A busy segment longer than this interrupts the long idle window
    static constexpr int64_t LONG_IDLE_MAX_BURST_BUSY_MS = 50;
    // At most this many loop wakeups per second inside the long idle window
    static constexpr int64_t LONG_IDLE_MAX_WAKEUPS_PER_SEC = 10;
    static constexpr int64_t MILLISECONDS_IN_SECOND = 1000;
    // Minimum interval between two long idle GCs; the dynamic runtime re-arms for 90 s
    static constexpr int64_t LONG_IDLE_GC_INTERVAL_MS = 90ULL * 1000;
    // The heap must have grown by at least this much since the last long idle GC for an idle GC
    // to be worth it
    static constexpr size_t IDLE_GC_MIN_ALLOC_BYTES = 1_MB;

    Runtime *runtime_ {nullptr};
    mem::MemoryManager *mm_ {nullptr};
    PandaUniquePtr<EtsClassLinker> classLinker_;
    mem::ReferenceProcessor *referenceProcessor_ {nullptr};
    PandaVector<ObjectHeader *> gcRoots_;
    Rendezvous *rendezvous_ {nullptr};
    ProfileSaverWorker *saverWorker_ {nullptr};
    CompilerInterface *compiler_ {nullptr};
    StringTable *stringTable_ {nullptr};
    MonitorPool *monitorPool_ {nullptr};
    FinalizationRegistryManager *finalizationRegistryManager_ {nullptr};
    JobManager *jobManager_ {nullptr};
    mem::Reference *oomObjRef_ {nullptr};
    compiler::RuntimeInterface *runtimeIface_ {nullptr};
    mem::Reference *nullValueRef_ {nullptr};
    mem::Reference *finalizableWeakRefList_ {nullptr};
    os::memory::Mutex finalizableWeakRefListLock_;
    NativeLibraryProvider nativeLibraryProvider_;
    PandaUniquePtr<CallbackPosterFactoryIface> callbackPosterFactory_;
    os::memory::Mutex rootProviderlock_;
    PandaUnorderedSet<mem::RootProvider *> rootProviders_ GUARDED_BY(rootProviderlock_);
    os::memory::Mutex aniBindMutex_;
    PandaUniquePtr<ani::verify::ANIVerifier> aniVerifier_;
    // optional for lazy initialization
    std::optional<std::mt19937> randomEngine_;
    // for JS Atomics
    os::memory::Mutex atomicsMutex_;
    UnhandledObjectManager *unhandledObjectManager_ {nullptr};
    FullGCLongTimeListener *fullGCLongTimeListener_ {nullptr};
    EtsVmOutOfMemoryListener *outOfMemoryListener_ {nullptr};

    PandaUniquePtr<EtsObjectStateTable> objStateTable_ {nullptr};
    RunEventLoopFunction runEventLoop_ = nullptr;
    // No backend-timeout provider is installed for this VM.
    static constexpr int64_t EVENT_LOOP_TIMEOUT_PROVIDER_MISSING = -1;
    GetEventLoopBackendTimeoutFunction getEventLoopBackendTimeout_ = nullptr;
    WalkEventLoopFunction walkEventLoop_ = nullptr;
    PandaUniquePtr<StdlibCache> stdLibCache_ {nullptr};

    size_t preForkWorkerCount_ = 0;

    std::atomic<bool> isPostFork_ {false};
    size_t originSize_ = 0;
    // Serializes PostForkEnd (the young limit restore) with concurrent startup callbacks and
    // keeps PostForkEnd idempotent
    os::memory::Mutex postForkMutex_;
    // Wait-list tasks of the startup GC restrain, saved for the teardown release
    taskmanager::WaiterId coldStartFallbackWaiterId_ {taskmanager::INVALID_WAITER_ID};
    taskmanager::WaiterId startupExpiryWaiterId_ {taskmanager::INVALID_WAITER_ID};

    std::array<int64_t, IDLE_GC_SAMPLE_COUNT> idleDurationsMs_ = {};
    std::array<int64_t, IDLE_GC_SAMPLE_COUNT> busyDurationsMs_ = {};
    size_t idleSamplePos_ {0};
    size_t busySamplePos_ {0};
    size_t idleSampleCount_ {0};
    int64_t idleStartMs_ {0};
    int64_t lastIdleEndMs_ {0};
    int64_t lastYoungIdleGcMs_ {0};
    int64_t lastIdleGcMs_ {0};
    int64_t longIdleWindowStartMs_ {0};
    int64_t longIdleWindowBusyMs_ {0};
    size_t longIdleWindowWakeups_ {0};
    std::atomic<bool> isInBackground_ {false};
    std::atomic<bool> isStartupRestrainActive_ {false};
    std::atomic<size_t> lastIdleGcFootprint_ {0};
    // Footprint after the latest collection that emptied the young generation; the short idle
    // young GC only fires for allocation that happened after it
    std::atomic<size_t> lastYoungGcFootprint_ {0};
    // Serializes the host idle notification with the teardown stop
    os::memory::Mutex idleNotifyMutex_;
    // Set under idleNotifyMutex_ at the start of VM teardown: stops the host idle callback
    // (under the mutex) and the startup expiry callback (atomically, without the mutex)
    std::atomic<bool> isTeardownStarted_ {false};
    IdleGcBaselineListener idleGcBaselineListener_;

    NO_MOVE_SEMANTIC(PandaEtsVM);
    NO_COPY_SEMANTIC(PandaEtsVM);

    friend class mem::Allocator;
};

}  // namespace ark::ets

#endif  // !PANDA_PLUGINS_ETS_RUNTIME_ETS_VM_H_
