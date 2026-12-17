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
#include "optimizer/analysis/countable_loop_parser.h"

namespace ark::compiler {

class CountableLoopParserTest : public GraphTest {
protected:
    Graph *BuildShlLoop(int64_t init, int64_t test, ConditionCode cc)
    {
        auto graph = CreateEmptyGraph();
        GRAPH(graph)
        {
            CONSTANT(0U, init);
            CONSTANT(1U, 1LL);
            CONSTANT(2U, test);

            BASIC_BLOCK(2U, 3U) {}
            BASIC_BLOCK(3U, 4U, 5U)
            {
                INST(5U, Opcode::Phi).i64().Inputs(0U, 8U);
                INST(9U, Opcode::Compare).b().SrcType(DataType::Type::INT64).CC(cc).Inputs(5U, 2U);
                INST(10U, Opcode::IfImm).SrcType(DataType::BOOL).CC(CC_NE).Imm(0U).Inputs(9U);
            }
            BASIC_BLOCK(4U, 3U)
            {
                INST(8U, Opcode::Shl).i64().Inputs(5U, 1U);
            }
            BASIC_BLOCK(5U, -1L)
            {
                INST(11U, Opcode::ReturnVoid);
            }
        }
        return graph;
    }

    std::optional<uint64_t> ParseIterations(int64_t init, int64_t test, ConditionCode cc)
    {
        BuildShlLoop(init, test, cc);
        auto loop = BB(3U).GetLoop();
        EXPECT_NE(loop, nullptr);
        auto loopInfo = CountableLoopParser(*loop).Parse();
        EXPECT_TRUE(loopInfo.has_value());
        return CountableLoopParser::GetLoopIterations(*loopInfo);
    }
};

// NOLINTNEXTLINE(readability-magic-numbers)
TEST_F(CountableLoopParserTest, ShlLoopIterationCount)
{
    // The loop condition fails on the very first check: the body never executes.
    EXPECT_EQ(ParseIterations(1LL, 1LL, CC_LT), 0U);
    EXPECT_EQ(ParseIterations(2LL, 2LL, CC_LT), 0U);
    // The condition holds exactly once for the initial value.
    EXPECT_EQ(ParseIterations(1LL, 1LL, CC_LE), 1U);
    // Regular loops.
    EXPECT_EQ(ParseIterations(1LL, 8LL, CC_LE), 4U);
    EXPECT_EQ(ParseIterations(2LL, 8LL, CC_LT), 2U);
}

}  // namespace ark::compiler
