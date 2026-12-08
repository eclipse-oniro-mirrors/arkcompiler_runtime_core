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

#include <iostream>
#include <string>

#include <gtest/gtest.h>
#include "assembly-parser.h"
#include "disasm_backed_debug_info_extractor.h"

namespace ark::disasm::test {

TEST(ExtractorTest, LineNumberTable)
{
    auto program = ark::pandasm::Parser().Parse(R"(
        .function void func() {

            nop

        label:

            nop

            jmp label

            return
        }
    )");
    ASSERT(program);

    auto pf = ark::pandasm::AsmEmitter::Emit(program.Value());
    ASSERT(pf);

    ark::panda_file::File::EntityId methodId;
    std::string_view sourceName;
    ark::disasm::DisasmBackedDebugInfoExtractor extractor(*pf, [&methodId, &sourceName](auto id, auto sn) {
        methodId = id;
        sourceName = sn;
    });

    auto idList = extractor.GetMethodIdList();
    ASSERT_EQ(idList.size(), 1);

    auto id = idList[0];
    ASSERT_NE(extractor.GetSourceCode(id), nullptr);

    ASSERT_EQ(id, methodId);
    ASSERT_EQ(extractor.GetSourceFile(id), sourceName);

    auto lineTable = extractor.GetLineNumberTable(id);
    ASSERT_EQ(lineTable.size(), 4);

    ASSERT_EQ(lineTable[0].offset, 0);
    ASSERT_EQ(lineTable[0].line, 2);

    ASSERT_EQ(lineTable[1].offset, 1);
    ASSERT_EQ(lineTable[1].line, 4);

    ASSERT_EQ(lineTable[2].offset, 2);
    ASSERT_EQ(lineTable[2].line, 5);

    ASSERT_EQ(lineTable[3].offset, 4);
    ASSERT_EQ(lineTable[3].line, 6);
}

// Line numbers intentionally distinct from the generated disassembly's numbering.
constexpr uint32_t CUSTOM_FIRST_SOURCE_LINE = 41U;
constexpr uint32_t CUSTOM_SECOND_SOURCE_LINE = 73U;

class SourceFileExtractorTest : public testing::TestWithParam<const char *> {};

TEST_P(SourceFileExtractorTest, PreserveSourceFileAndLineNumbers)
{
    const char *source = R"(
        .function void func() {
            nop
            return.void
        }
    )";
    auto program = ark::pandasm::Parser().Parse(source, GetParam());
    ASSERT_TRUE(program);

    auto &functions = program.Value().functionStaticTable;
    ASSERT_EQ(functions.size(), 1U);
    auto &instructions = functions.begin()->second.ins;
    ASSERT_EQ(instructions.size(), 2U);
    // Use source lines distinct from the generated disassembly's line numbers.
    instructions[0].insDebug.SetLineNumber(CUSTOM_FIRST_SOURCE_LINE);
    instructions[1].insDebug.SetLineNumber(CUSTOM_SECOND_SOURCE_LINE);

    auto pf = ark::pandasm::AsmEmitter::Emit(program.Value());
    ASSERT_NE(pf, nullptr);

    bool generatedDisassemblySource = false;
    ark::disasm::DisasmBackedDebugInfoExtractor extractor(
        *pf, [&generatedDisassemblySource](auto, auto) { generatedDisassemblySource = true; });

    auto idList = extractor.GetMethodIdList();
    ASSERT_EQ(idList.size(), 1U);
    auto id = idList[0];

    EXPECT_STREQ(extractor.GetSourceFile(id), GetParam());
    const auto &lineTable = extractor.GetLineNumberTable(id);
    ASSERT_EQ(lineTable.size(), 2U);
    EXPECT_EQ(lineTable[0].offset, 0U);
    EXPECT_EQ(lineTable[0].line, CUSTOM_FIRST_SOURCE_LINE);
    EXPECT_EQ(lineTable[1].offset, 1U);
    EXPECT_EQ(lineTable[1].line, CUSTOM_SECOND_SOURCE_LINE);
    EXPECT_FALSE(generatedDisassemblySource);
}

INSTANTIATE_TEST_SUITE_P(SourceFileExtensions, SourceFileExtractorTest, testing::Values("src/Foo.ats", "src/Foo.ets"));

}  // namespace ark::disasm::test
