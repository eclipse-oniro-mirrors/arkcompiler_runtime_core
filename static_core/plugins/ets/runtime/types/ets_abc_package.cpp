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

#include "plugins/ets/runtime/types/ets_abc_package.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>

#include "libarkbase/utils/logger.h"

#ifdef ENABLE_ABILITY_EXTRACTOR
#include "plugins/ets/runtime/types/extractor_adapter.h"
#endif

namespace ark::ets {

bool EndsWith(std::string_view path, std::string_view suffix)
{
    return path.length() >= suffix.length() &&
           path.compare(path.length() - suffix.length(), suffix.length(), suffix.data()) == 0;
}

std::string GetAbcPathFromPackagePath(std::string_view packagePath, std::string_view suffix)
{
    std::string derived(packagePath.substr(0, packagePath.length() - suffix.length()));
    derived.append(PACKAGE_ABC_PATH.data(), PACKAGE_ABC_PATH.length());
    return derived;
}

namespace {
// NOLINTNEXTLINE(modernize-avoid-c-arrays)
constexpr char EXT_NAME_ABC[] = ".abc";
constexpr const char *LOCAL_CODE_PATH = "/data/storage/el1/bundle";
constexpr std::array<const char *, 3> LOCAL_HSP_CODE_PATHS = {"/data/storage/el1/bundle", "/system/app/appServiceFwk",
                                                              "/system/app/shared_bundles"};
constexpr const char *FILE_SEPARATOR = "/";
constexpr int MAX_INNER_HSP_SLASHES = 3;

bool StringEndWith(const std::string &str, const char *endStr)
{
    const size_t endStrLen = strlen(endStr);
    return (str.length() >= endStrLen) && (str.compare(str.length() - endStrLen, endStrLen, endStr) == 0);
}

bool IsInnerHspPath(const std::string &path)
{
    return std::count(path.begin(), path.end(), '/') <= MAX_INNER_HSP_SLASHES;
}

// std::regex_replace(src, std::regex(what), "") on these plain path constants,
// without the std::regex template cost.
std::string RemoveAllOccurrences(const std::string &src, const char *what)
{
    const size_t whatLen = strlen(what);
    if (whatLen == 0) {
        return src;
    }
    std::string dst;
    size_t pos = 0;
    while (pos <= src.length()) {
        const size_t hit = src.find(what, pos);
        if (hit == std::string::npos) {
            dst.append(src, pos, std::string::npos);
            break;
        }
        dst.append(src, pos, hit - pos);
        pos = hit + whatLen;
    }
    return dst;
}

// Derives the hsp entry name from the hsp path, e.g.
std::string GetRelativePathForHsp(const std::string &srcPath)
{
    if (srcPath.empty() || srcPath[0] != '/') {
        return srcPath;
    }
    std::string relativePath = srcPath;
    for (const auto *path : LOCAL_HSP_CODE_PATHS) {
        std::string tempRelativePath = RemoveAllOccurrences(srcPath, path);
        if (tempRelativePath != srcPath) {
            relativePath = std::move(tempRelativePath);
            break;
        }
    }
    if (IsInnerHspPath(relativePath)) {
        if (relativePath.find(FILE_SEPARATOR) == 0) {
            relativePath = relativePath.substr(1);
            relativePath = relativePath.substr(relativePath.find(FILE_SEPARATOR) + 1);
        }
    } else {
        if (relativePath.find(FILE_SEPARATOR) == 0) {
            std::string bundleName = relativePath.substr(1);
            std::string moduleName = bundleName;
            if (srcPath.find(LOCAL_CODE_PATH) == 0) {
                moduleName = bundleName.substr(bundleName.find(FILE_SEPARATOR) + 1);
            }
            std::string hspName = moduleName.substr(moduleName.find(FILE_SEPARATOR) + 1);
            relativePath = hspName.substr(hspName.find(FILE_SEPARATOR) + 1);
        }
    }
    return relativePath;
}

// A `.hsp` records its abc under the derived entry path, any other package under the fixed name.
std::string GetPackageEntryName(const std::string &packagePath, std::string_view suffix)
{
    const std::string abcPath = GetAbcPathFromPackagePath(packagePath, suffix);
    if (suffix == HSP_SUFFIX) {
        return GetRelativePathForHsp(abcPath);
    }
    return std::string(PACKAGE_ABC_ENTRY);
}
}  // namespace

#ifdef ENABLE_ABILITY_EXTRACTOR
// The foundation extractor owns the package validation: every suffix, `.hsp` included, reads
// through its checked GetSafeData with the entry name derived above.
PackageReadResult ReadPackageAbcByFoundation(const std::string &packagePath, const std::string &entryName,
                                             const std::string &openedAs,
                                             std::unique_ptr<const panda_file::File> &outPf)
{
    auto extractor = std::make_shared<Extractor>(packagePath);
    if (extractor == nullptr || !extractor->Init()) {
        LOG(ERROR, RUNTIME) << "Cannot open package '" << packagePath << "'";
        return PackageReadResult::OPEN_FAILED;
    }
    std::shared_ptr<FileMapper> safeData = GetSafeDataAsShared(*extractor, entryName);
    if (safeData == nullptr) {
        return PackageReadResult::NO_ABC_ENTRY;
    }

    outPf = panda_file::OpenPandaFileFromSecureMemory(safeData->GetDataPtr(), safeData->GetDataLen(), openedAs);
    return outPf == nullptr ? PackageReadResult::OPEN_FAILED : PackageReadResult::OK;
}
#endif

PackageReadResult ReadPackageAbc(const std::string &packagePath, std::string_view suffix,
                                 [[maybe_unused]] std::unique_ptr<const panda_file::File> &outPf,
                                 std::string_view fileLabel)
{
    const std::string entryName = GetPackageEntryName(packagePath, suffix);
    if (!StringEndWith(entryName, EXT_NAME_ABC)) {
        return PackageReadResult::NO_ABC_ENTRY;
    }
    const std::string abcPathForLabel = GetAbcPathFromPackagePath(packagePath, suffix);
    const std::string openedAs(fileLabel.empty() ? std::string_view(abcPathForLabel) : fileLabel);

#ifdef ENABLE_ABILITY_EXTRACTOR
    return ReadPackageAbcByFoundation(packagePath, entryName, openedAs, outPf);
#elif defined(PANDA_TEST_ABC_PACKAGE)
    // Test builds keep the in-repo loader; production builds without the foundation extractor
    // have no package consumer and refuse the path.
    return ReadPackageAbcByBuiltin(packagePath, entryName, openedAs, outPf);
#else
    // No in-repo reader exists in this configuration; the out parameter stays unset.
    LOG(ERROR, RUNTIME) << "Reading '" << packagePath << "' requires the foundation extractor";
    return PackageReadResult::OPEN_FAILED;
#endif
}

}  // namespace ark::ets
