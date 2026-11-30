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
#include <cstdio>
#include <cstring>
#include <limits>
#include <optional>
#include <string>

#include "libarkbase/os/mem.h"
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

#ifdef PANDA_TARGET_WINDOWS
constexpr char const *PACKAGE_OPEN_MODE = "rb";
#else
constexpr char const *PACKAGE_OPEN_MODE = "rbe";
#endif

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
// "/data/storage/el1/bundle/com.example.hsp/library/ets/module_static.abc" -> "ets/module_static.abc".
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

// Zip local file header layout, as the historical extractortool's zip_file.h defined it.
struct __attribute__((packed)) LocalHeader {
    uint32_t signature = 0;
    uint16_t versionNeeded = 0;
    uint16_t flags = 0;
    uint16_t compressionMethod = 0;
    uint16_t modifiedTime = 0;
    uint16_t modifiedDate = 0;
    uint32_t crc = 0;
    uint32_t compressedSize = 0;
    uint32_t uncompressedSize = 0;
    uint16_t nameSize = 0;
    uint16_t extraSize = 0;
};
constexpr size_t LOCAL_HEADER_FIXED_SIZE = 30U;
static_assert(sizeof(LocalHeader) == LOCAL_HEADER_FIXED_SIZE);

struct __attribute__((packed)) CentralHeader {
    uint32_t signature = 0;
    uint16_t versionMade = 0;
    uint16_t versionNeeded = 0;
    uint16_t flags = 0;
    uint16_t compressionMethod = 0;
    uint16_t modifiedTime = 0;
    uint16_t modifiedDate = 0;
    uint32_t crc = 0;
    uint32_t compressedSize = 0;
    uint32_t uncompressedSize = 0;
    uint16_t nameSize = 0;
    uint16_t extraSize = 0;
    uint16_t commentSize = 0;
    uint16_t diskStart = 0;
    uint16_t internalAttr = 0;
    uint32_t externalAttr = 0;
    uint32_t localHeaderOffset = 0;
};
constexpr size_t CENTRAL_HEADER_FIXED_SIZE = 46U;
static_assert(sizeof(CentralHeader) == CENTRAL_HEADER_FIXED_SIZE);

struct __attribute__((packed)) EndOfCentralDirectory {
    uint32_t signature = 0;
    uint16_t diskNumber = 0;
    uint16_t centralDirDisk = 0;
    uint16_t entriesOnDisk = 0;
    uint16_t totalEntries = 0;
    uint32_t centralDirSize = 0;
    uint32_t centralDirOffset = 0;
    uint16_t commentSize = 0;
};
constexpr size_t EOCD_FIXED_SIZE = 22U;
static_assert(sizeof(EndOfCentralDirectory) == EOCD_FIXED_SIZE);

// Zip64 end of central directory locator, placed right before the EOCD.
struct __attribute__((packed)) Zip64EocdLocator {
    uint32_t signature = 0;
    uint32_t diskWithZip64Eocd = 0;
    uint64_t zip64EocdOffset = 0;
    uint32_t totalDisks = 0;
};
constexpr size_t ZIP64_EOCD_LOCATOR_FIXED_SIZE = 20U;
static_assert(sizeof(Zip64EocdLocator) == ZIP64_EOCD_LOCATOR_FIXED_SIZE);

// Zip64 end of central directory record (fixed-size part), carrying the 64-bit central
// directory location and entry count.
struct __attribute__((packed)) Zip64EocdRecord {
    uint32_t signature = 0;
    uint64_t sizeOfZip64EocdRecord = 0;
    uint16_t versionMadeBy = 0;
    uint16_t versionNeeded = 0;
    uint32_t diskNumber = 0;
    uint32_t diskWithCentralDir = 0;
    uint64_t totalEntriesOnDisk = 0;
    uint64_t totalEntries = 0;
    uint64_t sizeOfCentralDir = 0;
    uint64_t offsetOfCentralDir = 0;
};
constexpr size_t ZIP64_EOCD_RECORD_FIXED_SIZE = 56U;
static_assert(sizeof(Zip64EocdRecord) == ZIP64_EOCD_RECORD_FIXED_SIZE);

constexpr size_t ZIP64_EOCD_RECORD_REMAINDER_SIZE = ZIP64_EOCD_RECORD_FIXED_SIZE - sizeof(uint32_t) - sizeof(uint64_t);
constexpr size_t ZIP64_EOCD_RECORD_REMAINDER_FIXED_SIZE = 44U;
static_assert(ZIP64_EOCD_RECORD_REMAINDER_SIZE == ZIP64_EOCD_RECORD_REMAINDER_FIXED_SIZE);

struct __attribute__((packed)) DataDescriptor {
    uint32_t signature = 0;
    uint32_t crc = 0;
    uint32_t compressedSize = 0;
    uint32_t uncompressedSize = 0;
};
constexpr size_t DATA_DESCRIPTOR_FIXED_SIZE = 16U;
static_assert(sizeof(DataDescriptor) == DATA_DESCRIPTOR_FIXED_SIZE);

// Zip64 data descriptor: the same record with 64-bit sizes.
struct __attribute__((packed)) DataDescriptor64 {
    uint32_t signature = 0;
    uint32_t crc = 0;
    uint64_t compressedSize = 0;
    uint64_t uncompressedSize = 0;
};
constexpr size_t DATA_DESCRIPTOR64_FIXED_SIZE = 24U;
static_assert(sizeof(DataDescriptor64) == DATA_DESCRIPTOR64_FIXED_SIZE);

