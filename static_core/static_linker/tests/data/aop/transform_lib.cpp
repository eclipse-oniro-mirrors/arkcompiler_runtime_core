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

// Test double for a hybrid AOP transform library. It is loaded by AopUtil through
// ark::os::library_loader, so the entry point must have C linkage.
//
// Behaviour:
//   * both arguments are written to RECORD_FILE, one per line, so that tests can check
//     what ark_link passed to the library;
//   * the result is 0, except when the static abc file is FAILING_STATIC_ABC, then 1
//     ("TransformHybrid exec fail").

#include <fstream>
#include <string>

#if defined(_WIN32)
#define AOP_TEST_EXPORT __declspec(dllexport)
#else
#define AOP_TEST_EXPORT
#endif

namespace {

constexpr const char *RECORD_FILE = "aop_transform_record.txt";
constexpr const char *FAILING_STATIC_ABC = "fail.abc";

bool IsFailingStaticAbc(const std::string &staticAbcFile)
{
    const std::string failing(FAILING_STATIC_ABC);
    return staticAbcFile.size() >= failing.size() &&
           staticAbcFile.compare(staticAbcFile.size() - failing.size(), failing.size(), failing) == 0;
}

}  // namespace

extern "C" AOP_TEST_EXPORT int TransformHybrid(const char *dynamicAbcFile, const char *staticAbcFile)
{
    const std::string dynamicAbc = dynamicAbcFile == nullptr ? "" : dynamicAbcFile;
    const std::string staticAbc = staticAbcFile == nullptr ? "" : staticAbcFile;

    std::ofstream record(RECORD_FILE);
    record << dynamicAbc << '\n' << staticAbc << '\n';

    return IsFailingStaticAbc(staticAbc) ? 1 : 0;
}
