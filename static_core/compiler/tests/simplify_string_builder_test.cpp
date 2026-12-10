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

#include "unit_test.h"
#include "optimizer/analysis/loop_analyzer.h"
#include "optimizer/analysis/object_type_propagation.h"
#include "optimizer/ir/analysis.h"
#include "optimizer/optimizations/simplify_string_builder.h"

namespace ark::compiler {

// Sentinel id of the method pointer marking the StringBuilder default-constructor call in the test graph
static constexpr uintptr_t SB_CTOR_METHOD_ID = 0x42U;
static constexpr auto SB_APPEND_INTRINSIC_ID = RuntimeInterface::IntrinsicId::INTRINSIC_MATH_CALCULATE_DOUBLE;
static constexpr auto SB_TO_STRING_INTRINSIC_ID = RuntimeInterface::IntrinsicId::INTRINSIC_OBJECT_CREATE_NON_MOVABLE;

class SimplifyStringBuilderTest : public GraphTest {
protected:
    class SbRuntimeMock : public RuntimeInterfaceMock {
    public:
        void RegisterClass(IdType id, PandaRuntimeInterface::ClassPtr klass)
        {
            classes_[id] = klass;
        }

        void SetStringBuilderClass(PandaRuntimeInterface::ClassPtr klass)
        {
            stringBuilderClass_ = klass;
            classes_[methodClassId] = klass;
        }

        PandaRuntimeInterface::ClassPtr GetClass([[maybe_unused]] MethodPtr method) const override
        {
            return stringBuilderClass_;
        }

        using RuntimeInterfaceMock::GetClass;

        bool IsMethodStringBuilderGetStringLength([[maybe_unused]] MethodPtr method) const override
        {
            return true;
        }

        bool IsMethodStringBuilderDefaultConstructor(MethodPtr method) const override
        {
            return method == reinterpret_cast<MethodPtr>(SB_CTOR_METHOD_ID);
        }

        uint32_t GetClassOffsetObjectsArray([[maybe_unused]] MethodPtr method) const override
        {
            // Returning zero disables the manual StringBuilder-constructor inlining, so the test targets the
            // loop-level concatenation optimization
            return 0;
        }

        bool IsIntrinsicStringBuilderAppend([[maybe_unused]] IntrinsicId id) const override
        {
            return id == SB_APPEND_INTRINSIC_ID;
        }

        bool IsIntrinsicStringBuilderToString([[maybe_unused]] IntrinsicId id) const override
        {
            return id == SB_TO_STRING_INTRINSIC_ID;
        }

        bool IsClassStringBuilder(PandaRuntimeInterface::ClassPtr klass) const override
        {
            return klass == stringBuilderClass_;
        }

        FieldPtr GetFieldStringBuilderLength(ClassPtr klass) const override
        {
            getLengthKlass_ = klass;
            return reinterpret_cast<FieldPtr>(fakeField);
        }

        static constexpr uint32_t methodClassId = 42U;

        mutable ClassPtr getLengthKlass_ {reinterpret_cast<ClassPtr>(uninitializedKlass)};

        static constexpr uintptr_t fakeField = 0x1234U;
        static constexpr uintptr_t uninitializedKlass = 0xDEADBEEFU;

    private:
        std::unordered_map<IdType, PandaRuntimeInterface::ClassPtr> classes_;
        PandaRuntimeInterface::ClassPtr stringBuilderClass_ {nullptr};
    };