// Entry values as resolved from the central directory: 64-bit for zip64 entries.
struct CentralEntryInfo {
    uint64_t localHeaderOffset = 0;
    uint64_t compressedSize = 0;
    uint64_t uncompressedSize = 0;
    uint32_t crc = 0;
    uint16_t compressionMethod = 0;
};

// The local header of an entry: the raw header record, its name, the sizes with the zip64
// sentinel fields resolved from the local extra field, and whether the entry uses the zip64
// format (a zip64 record in the local extra field), which selects the data descriptor width.
struct LocalEntryInfo {
    LocalHeader header;
    std::string name;
    uint64_t uncompressedSize = 0;
    uint64_t compressedSize = 0;
    bool isZip64 = false;
};

constexpr uint32_t LOCAL_HEADER_SIGNATURE = 0x04034b50U;
constexpr uint32_t CENTRAL_HEADER_SIGNATURE = 0x02014b50U;
constexpr uint32_t EOCD_SIGNATURE = 0x06054b50U;
constexpr uint32_t ZIP64_EOCD_LOCATOR_SIGNATURE = 0x07064b50U;
constexpr uint32_t ZIP64_EOCD_SIGNATURE = 0x06064b50U;
constexpr uint16_t ZIP64_EXTRA_FIELD_HEADER_ID = 0x0001U;
constexpr uint32_t ZIP64_SENTINEL32 = 0xFFFFFFFFU;
constexpr uint16_t ZIP64_SENTINEL16 = 0xFFFFU;
constexpr uint16_t FLAG_DATA_DESC = 0x0008U;
constexpr uint32_t MAX_FILE_NAME = 4096U;
constexpr size_t EOCD_MAX_COMMENT_SIZE = 65535U;

bool SeekPackage(FILE *package, uint64_t offset)
{
#ifdef PANDA_TARGET_WINDOWS
    return _fseeki64(package, static_cast<__int64>(offset), SEEK_SET) == 0;
#else
    return fseeko(package, static_cast<off_t>(offset), SEEK_SET) == 0;
#endif
}

bool GetFileSize(FILE *package, uint64_t *size)
{
#ifdef PANDA_TARGET_WINDOWS
    if (_fseeki64(package, 0, SEEK_END) != 0) {
        return false;
    }
    const __int64 end = _ftelli64(package);
#else
    if (fseeko(package, 0, SEEK_END) != 0) {
        return false;
    }
    const off_t end = ftello(package);
#endif
    if (end < 0) {
        return false;
    }
    *size = static_cast<uint64_t>(end);
    return true;
}

// Reads a little-endian unsigned value of the given byte width from the buffer.
uint64_t ReadLeUint(const uint8_t *data, size_t width)
{
    uint64_t value = 0;
    for (size_t i = 0; i < width; i++) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        value |= static_cast<uint64_t>(data[i]) << (i * 8U);
    }
    return value;
}

// The central directory location, resolved from the EOCD (zip64-aware).
struct CentralDirLocation {
    uint64_t offset = 0;
    uint64_t size = 0;
};

// Reads the zip64 EOCD locator (right before the EOCD) and the zip64 EOCD record it points to;
// replaces the central directory location with the 64-bit values. A malformed zip64 structure
// rejects the archive: no truncated value is ever used.
bool FindZip64CentralDir(FILE *package, uint64_t eocdFilePos, CentralDirLocation *centralDir)
{
    if (eocdFilePos < ZIP64_EOCD_LOCATOR_FIXED_SIZE) {
        LOG(ERROR, RUNTIME) << "No room for the zip64 EOCD locator before the EOCD";
        return false;
    }
    Zip64EocdLocator locator = {};
    if (!SeekPackage(package, eocdFilePos - ZIP64_EOCD_LOCATOR_FIXED_SIZE) ||
        fread(&locator, sizeof(locator), 1, package) != 1) {
        LOG(ERROR, RUNTIME) << "Cannot read the zip64 EOCD locator";
        return false;
    }
    if (locator.signature != ZIP64_EOCD_LOCATOR_SIGNATURE) {
        LOG(ERROR, RUNTIME) << "Invalid zip64 EOCD locator signature: " << locator.signature;
        return false;
    }
    if ((locator.diskWithZip64Eocd != 0U) || (locator.totalDisks > 1U)) {
        LOG(ERROR, RUNTIME) << "Multi-disk zip64 archives are not supported";
        return false;
    }
    if (locator.zip64EocdOffset >= eocdFilePos - ZIP64_EOCD_LOCATOR_FIXED_SIZE) {
        LOG(ERROR, RUNTIME) << "Zip64 EOCD record offset out of range: " << locator.zip64EocdOffset;
        return false;
    }
    Zip64EocdRecord eocd64 = {};
    if (!SeekPackage(package, locator.zip64EocdOffset) || fread(&eocd64, sizeof(eocd64), 1, package) != 1) {
        LOG(ERROR, RUNTIME) << "Cannot read the zip64 EOCD record";
        return false;
    }
    if (eocd64.signature != ZIP64_EOCD_SIGNATURE) {
        LOG(ERROR, RUNTIME) << "Invalid zip64 EOCD record signature: " << eocd64.signature;
        return false;
    }
    if (eocd64.sizeOfZip64EocdRecord < ZIP64_EOCD_RECORD_REMAINDER_SIZE) {
        LOG(ERROR, RUNTIME) << "Invalid zip64 EOCD record size: " << eocd64.sizeOfZip64EocdRecord;
        return false;
    }
    if ((eocd64.diskNumber != 0U) || (eocd64.diskWithCentralDir != 0U)) {
        LOG(ERROR, RUNTIME) << "Multi-disk zip64 archives are not supported";
        return false;
    }
    centralDir->offset = eocd64.offsetOfCentralDir;
    centralDir->size = eocd64.sizeOfCentralDir;
    return true;
}

