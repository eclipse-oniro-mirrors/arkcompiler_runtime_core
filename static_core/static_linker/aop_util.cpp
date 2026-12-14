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

#include "aop_util.h"

namespace ark::static_linker {

bool AopUtil::FileExtensionIs(std::string_view filePath, std::string_view extension)
{
    return filePath.length() > extension.length() && AopUtil::EndsWith(filePath, extension);
}

bool AopUtil::EndsWith(std::string_view str, std::string_view suffix)
{
    if (str.length() < suffix.length()) {
        return false;
    }
    size_t expectPos = str.length() - suffix.length();
    return str.find(suffix, expectPos) == expectPos;
}

bool AopUtil::CheckAopTransformPath(const std::string &libPath)
{
    std::string lowerLibPath = libPath;
    std::transform(libPath.begin(), libPath.end(), lowerLibPath.begin(), ::tolower);
    bool isValidSuffix = false;
#ifdef PANDA_TARGET_WINDOWS
    isValidSuffix = FileExtensionIs(lowerLibPath, FileSuffix::DLL);
    std::string supportSuffix = std::string(FileSuffix::DLL);
#else
    isValidSuffix = FileExtensionIs(lowerLibPath, FileSuffix::SO) || FileExtensionIs(lowerLibPath, FileSuffix::DYLIB);
    std::string supportSuffix = std::string(FileSuffix::SO) + "|" + std::string(FileSuffix::DYLIB);
#endif
    // check file suffix(.so|.dll)
    if (!isValidSuffix) {
        std::string msg = "aop transform file suffix support " + supportSuffix + ", error file: " + libPath;
        std::cout << msg << std::endl;
        return false;
    }
    return true;
}

AopTransformBybridFuncDef AopUtil::LoadAopHybridTransformLibFunc(const std::string &libPath,
                                                                 const std::string &funcName,
                                                                 ark::os::library_loader::LibraryHandle &handler)
{
    auto loadRes = os::library_loader::Load(libPath);
    if (!loadRes.HasValue()) {
        std::string msg = "ark::os::library_loader::Load error: " + loadRes.Error().ToString();
        std::cout << msg << std::endl;
        return nullptr;
    }
    handler = std::move(loadRes.Value());

    auto initRes = ark::os::library_loader::ResolveSymbol(handler, funcName);
    if (!initRes.HasValue()) {
        std::string msg =
            "ark::os::library_loader::ResolveSymbol get func HybridTransform error: " + initRes.Error().ToString();
        std::cout << msg << std::endl;
        return nullptr;
    }

    return reinterpret_cast<AopTransformBybridFuncDef>(initRes.Value());
}

bool AopUtil::AopTransform(const std::string &libPath, const std::string &dynamicAbcFile,
                           const std::string &staticAbcFile)
{
    if (!CheckAopTransformPath(libPath)) {
        return false;
    }

    ark::os::library_loader::LibraryHandle handler(nullptr);

    AopTransformBybridFuncDef transformHybrid = LoadAopHybridTransformLibFunc(libPath, "TransformHybrid", handler);
    if (transformHybrid != nullptr) {
        // invoke TransformHybrid, untransformed ABC to transformed ABC, result define: 0:success, other:fail
        int res = transformHybrid(dynamicAbcFile.c_str(), staticAbcFile.c_str());
        if (res != 0) {
            std::string msg = "TransformHybrid exec fail: " + libPath;
            std::cout << msg << std::endl;
            return false;
        }
    }

    return true;
}

}  // namespace ark::static_linker
