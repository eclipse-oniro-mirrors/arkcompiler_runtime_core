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

// Compiled into test builds only: the production package reading goes through the foundation
// extractor. The loader locates and maps the entry without consistency validation.

#include "plugins/ets/runtime/types/ets_abc_package.h"

#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <string>

#include "libarkbase/os/mem.h"
#include "libarkbase/utils/logger.h"

namespace ark::ets {
namespace {

#ifdef PANDA_TARGET_WINDOWS
constexpr char const *PACKAGE_OPEN_MODE = "rb";
#else
constexpr char const *PACKAGE_OPEN_MODE = "rbe";
#endif

// Zip local file header layout.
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

// Entry values as resolved from the central directory: 64-bit for zip64 entries.
struct CentralEntryInfo {
    uint64_t localHeaderOffset = 0;
    uint64_t compressedSize = 0;
    uint64_t uncompressedSize = 0;
    uint32_t crc = 0;
    uint16_t compressionMethod = 0;
};

// The local header of an entry: the raw header record, its name and the sizes with the zip64
// sentinel fields resolved from the local extra field.
struct LocalEntryInfo {
    LocalHeader header;
    std::string name;
    uint64_t uncompressedSize = 0;
    uint64_t compressedSize = 0;
};

constexpr uint32_t LOCAL_HEADER_SIGNATURE = 0x04034b50U;
constexpr uint32_t CENTRAL_HEADER_SIGNATURE = 0x02014b50U;
constexpr uint32_t EOCD_SIGNATURE = 0x06054b50U;
constexpr uint32_t ZIP64_EOCD_LOCATOR_SIGNATURE = 0x07064b50U;
constexpr uint32_t ZIP64_EOCD_SIGNATURE = 0x06064b50U;
constexpr uint16_t ZIP64_EXTRA_FIELD_HEADER_ID = 0x0001U;
constexpr uint32_t ZIP64_SENTINEL32 = 0xFFFFFFFFU;
constexpr uint16_t ZIP64_SENTINEL16 = 0xFFFFU;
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

// Reads the local header at @a offset; sentinel size fields are resolved from the local extra
// field, so the returned sizes are the real values.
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
    if (entry.uncompressedSize != ZIP64_SENTINEL32 && entry.compressedSize != ZIP64_SENTINEL32) {
        return entry;
    }
    std::string extra(entry.header.extraSize, '\0');
    if (fread(extra.data(), 1, entry.header.extraSize, package) != entry.header.extraSize) {
        return std::nullopt;
    }
    const auto *extraData = reinterpret_cast<const uint8_t *>(extra.data());
    if (!ResolveZip64LocalSizes(extraData, entry.header.extraSize, entry.uncompressedSize, entry.compressedSize)) {
        return std::nullopt;
    }
    return entry;
}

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
// Whether the entry payload fits the address space; a 32-bit target cannot load a larger entry.
bool SizeFitsAddressSpace(uint64_t size)
{
    return size == static_cast<uint64_t>(static_cast<size_t>(size));
}

// Maps the entry payload; @a mapSize receives the host allocation size for a later unmap.
// NOLINTNEXTLINE(modernize-avoid-c-arrays)
uint8_t *MapEntryPayload(FILE *package, const CentralEntryInfo &central, const LocalEntryInfo &local, size_t *entrySize,
                         [[maybe_unused]] size_t *mapSize)
{
    const uint64_t dataOffset =
        central.localHeaderOffset + LOCAL_HEADER_FIXED_SIZE + local.header.nameSize + local.header.extraSize;
#ifdef PANDA_TARGET_OHOS
    // The XPM mapping carries no allocation bookkeeping.
    return MapZipEntry(package, dataOffset, central.compressedSize, entrySize);
#else
    auto *data = ReadZipEntryData(package, dataOffset, central.compressedSize, mapSize);
    *entrySize = static_cast<size_t>(central.compressedSize);
    return data;
#endif
}

}  // namespace

// Locates the abc entry and maps its payload; the loader only parses, it does not validate.
PackageReadResult ReadPackageAbcByBuiltin(const std::string &packagePath, const std::string &entryName,
                                          const std::string &openedAs, std::unique_ptr<const panda_file::File> &outPf)
{
    FILE *package = fopen(packagePath.c_str(), PACKAGE_OPEN_MODE);
    if (package == nullptr) {
        LOG(ERROR, RUNTIME) << "Cannot open package '" << packagePath << "'";
        return PackageReadResult::OPEN_FAILED;
    }
    CentralEntryInfo central;
    const auto result = FindLastCentralEntry(package, entryName, &central);
    if (result != PackageReadResult::OK) {
        (void)fclose(package);
        return result;
    }
    const auto local = ReadLocalHeader(package, central.localHeaderOffset);
    if (!local.has_value() || local->name != entryName) {
        (void)fclose(package);
        return PackageReadResult::NO_ABC_ENTRY;
    }
    if (!SizeFitsAddressSpace(central.compressedSize)) {
        LOG(ERROR, RUNTIME) << "Package entry '" << entryName << "' size " << central.compressedSize
                            << " exceeds the address space limit";
        (void)fclose(package);
        return PackageReadResult::OPEN_FAILED;
    }
    size_t entrySize = 0;
    size_t mapSize = 0;
    // NOLINTNEXTLINE(modernize-avoid-c-arrays)
    uint8_t *entryData = MapEntryPayload(package, central, *local, &entrySize, &mapSize);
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

}  // namespace ark::ets