// Whether a zip64 EOCD locator sits right before the EOCD at @a eocdFilePos.
bool HasZip64Locator(FILE *package, uint64_t eocdFilePos)
{
    if (eocdFilePos < ZIP64_EOCD_LOCATOR_FIXED_SIZE) {
        return false;
    }
    Zip64EocdLocator locator = {};
    return SeekPackage(package, eocdFilePos - ZIP64_EOCD_LOCATOR_FIXED_SIZE) &&
           fread(&locator, sizeof(locator), 1, package) == 1 && locator.signature == ZIP64_EOCD_LOCATOR_SIGNATURE;
}

// The outcome of one EOCD candidate of the FindCentralDir tail scan.
enum class EocdScanResult {
    RESOLVED,        // The candidate resolved the location; the outputs are filled.
    NEXT_CANDIDATE,  // The candidate does not resolve it; the scan continues.
    MALFORMED,       // The archive is malformed; the scan stops with a rejection.
};

// Tries one EOCD candidate of the FindCentralDir tail scan. Sentinel offset/size fields
// resolve the location from the zip64 EOCD record; a sentinel candidate without a locator
// is an EOCD-shaped blob inside a zip32 comment, so the scan continues.
EocdScanResult TryEocdCandidate(FILE *package, uint64_t eocdFilePos, CentralDirLocation *centralDir, bool *isZip64)
{
    EndOfCentralDirectory eocd;
    if (!SeekPackage(package, eocdFilePos) || fread(&eocd, sizeof(eocd), 1, package) != 1) {
        return EocdScanResult::MALFORMED;
    }
    if (eocd.signature != EOCD_SIGNATURE) {
        return EocdScanResult::NEXT_CANDIDATE;
    }
    if ((eocd.centralDirOffset == ZIP64_SENTINEL32) || (eocd.centralDirSize == ZIP64_SENTINEL32)) {
        // A real zip64 EOCD is always preceded by a locator; a candidate without one is an
        // EOCD-shaped blob inside the comment of a zip32 archive, so the scan continues.
        if (!HasZip64Locator(package, eocdFilePos)) {
            return EocdScanResult::NEXT_CANDIDATE;
        }
        CentralDirLocation zip64Dir;
        if (!FindZip64CentralDir(package, eocdFilePos, &zip64Dir)) {
            return EocdScanResult::MALFORMED;
        }
        // The central directory must end before the EOCD.
        if (zip64Dir.offset > eocdFilePos || zip64Dir.size > eocdFilePos - zip64Dir.offset) {
            LOG(ERROR, RUNTIME) << "Zip64 central directory out of range";
            return EocdScanResult::MALFORMED;
        }
        *centralDir = zip64Dir;
        *isZip64 = true;
        return EocdScanResult::RESOLVED;
    }
    if (eocd.centralDirOffset > eocdFilePos || eocd.centralDirSize > eocdFilePos - eocd.centralDirOffset) {
        return EocdScanResult::NEXT_CANDIDATE;
    }
    centralDir->offset = eocd.centralDirOffset;
    centralDir->size = eocd.centralDirSize;
    *isZip64 = HasZip64Locator(package, eocdFilePos);
    return EocdScanResult::RESOLVED;
}

// Finds the EOCD and resolves the central directory location. A plain zip32 archive takes
// exactly the historical path; on success @a isZip64 reports the zip64 case.
bool FindCentralDir(FILE *package, CentralDirLocation *centralDir, bool *isZip64)
{
    uint64_t fileSize = 0;
    if (!GetFileSize(package, &fileSize) || fileSize < EOCD_FIXED_SIZE) {
        return false;
    }
    const uint64_t tailSize = std::min<uint64_t>(fileSize, EOCD_FIXED_SIZE + EOCD_MAX_COMMENT_SIZE);
    std::string tail(tailSize, '\0');
    if (!SeekPackage(package, fileSize - tailSize) || fread(tail.data(), 1, tailSize, package) != tailSize) {
        return false;
    }
    for (size_t pos = tailSize - EOCD_FIXED_SIZE + 1; pos-- > 0;) {
        if (tail[pos] != 'P') {
            continue;
        }
        const auto result = TryEocdCandidate(package, fileSize - tailSize + pos, centralDir, isZip64);
        if (result == EocdScanResult::RESOLVED) {
            return true;
        }
        if (result == EocdScanResult::MALFORMED) {
            return false;
        }
    }
    return false;
}

