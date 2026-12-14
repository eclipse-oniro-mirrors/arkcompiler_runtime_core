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

// Tests for the hybrid AOP transform: AopUtil and the ark_link --transform-lib path.
// The transform library is a test double, see data/aop/transform_lib.cpp.
// Loading failures (missing library, missing TransformHybrid symbol) are not covered here.

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

#include "aop_util.h"

namespace {
using ark::static_linker::AopTransformBybridFuncDef;
using ark::static_linker::AopUtil;
using ark::static_linker::EMPTY_AOP_ABC_PATH;

constexpr const char *TRANSFORM_LIB = AOP_TRANSFORM_TEST_LIB_PATH;

// Written by the test transform library, one argument per line
constexpr const char *RECORD_FILE = "aop_transform_record.txt";

constexpr const char *DYNAMIC_ABC = "dynamic.abc";
constexpr const char *STATIC_ABC = "static.abc";
// The test transform library returns 1 for this static abc file
constexpr const char *FAILING_STATIC_ABC = "fail.abc";

void ResetRecord()
{
    std::remove(RECORD_FILE);
}

std::string ReadRecord()
{
    std::ifstream record(RECORD_FILE);
    return std::string(std::istreambuf_iterator<char>(record), std::istreambuf_iterator<char>());
}

std::string ExpectedRecord(const std::string &dynamicAbc, const std::string &staticAbc)
{
    return dynamicAbc + "\n" + staticAbc + "\n";
}

TEST(linkertests, AopEndsWith)
{
    EXPECT_TRUE(AopUtil::EndsWith("libaop.so", ".so"));
    EXPECT_TRUE(AopUtil::EndsWith("libaop.so", "libaop.so"));
    EXPECT_TRUE(AopUtil::EndsWith("libaop.so", ""));
    EXPECT_TRUE(AopUtil::EndsWith("", ""));

    EXPECT_FALSE(AopUtil::EndsWith("libaop.so", ".dll"));
    EXPECT_FALSE(AopUtil::EndsWith("libaop.so", "libaop.so.bak"));
    EXPECT_FALSE(AopUtil::EndsWith("so", ".so"));
    EXPECT_FALSE(AopUtil::EndsWith("libaop.so.1", ".so"));
    EXPECT_FALSE(AopUtil::EndsWith("libaop.SO", ".so"));
}

TEST(linkertests, AopFileExtensionIs)
{
    EXPECT_TRUE(AopUtil::FileExtensionIs("libaop.so", ".so"));
    EXPECT_TRUE(AopUtil::FileExtensionIs("/path/to/libaop.dylib", ".dylib"));

    // the file name must be longer than the extension
    EXPECT_FALSE(AopUtil::FileExtensionIs(".so", ".so"));
    EXPECT_FALSE(AopUtil::FileExtensionIs("so", ".so"));

    EXPECT_FALSE(AopUtil::FileExtensionIs("libaop.so", ".dll"));
    EXPECT_FALSE(AopUtil::FileExtensionIs("libaop.so.1", ".so"));
    EXPECT_FALSE(AopUtil::FileExtensionIs("libaop.SO", ".so"));
}

TEST(linkertests, AopCheckAopTransformPath)
{
#ifdef PANDA_TARGET_WINDOWS
    EXPECT_TRUE(AopUtil::CheckAopTransformPath("aop.dll"));
    EXPECT_TRUE(AopUtil::CheckAopTransformPath("C:\\path\\to\\AOP.DLL"));
    EXPECT_FALSE(AopUtil::CheckAopTransformPath("aop.so"));
#else
    EXPECT_TRUE(AopUtil::CheckAopTransformPath("aop.so"));
    EXPECT_TRUE(AopUtil::CheckAopTransformPath("/path/to/AOP.SO"));
    EXPECT_TRUE(AopUtil::CheckAopTransformPath("aop.dylib"));
    EXPECT_FALSE(AopUtil::CheckAopTransformPath("aop.dll"));
#endif

    EXPECT_FALSE(AopUtil::CheckAopTransformPath(""));
    EXPECT_FALSE(AopUtil::CheckAopTransformPath("aop"));
    EXPECT_FALSE(AopUtil::CheckAopTransformPath(".so"));
    EXPECT_FALSE(AopUtil::CheckAopTransformPath("aop.txt"));
    EXPECT_FALSE(AopUtil::CheckAopTransformPath("aop.so.txt"));
    EXPECT_FALSE(AopUtil::CheckAopTransformPath("aop.so.1"));
}

TEST(linkertests, AopLoadTransformLibFunc)
{
    ResetRecord();

    ark::os::library_loader::LibraryHandle handler(nullptr);
    AopTransformBybridFuncDef transform =
        AopUtil::LoadAopHybridTransformLibFunc(TRANSFORM_LIB, "TransformHybrid", handler);
    ASSERT_NE(transform, nullptr);
    EXPECT_TRUE(handler.IsValid());

    EXPECT_EQ(transform(DYNAMIC_ABC, STATIC_ABC), 0);
    EXPECT_EQ(ReadRecord(), ExpectedRecord(DYNAMIC_ABC, STATIC_ABC));
}

TEST(linkertests, AopTransform)
{
    ResetRecord();
    EXPECT_TRUE(AopUtil::AopTransform(TRANSFORM_LIB, DYNAMIC_ABC, STATIC_ABC));
    EXPECT_EQ(ReadRecord(), ExpectedRecord(DYNAMIC_ABC, STATIC_ABC));
}

TEST(linkertests, AopTransformEmptyPaths)
{
    ResetRecord();
    EXPECT_TRUE(AopUtil::AopTransform(TRANSFORM_LIB, "", ""));
    EXPECT_EQ(ReadRecord(), ExpectedRecord("", ""));
}

TEST(linkertests, AopTransformExecFailure)
{
    ResetRecord();
    EXPECT_FALSE(AopUtil::AopTransform(TRANSFORM_LIB, DYNAMIC_ABC, FAILING_STATIC_ABC));
    // the library was called, it is the transform that failed
    EXPECT_EQ(ReadRecord(), ExpectedRecord(DYNAMIC_ABC, FAILING_STATIC_ABC));
}

TEST(linkertests, AopTransformInvalidSuffix)
{
    ResetRecord();
    EXPECT_FALSE(AopUtil::AopTransform("aop.txt", DYNAMIC_ABC, STATIC_ABC));
    EXPECT_EQ(ReadRecord(), "");
}

#ifdef ARK_LINK_BIN_PATH

constexpr const char *ARK_LINK = ARK_LINK_BIN_PATH;
constexpr const char *LINK_OUTPUT_FILE = "aop_ark_link_output.txt";

struct LinkResult {
    int exitCode;
    std::string output;
};

LinkResult RunArkLink(const std::string &args)
{
    const std::string cmd = std::string("\"") + ARK_LINK + "\" " + args + " > " + LINK_OUTPUT_FILE + " 2>&1";
    // NOLINTNEXTLINE(cert-env33-c)
    const int status = std::system(cmd.c_str());

    std::ifstream output(LINK_OUTPUT_FILE);
    std::string text((std::istreambuf_iterator<char>(output)), std::istreambuf_iterator<char>());
    std::remove(LINK_OUTPUT_FILE);

#ifdef _WIN32
    return {status, text};
#else
    return {WIFEXITED(status) ? WEXITSTATUS(status) : -1, text};
#endif
}

std::string TransformCmd(const std::string &lib, const std::vector<std::string> &files)
{
    std::string cmd = "--transform-lib \"" + lib + "\" --";
    for (const auto &file : files) {
        cmd += " " + file;
    }
    return cmd;
}

TEST(linkertests, AopArkLinkTransform)
{
    ResetRecord();
    auto res = RunArkLink(TransformCmd(TRANSFORM_LIB, {DYNAMIC_ABC, STATIC_ABC}));
    EXPECT_EQ(res.exitCode, 0);
    EXPECT_EQ(ReadRecord(), ExpectedRecord(DYNAMIC_ABC, STATIC_ABC));
}

TEST(linkertests, AopArkLinkTransformEmptyAopPath)
{
    const std::string emptyAopPath(EMPTY_AOP_ABC_PATH);

    ResetRecord();
    auto res = RunArkLink(TransformCmd(TRANSFORM_LIB, {emptyAopPath, emptyAopPath}));
    EXPECT_EQ(res.exitCode, 0);
    EXPECT_EQ(ReadRecord(), ExpectedRecord("", ""));

    ResetRecord();
    res = RunArkLink(TransformCmd(TRANSFORM_LIB, {DYNAMIC_ABC, emptyAopPath}));
    EXPECT_EQ(res.exitCode, 0);
    EXPECT_EQ(ReadRecord(), ExpectedRecord(DYNAMIC_ABC, ""));

    ResetRecord();
    res = RunArkLink(TransformCmd(TRANSFORM_LIB, {emptyAopPath, STATIC_ABC}));
    EXPECT_EQ(res.exitCode, 0);
    EXPECT_EQ(ReadRecord(), ExpectedRecord("", STATIC_ABC));
}

TEST(linkertests, AopArkLinkTransformFileCount)
{
    ResetRecord();
    auto res = RunArkLink(TransformCmd(TRANSFORM_LIB, {DYNAMIC_ABC}));
    EXPECT_EQ(res.exitCode, 1);
    EXPECT_NE(res.output.find("transformLib file should include two file."), std::string::npos);
    EXPECT_EQ(ReadRecord(), "");

    res = RunArkLink(TransformCmd(TRANSFORM_LIB, {DYNAMIC_ABC, STATIC_ABC, "extra.abc"}));
    EXPECT_EQ(res.exitCode, 1);
    EXPECT_NE(res.output.find("transformLib file should include two file."), std::string::npos);
    EXPECT_EQ(ReadRecord(), "");
}

TEST(linkertests, AopArkLinkTransformExecFailure)
{
    ResetRecord();
    auto res = RunArkLink(TransformCmd(TRANSFORM_LIB, {DYNAMIC_ABC, FAILING_STATIC_ABC}));
    EXPECT_EQ(res.exitCode, 1);
    EXPECT_NE(res.output.find("TransformHybrid exec fail"), std::string::npos);
    EXPECT_EQ(ReadRecord(), ExpectedRecord(DYNAMIC_ABC, FAILING_STATIC_ABC));
}

TEST(linkertests, AopArkLinkTransformInvalidSuffix)
{
    ResetRecord();
    auto res = RunArkLink(TransformCmd("aop.txt", {DYNAMIC_ABC, STATIC_ABC}));
    EXPECT_EQ(res.exitCode, 1);
    EXPECT_NE(res.output.find("aop transform file suffix support"), std::string::npos);
    EXPECT_EQ(ReadRecord(), "");
}

#endif  // ARK_LINK_BIN_PATH

}  // namespace
