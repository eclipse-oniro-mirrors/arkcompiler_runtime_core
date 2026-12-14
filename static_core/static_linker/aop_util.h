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

#ifndef PANDA_AOP_UTIL_H
#define PANDA_AOP_UTIL_H

#include <algorithm>
#include <libarkbase/os/file.h>
#include <libarkbase/os/library_loader.h>
#include <string>
#include <string_view>
#include <vector>

namespace ark::static_linker {

using AopTransformBybridFuncDef = int (*)(const char *, const char *);

class FileSuffix {
public:
    static constexpr std::string_view DLL = ".dll";
    static constexpr std::string_view SO = ".so";
    static constexpr std::string_view DYLIB = ".dylib";
};
constexpr std::string_view EMPTY_AOP_ABC_PATH = "ONLY_USE_BY_EMPTY_AOP_PATH";

class AopUtil {
public:
    static bool FileExtensionIs(std::string_view filePath, std::string_view extension);
    static bool EndsWith(std::string_view str, std::string_view suffix);
    static bool CheckAopTransformPath(const std::string &libPath);
    static AopTransformBybridFuncDef LoadAopHybridTransformLibFunc(const std::string &libPath,
                                                                   const std::string &funcName,
                                                                   ark::os::library_loader::LibraryHandle &handler);
    static bool AopTransform(const std::string &libPath, const std::string &dynamicAbcFile,
                             const std::string &staticAbcFile);
};

}  // namespace ark::static_linker

#endif