// Finds the zip64 record (header id 0x0001) inside an extra field; @a record and @a recordSize
// receive the record payload. Returns false when the record is absent or the field is malformed.
bool FindZip64ExtraRecord(const uint8_t *extraData, uint16_t extraSize, const uint8_t **record, uint16_t *recordSize)
{
    const uint8_t *cursor = extraData;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    const uint8_t *end = extraData + extraSize;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    while ((cursor + sizeof(uint16_t) + sizeof(uint16_t)) <= end) {
        const auto headerId = static_cast<uint16_t>(ReadLeUint(cursor, sizeof(uint16_t)));
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        const auto dataSize = static_cast<uint16_t>(ReadLeUint(cursor + sizeof(uint16_t), sizeof(uint16_t)));
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        cursor += sizeof(uint16_t) + sizeof(uint16_t);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        if (static_cast<size_t>(dataSize) > static_cast<size_t>(end - cursor)) {
            return false;  // malformed extra field
        }
        if (headerId == ZIP64_EXTRA_FIELD_HEADER_ID) {
            *record = cursor;
            *recordSize = dataSize;
            return true;
        }
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        cursor += dataSize;
    }
    return false;
}

// Consumes one slot of the given byte width of a zip64 extra field record into @a value.
bool ConsumeZip64Slot(const uint8_t *&slot, const uint8_t *slotEnd, size_t width, uint64_t &value)
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    if ((slot + width) > slotEnd) {
        return false;
    }
    value = ReadLeUint(slot, width);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    slot += width;
    return true;
}

// Resolves the zip64 sentinel fields of a central record from its extra field: slots are
// consumed in the fixed order 'uncompressed -> compressed -> offset -> disk' and only for
// sentinel fields; the size/offset slots are 8 bytes, the disk slot 4. Rejects a missing
// or truncated record, or a nonzero disk number (single-disk reader).
bool ResolveZip64Entry(const CentralHeader &centralEntry, const uint8_t *extraData, uint16_t extraSize,
                       CentralEntryInfo *info)
{
    const uint8_t *record = nullptr;
    uint16_t recordSize = 0;
    if (!FindZip64ExtraRecord(extraData, extraSize, &record, &recordSize)) {
        LOG(ERROR, RUNTIME) << "Zip64 sentinel value without a zip64 extra field";
        return false;
    }
    const uint8_t *slot = record;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    const uint8_t *slotEnd = record + recordSize;
    if (centralEntry.uncompressedSize == ZIP64_SENTINEL32 &&
        !ConsumeZip64Slot(slot, slotEnd, sizeof(uint64_t), info->uncompressedSize)) {
        LOG(ERROR, RUNTIME) << "Zip64 extra field too short for the uncompressed size";
        return false;
    }
    if (centralEntry.compressedSize == ZIP64_SENTINEL32 &&
        !ConsumeZip64Slot(slot, slotEnd, sizeof(uint64_t), info->compressedSize)) {
        LOG(ERROR, RUNTIME) << "Zip64 extra field too short for the compressed size";
        return false;
    }
    if (centralEntry.localHeaderOffset == ZIP64_SENTINEL32 &&
        !ConsumeZip64Slot(slot, slotEnd, sizeof(uint64_t), info->localHeaderOffset)) {
        LOG(ERROR, RUNTIME) << "Zip64 extra field too short for the local header offset";
        return false;
    }
    if (centralEntry.diskStart == ZIP64_SENTINEL16) {
        uint64_t diskNumber = 0;
        if (!ConsumeZip64Slot(slot, slotEnd, sizeof(uint32_t), diskNumber)) {
            LOG(ERROR, RUNTIME) << "Zip64 extra field too short for the disk number";
            return false;
        }
        if (diskNumber != 0U) {
            LOG(ERROR, RUNTIME) << "Multi-disk zip64 archives are not supported";
            return false;
        }
    }
    return true;
}

// Resolves the 64-bit sizes of a local header from its extra field (header id 0x0001), for
// sentinel size fields.
bool ResolveZip64LocalSizes(const uint8_t *extraData, uint16_t extraSize, uint64_t &uncompressedSize,
                            uint64_t &compressedSize)
{
    const uint8_t *record = nullptr;
    uint16_t recordSize = 0;
    if (!FindZip64ExtraRecord(extraData, extraSize, &record, &recordSize)) {
        LOG(ERROR, RUNTIME) << "Zip64 local sentinel value without a zip64 extra field";
        return false;
    }
    const uint8_t *slot = record;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    const uint8_t *slotEnd = record + recordSize;
    if (uncompressedSize == ZIP64_SENTINEL32 && !ConsumeZip64Slot(slot, slotEnd, sizeof(uint64_t), uncompressedSize)) {
        LOG(ERROR, RUNTIME) << "Zip64 local extra field too short for the uncompressed size";
        return false;
    }
    if (compressedSize == ZIP64_SENTINEL32 && !ConsumeZip64Slot(slot, slotEnd, sizeof(uint64_t), compressedSize)) {
        LOG(ERROR, RUNTIME) << "Zip64 local extra field too short for the compressed size";
        return false;
    }
    return true;
}