    void BuildNestedPhiGraph(SbRuntimeMock *runtime)
    {
        auto classA = reinterpret_cast<PandaRuntimeInterface::ClassPtr>(0x1000U);
        auto classB = reinterpret_cast<PandaRuntimeInterface::ClassPtr>(0x2000U);
        auto classC = reinterpret_cast<PandaRuntimeInterface::ClassPtr>(0x3000U);
        runtime->RegisterClass(0U, classA);
        runtime->RegisterClass(1U, classB);
        runtime->RegisterClass(2U, classC);

        GRAPH(GetGraph())
        {
            PARAMETER(0U, 0U).ref();

            BASIC_BLOCK(2U, 3U, 8U)
            {
                INST(1U, Opcode::SaveState).Inputs(0U).SrcVregs({0U});
                INST(2U, Opcode::LoadAndInitClass).ref().Inputs(1U).TypeId(0U);
                INST(3U, Opcode::NewObject).ref().Inputs(2U, 1U).TypeId(0U);  // objA : classA
                INST(4U, Opcode::IfImm).SrcType(DataType::REFERENCE).CC(CC_NE).Imm(0U).Inputs(0U);
            }
            BASIC_BLOCK(3U, 4U, 5U)
            {
                INST(5U, Opcode::SaveState).Inputs(0U).SrcVregs({0U});
                INST(6U, Opcode::LoadAndInitClass).ref().Inputs(5U).TypeId(1U);
                INST(7U, Opcode::NewObject).ref().Inputs(6U, 5U).TypeId(1U);
                INST(8U, Opcode::LoadAndInitClass).ref().Inputs(5U).TypeId(2U);
                INST(9U, Opcode::NewObject).ref().Inputs(8U, 5U).TypeId(2U);
                INST(10U, Opcode::IfImm).SrcType(DataType::REFERENCE).CC(CC_NE).Imm(0U).Inputs(0U);
            }
            BASIC_BLOCK(4U, 6U) {}
            BASIC_BLOCK(5U, 6U) {}
            BASIC_BLOCK(6U, 9U)
            {
                INST(11U, Opcode::Phi).ref().Inputs({{4U, 7U}, {5U, 9U}});
            }
            BASIC_BLOCK(8U, 9U) {}
            BASIC_BLOCK(9U, -1L)
            {
                INST(12U, Opcode::Phi).ref().Inputs({{6U, 11U}, {8U, 3U}});
                INST(13U, Opcode::SaveState).Inputs(12U).SrcVregs({1U});
                INST(14U, Opcode::NullCheck).ref().Inputs(12U, 13U);
                INST(15U, Opcode::CallStatic).s32().InputsAutoType(14U, 13U);
                INST(16U, Opcode::Return).s32().Inputs(15U);
            }
        }
    }

    void RunPassLikeManager()
    {
        GetGraph()->RunPass<LoopAnalyzer>();
        GetGraph()->RunPass<SimplifyStringBuilder>();
    }

