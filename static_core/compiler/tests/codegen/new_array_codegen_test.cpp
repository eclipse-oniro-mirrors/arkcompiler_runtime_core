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

#include "codegen_test.h"
#include "optimizer/ir/inst.h"

namespace ark::compiler {

namespace {
// Fake aarch64 entrypoint targets: `movz x0, #marker; ret`. The marker a stub
// returns identifies which entrypoint the generated code called.
// NOLINTBEGIN(readability-magic-numbers)
constexpr uint32_t MOVZ_X0_BASE = 0xD2800000U;
constexpr uint32_t RET = 0xD65F03C0U;

constexpr uint64_t MARKER_CREATE_ARRAY = 0x6CC1U;
constexpr uint64_t MARKER_TLAB64 = 0x7A64U;
constexpr uint64_t MARKER_UNEXPECTED = 0xDEADU;

constexpr size_t ENTRYPOINT_TABLE_SLOTS = 512U;

constexpr int32_t HUGE_LEN = 0x10000;  // 512 KiB as u64[], over TLAB limit
constexpr int32_t SMALL_LEN = 0x4;     // 32 B as u64[], fits TLAB

struct Aarch64Stub {
    uint32_t code[2];
};

alignas(8) const Aarch64Stub STUB_CREATE_ARRAY = {{MOVZ_X0_BASE | (MARKER_CREATE_ARRAY << 5U), RET}};
alignas(8) const Aarch64Stub STUB_TLAB64 = {{MOVZ_X0_BASE | (MARKER_TLAB64 << 5U), RET}};
alignas(8) const Aarch64Stub STUB_UNEXPECTED = {{MOVZ_X0_BASE | (MARKER_UNEXPECTED << 5U), RET}};

class NewArrayRuntimeMock : public RuntimeInterfaceMock {
public:
    // A non-zero limit enables the TLAB fast path selection in codegen.
    size_t GetTLABMaxSize() const override
    {
        return 0x1000U;
    }

    // u64 elements: fast path entrypoint is AllocateArrayTlab64.
    uint32_t GetArrayElementSize([[maybe_unused]] MethodPtr method, [[maybe_unused]] IdType id) const override
    {
        return sizeof(uint64_t);
    }
};
// NOLINTEND(readability-magic-numbers)
}  // namespace

class NewArrayCodegenTest : public UncheckedGraphTestMixin<CodegenTest> {
public:
    NewArrayCodegenTest() = default;
    ~NewArrayCodegenTest() override = default;

    NO_COPY_SEMANTIC(NewArrayCodegenTest);
    NO_MOVE_SEMANTIC(NewArrayCodegenTest);

protected:
    // Builds `NewArray(classParam, lenConstant)`, runs codegen and executes
    // the generated code with a fake entrypoint table. Returns the value
    // produced by the entrypoint the generated code actually called.
    uint64_t CodegenNewArrayAndGetRetValue(int32_t len)
    {
        auto *graph = CreateEmptyGraph();
        graph->SetRuntime(&newArrayRuntime_);

        GRAPH(graph)
        {
            PARAMETER(0U, 0U).ref();  // array class
            CONSTANT(1U, static_cast<uint64_t>(len)).s32();
            BASIC_BLOCK(2U, -1L)
            {
                INST(2U, Opcode::SaveState);
                INST(3U, Opcode::NewArray).ref().Inputs(0U, 1U, 2U).TypeId(77U);
                INST(4U, Opcode::Return).ref().Inputs(3U);
            }
        }
        SetNumVirtRegs(0U);
        SetNumArgs(1U);
        EXPECT_TRUE(RegAlloc(graph));
        EXPECT_TRUE(RunCodegen(graph));

        auto *codeEntry = reinterpret_cast<char *>(graph->GetCode().Data());
        auto *codeExit = codeEntry + graph->GetCode().Size();
        ASSERT(codeEntry != nullptr && codeExit != nullptr);
        GetExecModule().SetInstructions(codeEntry, codeExit);
        GetExecModule().SetParameter(0U, static_cast<uint64_t>(0xDEAD5320U));
        GetExecModule().Execute(threadData_.data());
        return static_cast<uint64_t>(GetExecModule().GetRetValue());
    }

    NewArrayRuntimeMock newArrayRuntime_;
    VixlExecModule::ManagedThreadData threadData_ {};
    std::array<uintptr_t, ENTRYPOINT_TABLE_SLOTS> fakeEntrypointTable_ {};

private:
    void SetUp() override
    {
        UncheckedGraphTestMixin<CodegenTest>::SetUp();
        auto slotOf = [this](RuntimeInterface::EntrypointId id) {
            return newArrayRuntime_.GetEntrypointOffset(Arch::AARCH64, id) / sizeof(uintptr_t);
        };
        fakeEntrypointTable_.fill(reinterpret_cast<uintptr_t>(&STUB_UNEXPECTED.code));
        fakeEntrypointTable_[slotOf(RuntimeInterface::EntrypointId::CREATE_ARRAY)] =
            reinterpret_cast<uintptr_t>(&STUB_CREATE_ARRAY.code);
        fakeEntrypointTable_[slotOf(RuntimeInterface::EntrypointId::ALLOCATE_ARRAY_TLAB64)] =
            reinterpret_cast<uintptr_t>(&STUB_TLAB64.code);
        // The generated code loads the entrypoint table pointer from the mock
        // ManagedThread at the entrypoints-table TLS offset.
        auto *tablePtrSlot = reinterpret_cast<uintptr_t *>(
            threadData_.data() + newArrayRuntime_.GetEntrypointsTablePointerTlsOffset(Arch::AARCH64));
        *tablePtrSlot = reinterpret_cast<uintptr_t>(fakeEntrypointTable_.data());
    }
};

// A constant length whose array size overflows the TLAB limit must select the
// CreateArray runtime entrypoint instead of the TLAB fast path. This pins the
// codegen.cpp VisitNewArray input fix: with the pre-fix input index the length
// input is never seen as a constant and the runtime-call path is dead code.
// NOLINTNEXTLINE(readability-magic-numbers)
TEST_F(NewArrayCodegenTest, ConstantLenOverflowTlabUsesCreateArray)
{
    EXPECT_EQ(CodegenNewArrayAndGetRetValue(HUGE_LEN), MARKER_CREATE_ARRAY);
}

// A constant length that fits the TLAB limit selects the AllocateArrayTlab64
// fast path entrypoint.
// NOLINTNEXTLINE(readability-magic-numbers)
TEST_F(NewArrayCodegenTest, ConstantLenFitsTlabUsesTlabFastPath)
{
    EXPECT_EQ(CodegenNewArrayAndGetRetValue(SMALL_LEN), MARKER_TLAB64);
}

}  // namespace ark::compiler