// Reads the local header at @a offset. Sentinel size fields are resolved from the local extra
// field, so the returned sizes are the real values; @a isZip64 reports whether the entry uses
// the zip64 format (a zip64 record in the local extra field), which selects the data
// descriptor width in CheckEntryCoherency.
std::optional<LocalEntryInfo> ReadLocalHeader(FILE *package, uint64_t offset)
{
    LocalEntryInfo entry;
    if (!SeekPackage(package, offset) || fread(&entry.header, sizeof(LocalHeader), 1, package) != 1) {
        return std::nullopt;
    }
    if (entry.header.signature != LOCAL_HEADER_SIGNATURE || entry.header.nameSize >= MAX_FILE_NAME) {
        return std::nullopt;
    }
    entry.name.resize(entry.header.nameSize);
    if (fread(entry.name.data(), 1, entry.header.nameSize, package) != entry.header.nameSize) {
        return std::nullopt;
    }
    entry.uncompressedSize = entry.header.uncompressedSize;
    entry.compressedSize = entry.header.compressedSize;

    // A local extra field carries a zip64 record (header id 0x0001) in two shapes: replacing
    // sentinel size fields, or as a placeholder on a streamed entry (data descriptor flag
    // set, size fields zero). Both mark a zip64 entry; anything else skips the extra field.
    const bool sizesAreSentinel =
        (entry.uncompressedSize == ZIP64_SENTINEL32) || (entry.compressedSize == ZIP64_SENTINEL32);
    const bool hasDataDesc = (entry.header.flags & FLAG_DATA_DESC) != 0U;
    if (!sizesAreSentinel && !hasDataDesc) {
        return entry;
    }
    std::string extra(entry.header.extraSize, '\0');
    if (fread(extra.data(), 1, entry.header.extraSize, package) != entry.header.extraSize) {
        return std::nullopt;
    }
    const auto *extraData = reinterpret_cast<const uint8_t *>(extra.data());
    if (sizesAreSentinel) {
        // Sentinel sizes: the zip64 record holds the real values.
        if (!ResolveZip64LocalSizes(extraData, entry.header.extraSize, entry.uncompressedSize, entry.compressedSize)) {
            return std::nullopt;
        }
        entry.isZip64 = true;
    } else {
        // Streamed entry: its zip64 record holds placeholders, the real sizes live in the data
        // descriptor after the payload; only the format itself is recorded here.
        const uint8_t *record = nullptr;
        uint16_t recordSize = 0;
        entry.isZip64 = FindZip64ExtraRecord(extraData, entry.header.extraSize, &record, &recordSize);
    }
    return entry;
}

bool ReadCentralHeader(FILE *package, uint64_t offset, CentralHeader *header, std::string *name)
{
    if (!SeekPackage(package, offset) || fread(header, sizeof(CentralHeader), 1, package) != 1) {
        return false;
    }
    if (header->signature != CENTRAL_HEADER_SIGNATURE || header->nameSize >= MAX_FILE_NAME) {
        return false;
    }
    name->resize(header->nameSize);
    return fread(name->data(), 1, header->nameSize, package) == header->nameSize;
}

// Whether any field of a central record holds a zip64 sentinel value.
bool HasZip64Sentinel(const CentralHeader &header)
{
    return (header.uncompressedSize == ZIP64_SENTINEL32) || (header.compressedSize == ZIP64_SENTINEL32) ||
           (header.localHeaderOffset == ZIP64_SENTINEL32) || (header.diskStart == ZIP64_SENTINEL16);
}

// Resolves the sentinel fields of the central record at @a pos from its zip64 extra field into
// @a info; the non-sentinel fields are already filled from the record itself.
PackageReadResult ResolveCentralZip64Fields(FILE *package, uint64_t pos, const CentralHeader &header,
                                            const std::string &entryName, CentralEntryInfo *info)
{
    std::string extra(header.extraSize, '\0');
    if (!SeekPackage(package, pos + CENTRAL_HEADER_FIXED_SIZE + header.nameSize) ||
        fread(extra.data(), 1, header.extraSize, package) != header.extraSize) {
        return PackageReadResult::OPEN_FAILED;
    }
    if (!ResolveZip64Entry(header, reinterpret_cast<const uint8_t *>(extra.data()), header.extraSize, info)) {
        LOG(ERROR, RUNTIME) << "Malformed zip64 extra field for entry '" << entryName << "'";
        return PackageReadResult::OPEN_FAILED;
    }
    return PackageReadResult::OK;
}

// Fills @a info from the central record at @a pos: the non-sentinel fields are taken from the
// record itself, the zip64 sentinel fields are resolved from its extra field.
PackageReadResult FillCentralInfo(FILE *package, uint64_t pos, const CentralHeader &header,
                                  const std::string &entryName, CentralEntryInfo *info)
{
    info->localHeaderOffset = header.localHeaderOffset;
    info->compressedSize = header.compressedSize;
    info->uncompressedSize = header.uncompressedSize;
    info->crc = header.crc;
    info->compressionMethod = header.compressionMethod;
    if (!HasZip64Sentinel(header)) {
        return PackageReadResult::OK;
    }
    return ResolveCentralZip64Fields(package, pos, header, entryName, info);
}