    // Nested loops with the accumulated value pattern `acc' = sb.toString(sb.append(acc).append(arg))`: the pass
    // hoists the toString-call out of the outer loop, and the inner-loop save state references it.
    void BuildNestedSbConcatenationGraph(PandaRuntimeInterface::ClassPtr sbClass)
    {
        GRAPH(GetGraph())
        {
            PARAMETER(0U, 0U).ref();
            BASIC_BLOCK(3U, 4U)  // preheader of the outer loop
            {
                INST(5U, Opcode::SaveState).Inputs(0U).SrcVregs({0U});
            }
            BASIC_BLOCK(4U, 5U, 9U)  // outer loop header
            {
                INST(7U, Opcode::Phi).ref().Inputs({{3U, 0U}, {6U, 21U}});
                INST(10U, Opcode::IfImm).SrcType(DataType::REFERENCE).CC(CC_NE).Imm(0U).Inputs(0U);
            }
            BASIC_BLOCK(5U, 6U)  // StringBuilder concatenation
            {
                INST(11U, Opcode::SaveState).Inputs(0U, 7U).SrcVregs({0U, 1U});
                INST(12U, Opcode::LoadAndInitClass).ref().Inputs(11U).TypeId(0U).Class(sbClass);
                INST(13U, Opcode::NewObject).ref().Inputs(12U, 11U).TypeId(0U);
                INST(15U, Opcode::CallStatic).v0id().InputsAutoType(13U, 11U);
                INST(16U, Opcode::SaveState).Inputs(0U, 7U, 13U).SrcVregs({0U, 1U, 2U});
                INST(17U, Opcode::Intrinsic).ref().InputsAutoType(13U, 7U, 16U);  // append(sb, acc)
                INST(19U, Opcode::Intrinsic).ref().InputsAutoType(13U, 0U, 16U);  // append(sb, arg)
                INST(21U, Opcode::Intrinsic).ref().InputsAutoType(13U, 16U);  // toString(sb), hoisted out of the loop
            }
            BASIC_BLOCK(6U, 7U, 4U)  // inner loop header, outer loop back edge
            {
                INST(25U, Opcode::IfImm).SrcType(DataType::REFERENCE).CC(CC_NE).Imm(0U).Inputs(0U);
            }
            BASIC_BLOCK(7U, 6U)  // inner loop body
            {
                INST(27U, Opcode::SaveState).Inputs(0U, 7U, 21U).SrcVregs({0U, 1U, 2U});
                INST(39U, Opcode::Intrinsic).ref().InputsAutoType(13U, 0U, 27U);  // append(sb, arg)
            }
            BASIC_BLOCK(9U, -1L)  // outer loop post-exit
            {
                INST(31U, Opcode::SaveState).Inputs(0U).SrcVregs({0U});
                INST(29U, Opcode::Return).ref().Inputs(7U);
            }
        }
        INS(15U).CastToCallStatic()->SetCallMethod(reinterpret_cast<RuntimeInterface::MethodPtr>(SB_CTOR_METHOD_ID));
        for (auto id : {17U, 19U, 39U}) {
            INS(id).CastToIntrinsic()->SetIntrinsicId(SB_APPEND_INTRINSIC_ID);
        }
        INS(21U).CastToIntrinsic()->SetIntrinsicId(SB_TO_STRING_INTRINSIC_ID);
    }
};

TEST_F(SimplifyStringBuilderTest, GetObjectClassOfPhiWithInvalidTypeInfo)
{
    SbRuntimeMock runtime;
    GetGraph()->SetRuntime(&runtime);
    BuildNestedPhiGraph(&runtime);
    GetGraph()->RunPass<ObjectTypePropagation>();

    EXPECT_FALSE(INS(11U).GetObjectTypeInfo().IsValid());
    EXPECT_EQ(GetClass(&INS(12U)), nullptr);

    auto *instance = INS(15U).GetDataFlowInput(0);
    EXPECT_EQ(instance, &INS(12U));
}

TEST_F(SimplifyStringBuilderTest, ManuallyInlineGetLengthWithImprecisePhiReceiver)
{
    SbRuntimeMock runtime;
    auto sbClass = reinterpret_cast<PandaRuntimeInterface::ClassPtr>(0x9000U);
    runtime.SetStringBuilderClass(sbClass);
    GetGraph()->SetRuntime(&runtime);
    BuildNestedPhiGraph(&runtime);
    RunPassLikeManager();

    EXPECT_EQ(INS(16U).GetInput(0).GetInst()->GetOpcode(), Opcode::LoadObject);
    EXPECT_EQ(runtime.getLengthKlass_, sbClass);
}

TEST_F(SimplifyStringBuilderTest, ManuallyInlineGetLengthWithParameterReceiver)
{
    SbRuntimeMock runtime;
    auto sbClass = reinterpret_cast<PandaRuntimeInterface::ClassPtr>(0x9000U);
    runtime.SetStringBuilderClass(sbClass);
    GetGraph()->SetRuntime(&runtime);

    GRAPH(GetGraph())
    {
        PARAMETER(0U, 0U).ref();

        BASIC_BLOCK(2U, -1L)
        {
            INST(1U, Opcode::SaveState).Inputs(0U).SrcVregs({0U});
            INST(2U, Opcode::NullCheck).ref().Inputs(0U, 1U);
            INST(3U, Opcode::CallStatic).s32().InputsAutoType(2U, 1U);
            INST(4U, Opcode::Return).s32().Inputs(3U);
        }
    }

    auto *instance = INS(3U).GetDataFlowInput(0);
    EXPECT_EQ(instance, &INS(0U));

    RunPassLikeManager();

    EXPECT_EQ(INS(4U).GetInput(0).GetInst()->GetOpcode(), Opcode::LoadObject);
    EXPECT_EQ(runtime.getLengthKlass_, sbClass);
}

TEST_F(SimplifyStringBuilderTest, ManuallyInlineGetLengthWithNonStringBuilderClass)
{
    SbRuntimeMock runtime;
    auto sbClass = reinterpret_cast<PandaRuntimeInterface::ClassPtr>(0x9000U);
    auto classA = reinterpret_cast<PandaRuntimeInterface::ClassPtr>(0x1000U);
    runtime.RegisterClass(0U, classA);
    runtime.SetStringBuilderClass(sbClass);
    GetGraph()->SetRuntime(&runtime);

    GRAPH(GetGraph())
    {
        PARAMETER(0U, 0U).ref();

        BASIC_BLOCK(2U, -1L)
        {
            INST(1U, Opcode::SaveState).Inputs(0U).SrcVregs({0U});
            INST(2U, Opcode::LoadAndInitClass).ref().Inputs(1U).TypeId(0U).Class(classA);
            INST(3U, Opcode::NewObject).ref().Inputs(2U, 1U).TypeId(0U);
            INST(4U, Opcode::SaveState).Inputs(3U).SrcVregs({1U});
            INST(5U, Opcode::NullCheck).ref().Inputs(3U, 4U);
            INST(6U, Opcode::CallStatic).s32().InputsAutoType(5U, 4U);
            INST(7U, Opcode::Return).s32().Inputs(6U);
        }
    }

    auto *instance = INS(6U).GetDataFlowInput(0);
    EXPECT_EQ(instance, &INS(3U));

    EXPECT_EQ(GetObjectClass(&INS(3U)), classA);

    RunPassLikeManager();

    EXPECT_EQ(INS(7U).GetInput(0).GetInst()->GetOpcode(), Opcode::LoadObject);
    EXPECT_EQ(runtime.getLengthKlass_, sbClass);
    EXPECT_NE(runtime.getLengthKlass_, classA);
}

TEST_F(SimplifyStringBuilderTest, CleanupSaveStateInputsOfInnerLoop)
{
    SbRuntimeMock runtime;
    auto sbClass = reinterpret_cast<PandaRuntimeInterface::ClassPtr>(0x9000U);
    runtime.SetStringBuilderClass(sbClass);
    GetGraph()->SetRuntime(&runtime);
    BuildNestedSbConcatenationGraph(sbClass);

    RunPassLikeManager();

    // The save state of the inner loop must stay in the graph: erasing it or leaving a dangling input breaks
    // the inner loop code
    ASSERT_NE(INS(27U).GetBasicBlock(), nullptr);

    // The toString-call is hoisted to the outer loop post-exit block and now feeds the return.
    // Block ids are assigned sequentially in NDEBUG builds (IrConstructor::NewBlock ignores declared ids),
    // so identify the block by its contents instead of a literal id
    EXPECT_EQ(INS(21U).GetBasicBlock(), INS(29U).GetBasicBlock());
    EXPECT_EQ(INS(29U).GetInput(0U).GetInst(), &INS(21U));

    // The save state of the inner loop must not use the hoisted toString-call anymore: it does not dominate
    // the inner loop blocks
    for (auto &user : INS(21U).GetUsers()) {
        EXPECT_NE(user.GetInst(), &INS(27U));
    }

    EXPECT_TRUE(GraphChecker(GetGraph()).Check());
}

}  // namespace ark::compiler
