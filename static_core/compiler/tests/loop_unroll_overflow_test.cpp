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
#include "optimizer/optimizations/loop_unroll.h"

namespace ark::compiler {

class LoopUnrollOverflowTest : public GraphTest {
protected:
    static constexpr int64_t stop = -4611686018427387904LL;  // -2^62
    static constexpr int64_t step = 4611686018427387904LL;   //  2^62
    static constexpr uint32_t instLimit = 1000U;

    Graph *BuildLoop()
    {
        auto graph = CreateEmptyGraph();
        GRAPH(graph)
        {
            PARAMETER(0U, 0U).i64();  // i0: non-constant start (runtime value 2^62)
            CONSTANT(1U, 0LL);        // acc = 0
            CONSTANT(2U, step);
            CONSTANT(13U, stop);

            BASIC_BLOCK(2U, 3U, 4U)
            {
                // pre-header entry check, required by `HasPreHeaderCompare`
                INST(3U, Opcode::Compare).b().SrcType(DataType::INT64).CC(CC_GT).Inputs(0U, 13U);
                INST(4U, Opcode::IfImm).SrcType(DataType::BOOL).CC(CC_NE).Imm(0U).Inputs(3U);
            }
            BASIC_BLOCK(3U, 3U, 4U)
            {
                INST(5U, Opcode::Phi).i64().Inputs(0U, 8U);  // i
                INST(6U, Opcode::Phi).i64().Inputs(1U, 7U);  // acc
                INST(7U, Opcode::Add).i64().Inputs(6U, 5U);  // acc += i
                INST(8U, Opcode::Sub).i64().Inputs(5U, 2U);  // i -= 2^62
                INST(9U, Opcode::Compare).b().SrcType(DataType::INT64).CC(CC_GT).Inputs(8U, 13U);
                INST(10U, Opcode::IfImm).SrcType(DataType::BOOL).CC(CC_NE).Imm(0U).Inputs(9U);
            }
            BASIC_BLOCK(4U, -1L)
            {
                INST(11U, Opcode::Phi).i64().Inputs(1U, 7U);
                INST(12U, Opcode::Return).i64().Inputs(11U);
            }
        }
        return graph;
    }

    static bool HasAddOfTwoConstants(Graph *graph)
    {
        for (auto *block : graph->GetBlocksRPO()) {
            for (auto *inst : block->AllInsts()) {
                if (inst->GetOpcode() != Opcode::Add) {
                    continue;
                }
                if (inst->GetInput(0U).GetInst()->IsConst() && inst->GetInput(1U).GetInst()->IsConst()) {
                    return true;
                }
            }
        }
        return false;
    }
};

TEST_F(LoopUnrollOverflowTest, ConstStepProductWrapsAroundUint64)
{
    for (uint32_t unrollFactor = 3U; unrollFactor <= 8U; unrollFactor++) {
        auto graph = BuildLoop();
        EXPECT_EQ(5U, graph->GetAliveBlocksCount());
        EXPECT_TRUE(graph->RunPass<LoopUnroll>(instLimit, unrollFactor));
        EXPECT_EQ(6U + unrollFactor, graph->GetAliveBlocksCount());
        EXPECT_FALSE(HasAddOfTwoConstants(graph)) << "exit compare rewritten with a wrapped product";
    }
}

}  // namespace ark::compiler