// Selects the entry like the historical extractortool did: the LAST central-directory record
// under @a entryName. Sentinel fields of a zip64 record are resolved from its extra field. A
// malformed archive (no EOCD, unparseable or boundary-exceeding central records) returns
// OPEN_FAILED; a valid archive without the sought entry returns NO_ABC_ENTRY.
PackageReadResult FindLastCentralEntry(FILE *package, const std::string &entryName, CentralEntryInfo *info)
{
    CentralDirLocation centralDir;
    bool isZip64 = false;
    if (!FindCentralDir(package, &centralDir, &isZip64)) {
        return PackageReadResult::OPEN_FAILED;
    }
    const uint64_t end = centralDir.offset + centralDir.size;
    bool found = false;
    uint64_t pos = centralDir.offset;
    while (pos < end) {
        if (end - pos < CENTRAL_HEADER_FIXED_SIZE) {
            return PackageReadResult::OPEN_FAILED;
        }
        CentralHeader header;
        std::string name;
        if (!ReadCentralHeader(package, pos, &header, &name)) {
            return PackageReadResult::OPEN_FAILED;
        }
        const uint64_t recordSize = CENTRAL_HEADER_FIXED_SIZE + header.nameSize + header.extraSize + header.commentSize;
        if (recordSize > end - pos) {
            return PackageReadResult::OPEN_FAILED;
        }
        if (name == entryName) {
            const auto result = FillCentralInfo(package, pos, header, entryName, info);
            if (result != PackageReadResult::OK) {
                return result;
            }
            found = true;
        }
        pos += recordSize;
    }
    return found ? PackageReadResult::OK : PackageReadResult::NO_ABC_ENTRY;
}

// The historical extractortool's IsEntryDataConsistent: walking the local headers from the
// archive start, the first header named @a entryName must sit at @a localHeaderOffset. Each
// step is bounded by the remaining file length, so the traversal cannot wrap or stall.
bool IsEntryDataConsistent(FILE *package, const std::string &entryName, uint64_t localHeaderOffset)
{
    uint64_t fileSize = 0;
    if (!GetFileSize(package, &fileSize)) {
        return false;
    }
    uint64_t currentOffset = 0;
    while (currentOffset <= localHeaderOffset) {
        const auto entry = ReadLocalHeader(package, currentOffset);
        if (!entry.has_value()) {
            return false;
        }
        if (entry->name == entryName) {
            return currentOffset == localHeaderOffset;
        }
        if ((entry->header.flags & FLAG_DATA_DESC) != 0U) {
            return false;
        }
        const uint64_t headerEnd =
            currentOffset + LOCAL_HEADER_FIXED_SIZE + entry->header.nameSize + entry->header.extraSize;
        // The header itself and the declared payload must fit into the file: a plain
        // 'nextOffset > fileSize' check is blind to a 64-bit size that wraps the sum around.
        if (headerEnd > fileSize || entry->compressedSize > fileSize - headerEnd) {
            return false;
        }
        const uint64_t nextOffset = headerEnd + entry->compressedSize;
        if (nextOffset <= currentOffset) {
            return false;
        }
        currentOffset = nextOffset;
    }
    return false;
}

#ifdef ENABLE_ABILITY_EXTRACTOR
// The foundation GetSafeData tolerates DATA_DESCRIPTOR_SET and READ_ERROR, which the historical
// reader rejected; gate `.hap` / `.hqf` with the strict traversal first (`.hsp` stays exempt).
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
PackageReadResult ReadPackageAbcByFoundation(const std::string &packagePath, std::string_view suffix,
                                             const std::string &entryName, const std::string &openedAs,
                                             std::unique_ptr<const panda_file::File> &outPf)
{
    if (suffix != HSP_SUFFIX) {
        FILE *package = fopen(packagePath.c_str(), PACKAGE_OPEN_MODE);
        if (package == nullptr) {
            return PackageReadResult::OPEN_FAILED;
        }
        CentralEntryInfo central;
        const auto result = FindLastCentralEntry(package, entryName, &central);
        if (result != PackageReadResult::OK) {
            (void)fclose(package);
            return result;
        }
        bool consistent = IsEntryDataConsistent(package, entryName, central.localHeaderOffset);
        (void)fclose(package);
        if (!consistent) {
            return PackageReadResult::NO_ABC_ENTRY;
        }
    }
    std::shared_ptr<FileMapper> safeData;
    if (suffix == HSP_SUFFIX) {
        ZipFile packageZip(packagePath);
        if (!packageZip.Open()) {
            return PackageReadResult::OPEN_FAILED;
        }
        safeData = GetSafeDataForHspAsShared(packageZip, entryName);
    } else {
        auto extractor = std::make_shared<Extractor>(packagePath);
        if (extractor == nullptr || !extractor->Init()) {
            return PackageReadResult::OPEN_FAILED;
        }
        safeData = GetSafeDataAsShared(*extractor, entryName);
    }
    if (safeData == nullptr) {
        return PackageReadResult::NO_ABC_ENTRY;
    }

    outPf = panda_file::OpenPandaFileFromSecureMemory(safeData->GetDataPtr(), safeData->GetDataLen(), openedAs);
    return outPf == nullptr ? PackageReadResult::OPEN_FAILED : PackageReadResult::OK;
}
#else

#ifdef PANDA_TARGET_OHOS
// XPM-backed file mapping like the historical extractor: OpenPandaFileFromSecureMemory validates
// the address against /proc/self/xpm_region on XPM-enabled systems. Stored entries map their
// payload, compressed entries map compressed bytes and fail the abc validation downstream.
constexpr uint32_t MAP_XPM = 0x40U;

// NOLINTNEXTLINE(modernize-avoid-c-arrays)
uint8_t *MapZipEntry(FILE *package, uint64_t dataOffset, uint64_t mapLength, size_t *entrySize)
{
    const size_t pageSize = os::mem::GetPageSize();
    const uint64_t adjust = dataOffset % pageSize;
    const uint64_t mapTotal = mapLength + adjust;
    // The page-adjusted mapping length must survive the size_t narrowing intact.
    if (mapTotal != static_cast<uint64_t>(static_cast<size_t>(mapTotal))) {
        LOG(ERROR, RUNTIME) << "Package entry at offset " << dataOffset << " mapped size " << mapTotal
                            << " exceeds the address space limit "
                            << static_cast<uint64_t>(std::numeric_limits<size_t>::max());
        return nullptr;
    }
    // The mapped region must lie inside the file; an entry ending exactly at the EOF stays valid.
    uint64_t fileSize = 0;
    if (!GetFileSize(package, &fileSize) || dataOffset > fileSize || mapLength > fileSize - dataOffset) {
        LOG(ERROR, RUNTIME) << "Package entry at offset " << dataOffset << " mapped size " << mapLength
                            << " exceeds the file size " << fileSize;
        return nullptr;
    }
    void *base = mmap(nullptr, static_cast<size_t>(mapTotal), os::mem::MMAP_PROT_READ,
                      os::mem::MMAP_FLAG_PRIVATE | MAP_XPM, fileno(package), static_cast<off_t>(dataOffset - adjust));
    if (base == MAP_FAILED) {
        LOG(ERROR, RUNTIME) << "Cannot map package entry at offset " << dataOffset;
        return nullptr;
    }
    *entrySize = static_cast<size_t>(mapLength);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    return reinterpret_cast<uint8_t *>(base) + adjust;
}
#else
// The mapping deliberately outlives the caller (SAFE_ABC lifetime) and carries no allocator
// bookkeeping.
// NOLINTNEXTLINE(modernize-avoid-c-arrays)
uint8_t *ReadZipEntryData(FILE *package, uint64_t dataOffset, uint64_t size, size_t *mapSize)
{
    // The entry data must lie inside the file, checked before the alignment computation: a
    // declared size beyond the file end can never be read, and a validated size keeps the
    // page-rounding arithmetic from wrapping.
    uint64_t fileSize = 0;
    if (!GetFileSize(package, &fileSize) || dataOffset > fileSize || size > fileSize - dataOffset) {
        LOG(ERROR, RUNTIME) << "Package entry at offset " << dataOffset << " mapped size " << size
                            << " exceeds the file size " << fileSize;
        return nullptr;
    }
    const size_t pageSize = os::mem::GetPageSize();
    const uint64_t sizeAligned = (size + pageSize - 1) & ~(static_cast<uint64_t>(pageSize) - 1);
    // The page-aligned allocation must survive the size_t narrowing intact.
    if (sizeAligned != static_cast<uint64_t>(static_cast<size_t>(sizeAligned))) {
        LOG(ERROR, RUNTIME) << "Package entry at offset " << dataOffset << " mapped size " << sizeAligned
                            << " exceeds the address space limit "
                            << static_cast<uint64_t>(std::numeric_limits<size_t>::max());
        return nullptr;
    }
    *mapSize = static_cast<size_t>(sizeAligned);
    auto *data = reinterpret_cast<uint8_t *>(os::mem::MapRWAnonymousRaw(*mapSize, false));
    if (data == nullptr) {
        return nullptr;
    }
    if (!SeekPackage(package, dataOffset) ||
        fread(data, 1, static_cast<size_t>(size), package) != static_cast<size_t>(size)) {
        (void)os::mem::UnmapRaw(data, *mapSize);
        return nullptr;
    }
    return data;
}
#endif

constexpr uint32_t DATA_DESC_SIGNATURE = 0x08074b50U;
constexpr uint16_t COMPRESSION_METHOD_DEFLATED = 8U;

// Reads the data descriptor after the entry payload and fills the crc/size outputs from it.
template <typename Descriptor>
bool ReadDataDescriptor(FILE *package, uint64_t descOffset, uint32_t *crc, uint64_t *compressedSize,
                        uint64_t *uncompressedSize)
{
    Descriptor desc;
    if (!SeekPackage(package, descOffset) || fread(&desc, sizeof(desc), 1, package) != 1) {
        return false;
    }
    if (desc.signature != DATA_DESC_SIGNATURE) {
        return false;
    }
    *crc = desc.crc;
    *compressedSize = desc.compressedSize;
    *uncompressedSize = desc.uncompressedSize;
    return true;
}

// The historical extractortool's CheckCoherencyLocalHeader + CheckDataDesc: the local header
// must be coherent with the central record (method, CRC, sizes), the data descriptor taking
// precedence when the DD flag is set: 24 bytes for a zip64 entry, 16 for a zip32 one.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
bool CheckEntryCoherency(FILE *package, const std::string &entryName, const CentralEntryInfo &central,
                         uint64_t *dataOffset)
{
    const auto local = ReadLocalHeader(package, central.localHeaderOffset);
    if (!local.has_value() || local->name != entryName) {
        return false;
    }
    if (local->header.compressionMethod != central.compressionMethod ||
        (central.compressionMethod != 0U && central.compressionMethod != COMPRESSION_METHOD_DEFLATED)) {
        return false;
    }
    *dataOffset =
        central.localHeaderOffset + LOCAL_HEADER_FIXED_SIZE + local->header.nameSize + local->header.extraSize;
    uint32_t crc = local->header.crc;
    uint64_t compressedSize = local->compressedSize;
    uint64_t uncompressedSize = local->uncompressedSize;
    if ((local->header.flags & FLAG_DATA_DESC) != 0U) {
        const uint64_t descOffset = *dataOffset + central.compressedSize;
        const bool descriptorRead =
            local->isZip64
                ? ReadDataDescriptor<DataDescriptor64>(package, descOffset, &crc, &compressedSize, &uncompressedSize)
                : ReadDataDescriptor<DataDescriptor>(package, descOffset, &crc, &compressedSize, &uncompressedSize);
        if (!descriptorRead) {
            return false;
        }
    }
    return central.crc == crc && central.compressedSize == compressedSize &&
           central.uncompressedSize == uncompressedSize;
}

// Locates and validates the abc entry; `.hap` / `.hqf` must pass the consistency traversal,
// `.hsp` stays exempt. On success @a dataOffset and @a compressedSize describe the entry payload.
PackageReadResult FindAndValidateEntry(FILE *package, std::string_view suffix, const std::string &entryName,
                                       uint64_t *dataOffset, uint64_t *compressedSize)
{
    CentralEntryInfo central;
    const auto result = FindLastCentralEntry(package, entryName, &central);
    if (result != PackageReadResult::OK) {
        return result;
    }
    if (suffix != HSP_SUFFIX && !IsEntryDataConsistent(package, entryName, central.localHeaderOffset)) {
        LOG(ERROR, RUNTIME) << "Package entry '" << entryName << "' fails the local header consistency check";
        return PackageReadResult::NO_ABC_ENTRY;
    }
    if (!CheckEntryCoherency(package, entryName, central, dataOffset)) {
        LOG(ERROR, RUNTIME) << "Package entry '" << entryName << "' fails the coherency check";
        return PackageReadResult::NO_ABC_ENTRY;
    }
    *compressedSize = central.compressedSize;
    return PackageReadResult::OK;
}

PackageReadResult ReadPackageAbcByBuiltin(const std::string &packagePath, std::string_view suffix,
                                          const std::string &entryName, const std::string &openedAs,
                                          std::unique_ptr<const panda_file::File> &outPf)
{
    FILE *package = fopen(packagePath.c_str(), PACKAGE_OPEN_MODE);
    if (package == nullptr) {
        LOG(ERROR, RUNTIME) << "Cannot open package '" << packagePath << "'";
        return PackageReadResult::OPEN_FAILED;
    }
    uint64_t dataOffset = 0;
    uint64_t compressedSize = 0;
    const auto result = FindAndValidateEntry(package, suffix, entryName, &dataOffset, &compressedSize);
    if (result != PackageReadResult::OK) {
        (void)fclose(package);
        return result;
    }
    // The entry payload must fit into size_t: a 32-bit target cannot load a larger entry, and
    // a truncated size would silently load only part of the data.
    if (compressedSize != static_cast<uint64_t>(static_cast<size_t>(compressedSize))) {
        LOG(ERROR, RUNTIME) << "Package entry '" << entryName << "' size " << compressedSize
                            << " exceeds the address space limit "
                            << static_cast<uint64_t>(std::numeric_limits<size_t>::max());
        (void)fclose(package);
        return PackageReadResult::OPEN_FAILED;
    }
    size_t entrySize = 0;
    // NOLINTNEXTLINE(modernize-avoid-c-arrays)
    uint8_t *entryData = nullptr;
#ifdef PANDA_TARGET_OHOS
    entryData = MapZipEntry(package, dataOffset, compressedSize, &entrySize);
#else
    size_t mapSize = 0;
    entryData = ReadZipEntryData(package, dataOffset, compressedSize, &mapSize);
    entrySize = static_cast<size_t>(compressedSize);
#endif
    (void)fclose(package);
    if (entryData == nullptr) {
        LOG(ERROR, RUNTIME) << "Cannot read package entry '" << entryName << "' from '" << packagePath << "'";
        return PackageReadResult::NO_ABC_ENTRY;
    }
    outPf = panda_file::OpenPandaFileFromSecureMemory(entryData, entrySize, openedAs);
    if (outPf == nullptr) {
#ifndef PANDA_TARGET_OHOS
        (void)os::mem::UnmapRaw(entryData, mapSize);
#endif
        return PackageReadResult::OPEN_FAILED;
    }
    return PackageReadResult::OK;
}
#endif
}  // namespace

PackageReadResult ReadPackageAbc(const std::string &packagePath, std::string_view suffix,
                                 std::unique_ptr<const panda_file::File> &outPf, std::string_view fileLabel)
{
    const std::string entryName = GetPackageEntryName(packagePath, suffix);
    if (!StringEndWith(entryName, EXT_NAME_ABC)) {
        return PackageReadResult::NO_ABC_ENTRY;
    }
    const std::string abcPathForLabel = GetAbcPathFromPackagePath(packagePath, suffix);
    const std::string openedAs(fileLabel.empty() ? std::string_view(abcPathForLabel) : fileLabel);

#ifdef ENABLE_ABILITY_EXTRACTOR
    return ReadPackageAbcByFoundation(packagePath, suffix, entryName, openedAs, outPf);
#else
    return ReadPackageAbcByBuiltin(packagePath, suffix, entryName, openedAs, outPf);
#endif
}

}  // namespace ark::ets
