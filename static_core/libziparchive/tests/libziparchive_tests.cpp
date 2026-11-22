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

#include "zip_archive.h"
#include "libarkfile/file.h"
#include "libarkbase/os/file.h"
#include "libarkbase/os/mem.h"
#include "libarkbase/utils/arch.h"

#include "assembly-emitter.h"
#include "assembly-parser.h"

#include <cstdio>
#include <cstdint>
#include <fstream>
#include <vector>
#include <sstream>
#include <gtest/gtest.h>
#include <cstddef>
#include <memory>
#include <securec.h>

#include <climits>
#include <cstdlib>
#include <fcntl.h>
#include <sys/stat.h>

namespace ark::test {

#define GTEST_COUT std::cerr << "[          ] [ INFO ]"

constexpr char const *FILLER_TEXT =
    "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Cras feugiat et odio ac sollicitudin. Maecenas "
    "lobortis ultrices eros sed pharetra. Phasellus in tortor rhoncus, aliquam augue ac, gravida elit. Sed "
    "molestie dolor a vulputate tincidunt. Proin a tellus quam. Suspendisse id feugiat elit, non ornare lacus. "
    "Mauris arcu ex, pretium quis dolor ut, porta iaculis eros. Vestibulum sagittis placerat diam, vitae "
    "efficitur turpis ultrices sit amet. Etiam elementum bibendum congue. In sit amet dolor ultricies, suscipit "
    "arcu ac, molestie urna. Mauris ultrices volutpat massa quis ultrices. Suspendisse rutrum lectus sit amet "
    "metus laoreet, non porta sapien venenatis. Fusce ut massa et purus elementum lacinia. Sed tempus bibendum "
    "pretium.";

constexpr size_t MAX_BUFFER_SIZE = 2048;
constexpr size_t MAX_DIR_SIZE = 64;

static void GenerateZipfile(const char *data, const char *archivename, int n, std::vector<uint8_t> &pfData,
                            int level = Z_BEST_COMPRESSION)
{
    // Delete the test archive, so it doesn't keep growing as we run this test
    remove(archivename);

    // Create and append a directory entry for testing
    std::vector<uint8_t> emptyVector;
    int ret = CreateOrAddFileIntoZip(archivename, "directory/", &emptyVector, APPEND_STATUS_CREATE, level);
    if (ret != 0) {
        ASSERT_EQ(1, 0) << "CreateOrAddFileIntoZip for directory failed!";
        return;
    }

    // NOLINTNEXTLINE(modernize-avoid-c-arrays)
    char archiveFilename[MAX_DIR_SIZE];
    // NOLINTNEXTLINE(modernize-avoid-c-arrays)
    char buf[MAX_BUFFER_SIZE];

    // Append a bunch of text files to the test archive
    for (int i = (n - 1); i >= 0; --i) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
        (void)sprintf_s(archiveFilename, sizeof(archiveFilename), "%u.txt", i);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
        (void)sprintf_s(buf, sizeof(buf), "%u %s %u", (n - 1) - i, data, i);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        std::vector<uint8_t> fillerData(buf, buf + strlen(buf) + 1);
        ret = CreateOrAddFileIntoZip(archivename, archiveFilename, &fillerData, APPEND_STATUS_ADDINZIP, level);
        if (ret != 0) {
            ASSERT_EQ(1, 0) << "CreateOrAddFileIntoZip for " << i << ".txt failed!";
            return;
        }
    }

    // Append a file into directory entry for testing
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    (void)sprintf_s(buf, sizeof(buf), "%u %s %u", n, data, n);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    std::vector<uint8_t> fillerData(buf, buf + strlen(buf) + 1);
    ret = CreateOrAddFileIntoZip(archivename, "directory/indirectory.txt", &fillerData, APPEND_STATUS_ADDINZIP, level);
    if (ret != 0) {
        ASSERT_EQ(1, 0) << "CreateOrAddFileIntoZip for directory/indirectory.txt failed!";
        return;
    }

    // Add a pandafile into zip for testing
    ret = CreateOrAddFileIntoZip(archivename, "classes.abc", &pfData, APPEND_STATUS_ADDINZIP, level);
    if (ret != 0) {
        ASSERT_EQ(1, 0) << "CreateOrAddFileIntoZip for classes.abc failed!";
        return;
    }
}

static void UnzipFileCheckDirectory(const char *archivename, char *filename, int level = Z_BEST_COMPRESSION)
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    (void)sprintf_s(filename, MAX_DIR_SIZE, "directory/");

    ZipArchiveHandle zipfile = nullptr;
    FILE *myfile = fopen(archivename, "rbe");

    if (OpenArchiveFile(zipfile, myfile) != 0) {
        fclose(myfile);
        ASSERT_EQ(1, 0) << "OpenArchiveFILE error.";
        return;
    }
    if (LocateFile(zipfile, filename) != 0) {
        CloseArchiveFile(zipfile);
        fclose(myfile);
        ASSERT_EQ(1, 0) << "LocateFile error.";
        return;
    }
    EntryFileStat entry = EntryFileStat();
    if (GetCurrentFileInfo(zipfile, &entry) != 0) {
        CloseArchiveFile(zipfile);
        fclose(myfile);
        ASSERT_EQ(1, 0) << "GetCurrentFileInfo test error.";
        return;
    }
    if (OpenCurrentFile(zipfile) != 0) {
        CloseCurrentFile(zipfile);
        CloseArchiveFile(zipfile);
        fclose(myfile);
        ASSERT_EQ(1, 0) << "OpenCurrentFile test error.";
        return;
    }

    GetCurrentFileOffset(zipfile, &entry);

    uint32_t uncompressedLength = entry.GetUncompressedSize();

    ASSERT_GT(entry.GetOffset(), 0);
    if (level == Z_NO_COMPRESSION) {
        ASSERT_FALSE(entry.IsCompressed());
    } else {
        ASSERT_TRUE(entry.IsCompressed());
    }

    GTEST_COUT << "Filename: " << filename << ", Uncompressed size: " << uncompressedLength
               << "Compressed size: " << entry.GetCompressedSize() << "Compressed(): " << entry.IsCompressed()
               << "entry offset: " << entry.GetOffset() << "\n";

    CloseCurrentFile(zipfile);
    CloseArchiveFile(zipfile);
    fclose(myfile);
}

static void CloseArchiveAndCurrentFile(ZipArchiveHandle zipfile, FILE *myfile)
{
    CloseCurrentFile(zipfile);
    CloseArchiveFile(zipfile);
    (void)fclose(myfile);
}

static std::string OpenArchiveAndCurrentFile(ZipArchiveHandle &zipfile, char *filename, FILE *myfile,
                                             EntryFileStat *entry)
{
    if (OpenArchiveFile(zipfile, myfile) != 0) {
        fclose(myfile);
        return "OpenArchiveFILE error.";
    }
    if (LocateFile(zipfile, filename) != 0) {
        CloseArchiveFile(zipfile);
        fclose(myfile);
        return "LocateFile error.";
    }

    if (GetCurrentFileInfo(zipfile, entry) != 0) {
        CloseArchiveFile(zipfile);
        fclose(myfile);
        return "GetCurrentFileInfo test error.";
    }
    if (OpenCurrentFile(zipfile) != 0) {
        CloseArchiveAndCurrentFile(zipfile, myfile);
        return "OpenCurrentFile test error.";
    }

    return {};
}

static std::string ExtractFile(ZipArchiveHandle &zipfile, FILE *myfile, uint32_t uncompressedLength, char *buf)
{
    // Extract to mem buffer accroding to entry info.
    uint32_t pageSize = os::mem::GetPageSize();
    ASSERT(pageSize != 0);
    uint32_t minPages = uncompressedLength / pageSize;
    uint32_t sizeToMmap = uncompressedLength % pageSize == 0 ? minPages * pageSize : (minPages + 1) * pageSize;
    // we will use mem in memcmp, so donnot poision it!
    void *mem = os::mem::MapRWAnonymousRaw(sizeToMmap, false);
    if (mem == nullptr) {
        CloseArchiveAndCurrentFile(zipfile, myfile);
        return "Can't mmap anonymous!";
    }

    if (ExtractToMemory(zipfile, reinterpret_cast<uint8_t *>(mem), sizeToMmap) != 0) {
        os::mem::UnmapRaw(mem, sizeToMmap);
        CloseArchiveAndCurrentFile(zipfile, myfile);
        return "Can't extract!";
    }

    // Make sure the extraction really succeeded.
    size_t dlen = strlen(buf);
    if (uncompressedLength != (dlen + 1)) {
        os::mem::UnmapRaw(mem, sizeToMmap);
        CloseArchiveAndCurrentFile(zipfile, myfile);
        std::ostringstream out;
        out << "ExtractToMemory() failed!, uncompressed_length is " << (uncompressedLength - 1)
            << ", original strlen is " << dlen;
        return out.str();
    }

    if (memcmp(mem, buf, dlen) != 0) {
        os::mem::UnmapRaw(mem, sizeToMmap);
        CloseArchiveAndCurrentFile(zipfile, myfile);
        return "ExtractToMemory() memcmp failed!";
    }

    os::mem::UnmapRaw(mem, sizeToMmap);

    return {};
}

static std::string ExtractPandaFile(ZipArchiveHandle &zipfile, FILE *myfile, uint32_t uncompressedLength,
                                    std::vector<uint8_t> &pfData)
{
    // Extract to mem buffer accroding to entry info.
    uint32_t pageSize = os::mem::GetPageSize();
    ASSERT(pageSize != 0);
    uint32_t minPages = uncompressedLength / pageSize;
    uint32_t sizeToMmap = uncompressedLength % pageSize == 0 ? minPages * pageSize : (minPages + 1) * pageSize;
    // we will use mem in memcmp, so donnot poision it!
    void *mem = os::mem::MapRWAnonymousRaw(sizeToMmap, false);
    if (mem == nullptr) {
        CloseArchiveAndCurrentFile(zipfile, myfile);
        return "Can't mmap anonymous!";
    }

    int ret = ExtractToMemory(zipfile, reinterpret_cast<uint8_t *>(mem), sizeToMmap);
    if (ret != 0) {
        os::mem::UnmapRaw(mem, sizeToMmap);
        CloseArchiveAndCurrentFile(zipfile, myfile);
        return "Can't extract!";
    }

    // Make sure the extraction really succeeded.
    if (uncompressedLength != pfData.size()) {
        os::mem::UnmapRaw(mem, sizeToMmap);
        CloseArchiveAndCurrentFile(zipfile, myfile);
        std::ostringstream out;
        out << "ExtractToMemory() failed!, uncompressed_length is " << uncompressedLength
            << ", original pf_data size is " << pfData.size() << "\n";
        return out.str();
    }

    if (memcmp(mem, pfData.data(), pfData.size()) != 0) {
        os::mem::UnmapRaw(mem, sizeToMmap);
        CloseArchiveAndCurrentFile(zipfile, myfile);
        return "ExtractToMemory() memcmp failed!";
    }

    os::mem::UnmapRaw(mem, sizeToMmap);

    return {};
}

static void UnzipFileCheckTxt(const char *archivename, char *filename, const char *data, int n,
                              int level = Z_BEST_COMPRESSION)
{
    for (int i = 0; i < n; i++) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
        (void)sprintf_s(filename, MAX_DIR_SIZE, "%u.txt", i);

        // NOLINTNEXTLINE(modernize-avoid-c-arrays)
        char buf[MAX_BUFFER_SIZE];
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
        (void)sprintf_s(buf, sizeof(buf), "%u %s %u", (n - 1) - i, data, i);

        ZipArchiveHandle zipfile = nullptr;
        FILE *myfile = fopen(archivename, "rbe");
        EntryFileStat entry = EntryFileStat();

        std::string errorMessage = OpenArchiveAndCurrentFile(zipfile, filename, myfile, &entry);
        if (!errorMessage.empty()) {
            ASSERT_EQ(1, 0) << errorMessage.c_str();
        }

        GetCurrentFileOffset(zipfile, &entry);

        uint32_t uncompressedLength = entry.GetUncompressedSize();
        if (uncompressedLength == 0) {
            CloseArchiveAndCurrentFile(zipfile, myfile);
            ASSERT_EQ(1, 0) << "Entry file has zero length! Readed bad data!";
        }
        ASSERT_GT(entry.GetOffset(), 0);
        ASSERT_EQ(uncompressedLength, strlen(buf) + 1);
        if (level == Z_NO_COMPRESSION) {
            ASSERT_EQ(uncompressedLength, entry.GetCompressedSize());
            ASSERT_FALSE(entry.IsCompressed());
        } else {
            ASSERT_GE(uncompressedLength, entry.GetCompressedSize());
            ASSERT_TRUE(entry.IsCompressed());
        }

        GTEST_COUT << "Filename: " << filename << ", Uncompressed size: " << uncompressedLength
                   << "Compressed size: " << entry.GetCompressedSize() << "Compressed(): " << entry.IsCompressed()
                   << "entry offset: " << entry.GetOffset() << "\n";

        {
            errorMessage = ExtractFile(zipfile, myfile, uncompressedLength, buf);
            if (!errorMessage.empty()) {
                ASSERT_EQ(1, 0) << errorMessage.c_str();
            }

            GTEST_COUT << "Successfully extracted file " << filename << " from " << archivename << ", size is "
                       << uncompressedLength << "\n";
        }

        CloseArchiveAndCurrentFile(zipfile, myfile);
    }
}

static void UnzipFileCheckPandaFile(const char *archivename, char *filename, std::vector<uint8_t> &pfData,
                                    int level = Z_BEST_COMPRESSION)
{
    {
        ZipArchiveHandle zipfile = nullptr;
        FILE *myfile = fopen(archivename, "rbe");
        EntryFileStat entry = EntryFileStat();

        std::string errorMessage = OpenArchiveAndCurrentFile(zipfile, filename, myfile, &entry);
        if (!errorMessage.empty()) {
            ASSERT_EQ(1, 0) << errorMessage.c_str();
        }

        GetCurrentFileOffset(zipfile, &entry);

        uint32_t uncompressedLength = entry.GetUncompressedSize();
        if (uncompressedLength == 0) {
            CloseCurrentFile(zipfile);
            CloseArchiveFile(zipfile);
            fclose(myfile);
            ASSERT_EQ(1, 0) << "Entry file has zero length! Readed bad data!";
            return;
        }
        ASSERT_GT(entry.GetOffset(), 0);
        ASSERT_EQ(uncompressedLength, pfData.size());
        if (level == Z_NO_COMPRESSION) {
            ASSERT_EQ(uncompressedLength, entry.GetCompressedSize());
            ASSERT_FALSE(entry.IsCompressed());
        } else {
            ASSERT_GE(uncompressedLength, entry.GetCompressedSize());
            ASSERT_TRUE(entry.IsCompressed());
        }

        GTEST_COUT << "Filename: " << filename << ", Uncompressed size: " << uncompressedLength
                   << "Compressed size: " << entry.GetCompressedSize() << "Compressed(): " << entry.IsCompressed()
                   << "entry offset: " << entry.GetOffset() << "\n";

        {
            errorMessage = ExtractPandaFile(zipfile, myfile, uncompressedLength, pfData);
            if (!errorMessage.empty()) {
                ASSERT_EQ(1, 0) << errorMessage.c_str();
            }
            GTEST_COUT << "Successfully extracted file " << filename << " from " << archivename << ", size is "
                       << uncompressedLength << "\n";
        }
        CloseArchiveAndCurrentFile(zipfile, myfile);
    }
}

static void UnzipFileCheckInDirectory(const char *archivename, char *filename, const char *data, int n,
                                      int level = Z_BEST_COMPRESSION)
{
    {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
        (void)sprintf_s(filename, MAX_DIR_SIZE, "directory/indirectory.txt");

        // NOLINTNEXTLINE(modernize-avoid-c-arrays)
        char buf[MAX_BUFFER_SIZE];
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
        (void)sprintf_s(buf, sizeof(buf), "%u %s %u", n, data, n);

        // Unzip Check
        ZipArchiveHandle zipfile = nullptr;
        FILE *myfile = fopen(archivename, "rbe");
        EntryFileStat entry = EntryFileStat();

        std::string errorMessage = OpenArchiveAndCurrentFile(zipfile, filename, myfile, &entry);
        if (!errorMessage.empty()) {
            ASSERT_EQ(1, 0) << errorMessage.c_str();
        }

        GetCurrentFileOffset(zipfile, &entry);

        uint32_t uncompressedLength = entry.GetUncompressedSize();
        if (uncompressedLength == 0) {
            CloseCurrentFile(zipfile);
            CloseArchiveFile(zipfile);
            fclose(myfile);
            ASSERT_EQ(1, 0) << "Entry file has zero length! Readed bad data!";
            return;
        }
        ASSERT_GT(entry.GetOffset(), 0);
        ASSERT_EQ(uncompressedLength, strlen(buf) + 1);
        if (level == Z_NO_COMPRESSION) {
            ASSERT_EQ(uncompressedLength, entry.GetCompressedSize());
            ASSERT_FALSE(entry.IsCompressed());
        } else {
            ASSERT_GE(uncompressedLength, entry.GetCompressedSize());
            ASSERT_TRUE(entry.IsCompressed());
        }
        GTEST_COUT << "Filename: " << filename << ", Uncompressed size: " << uncompressedLength
                   << "Compressed size: " << entry.GetCompressedSize() << "Compressed(): " << entry.IsCompressed()
                   << "entry offset: " << entry.GetOffset() << "\n";

        {
            errorMessage = ExtractFile(zipfile, myfile, uncompressedLength, buf);
            if (!errorMessage.empty()) {
                ASSERT_EQ(1, 0) << errorMessage.c_str();
            }

            GTEST_COUT << "Successfully extracted file " << filename << " from " << archivename << ", size is "
                       << uncompressedLength << "\n";
        }

        CloseArchiveAndCurrentFile(zipfile, myfile);
    }
}

TEST(LIBZIPARCHIVE, ZipFile)
{
    /*
     * creating an empty pandafile
     */
    std::vector<uint8_t> pfData {};
    {
        pandasm::Parser p;

        auto source = R"()";

        std::string srcFilename = "src.pa";
        auto res = p.Parse(source, srcFilename);
        ASSERT_EQ(p.ShowError().err, pandasm::Error::ErrorType::ERR_NONE);

        auto pf = pandasm::AsmEmitter::Emit(res.Value());
        ASSERT_NE(pf, nullptr);

        const auto headerPtr = reinterpret_cast<const uint8_t *>(pf->GetHeader());
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        pfData.assign(headerPtr, headerPtr + sizeof(panda_file::File::Header));
    }

    static const char *archivename = "__LIBZIPARCHIVE__ZipFile__.zip";
    const int n = 3;

    GenerateZipfile(FILLER_TEXT, archivename, n, pfData);

    // Quick Check
    ZipArchiveHandle zipfile = nullptr;
    if (OpenArchive(zipfile, archivename) != 0) {
        ASSERT_EQ(1, 0) << "OpenArchive error.";
        return;
    }

    GlobalStat gi = GlobalStat();
    if (GetGlobalFileInfo(zipfile, &gi) != 0) {
        ASSERT_EQ(1, 0) << "GetGlobalFileInfo error.";
        return;
    }
    for (int i = 0; i < static_cast<int>(gi.GetNumberOfEntry()); ++i) {
        EntryFileStat fileStat {};
        if (GetCurrentFileInfo(zipfile, &fileStat) != 0) {
            CloseArchive(zipfile);
            ASSERT_EQ(1, 0) << "GetCurrentFileInfo error. Current index i = " << i;
            return;
        }
        GTEST_COUT << "Index:  " << i << ", Uncompressed size: " << fileStat.GetUncompressedSize()
                   << "Compressed size: " << fileStat.GetCompressedSize() << "Compressed(): " << fileStat.IsCompressed()
                   << "entry offset: " << fileStat.GetOffset() << "\n";
        if ((i + 1) < static_cast<int>(gi.GetNumberOfEntry())) {
            if (GoToNextFile(zipfile) != 0) {
                CloseArchive(zipfile);
                ASSERT_EQ(1, 0) << "GoToNextFile error. Current index i = " << i;
                return;
            }
        }
    }

    CloseArchive(zipfile);
    remove(archivename);
    GTEST_COUT << "Success.\n";
}

TEST(LIBZIPARCHIVE, UnZipFile)
{
    /*
     * creating an empty pandafile
     */
    std::vector<uint8_t> pfData {};
    {
        pandasm::Parser p;

        auto source = R"()";

        std::string srcFilename = "src.pa";
        auto res = p.Parse(source, srcFilename);
        ASSERT_EQ(p.ShowError().err, pandasm::Error::ErrorType::ERR_NONE);

        auto pf = pandasm::AsmEmitter::Emit(res.Value());
        ASSERT_NE(pf, nullptr);

        const auto headerPtr = reinterpret_cast<const uint8_t *>(pf->GetHeader());
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        pfData.assign(headerPtr, headerPtr + sizeof(panda_file::File::Header));
    }

    // The zip filename
    static const char *archivename = "__LIBZIPARCHIVE__UnZipFile__.zip";
    const int n = 3;
    // NOLINTNEXTLINE(modernize-avoid-c-arrays)
    char filename[MAX_DIR_SIZE];

    GenerateZipfile(FILLER_TEXT, archivename, n, pfData);

    UnzipFileCheckDirectory(archivename, filename);

    UnzipFileCheckTxt(archivename, filename, FILLER_TEXT, n);

    UnzipFileCheckInDirectory(archivename, filename, FILLER_TEXT, n);

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    sprintf_s(filename, MAX_DIR_SIZE, "classes.abc");
    UnzipFileCheckPandaFile(archivename, filename, pfData);

    remove(archivename);
    GTEST_COUT << "Success.\n";
}

TEST(LIBZIPARCHIVE, UnZipUncompressedFile)
{
    /*
     * creating an empty pandafile
     */
    std::vector<uint8_t> pfData {};
    {
        pandasm::Parser p;

        auto source = R"()";

        std::string srcFilename = "src.pa";
        auto res = p.Parse(source, srcFilename);
        ASSERT_EQ(p.ShowError().err, pandasm::Error::ErrorType::ERR_NONE);

        auto pf = pandasm::AsmEmitter::Emit(res.Value());
        ASSERT_NE(pf, nullptr);

        const auto headerPtr = reinterpret_cast<const uint8_t *>(pf->GetHeader());
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        pfData.assign(headerPtr, headerPtr + sizeof(panda_file::File::Header));
    }

    // The zip filename
    static const char *archivename = "__LIBZIPARCHIVE__UnZipUncompressedFile__.zip";
    const int n = 3;

    // NOLINTNEXTLINE(modernize-avoid-c-arrays)
    char filename[MAX_DIR_SIZE];

    GenerateZipfile(FILLER_TEXT, archivename, n, pfData, Z_NO_COMPRESSION);

    UnzipFileCheckDirectory(archivename, filename, Z_NO_COMPRESSION);

    UnzipFileCheckTxt(archivename, filename, FILLER_TEXT, n, Z_NO_COMPRESSION);

    UnzipFileCheckInDirectory(archivename, filename, FILLER_TEXT, n, Z_NO_COMPRESSION);

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    (void)sprintf_s(filename, MAX_DIR_SIZE, "classes.abc");
    UnzipFileCheckPandaFile(archivename, filename, pfData, Z_NO_COMPRESSION);

    remove(archivename);
    GTEST_COUT << "Success.\n";
}

TEST(LIBZIPARCHIVE, UnZipUncompressedPandaFile)
{
    /*
     * creating an empty pandafile
     */
    std::vector<uint8_t> pfData {};
    {
        pandasm::Parser p;

        auto source = R"()";

        std::string srcFilename = "src.pa";
        auto res = p.Parse(source, srcFilename);
        ASSERT_EQ(p.ShowError().err, pandasm::Error::ErrorType::ERR_NONE);

        auto pf = pandasm::AsmEmitter::Emit(res.Value());
        ASSERT_NE(pf, nullptr);

        const auto headerPtr = reinterpret_cast<const uint8_t *>(pf->GetHeader());
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        pfData.assign(headerPtr, headerPtr + sizeof(panda_file::File::Header));
    }

    // The zip filename
    static const char *archivename = "__LIBZIPARCHIVE__UnZipUncompressedPandaFile__.zip";
    // NOLINTNEXTLINE(modernize-avoid-c-arrays)
    char filename[MAX_DIR_SIZE];

    // Delete the test archive, so it doesn't keep growing as we run this test
    remove(archivename);

    // Add pandafile into zip for testing
    int ret = CreateOrAddFileIntoZip(archivename, "class.abc", &pfData, APPEND_STATUS_CREATE, Z_NO_COMPRESSION);
    if (ret != 0) {
        ASSERT_EQ(1, 0) << "CreateOrAddFileIntoZip failed!";
        return;
    }
    ret = CreateOrAddFileIntoZip(archivename, "classes.abc", &pfData, APPEND_STATUS_ADDINZIP, Z_NO_COMPRESSION);
    if (ret != 0) {
        ASSERT_EQ(1, 0) << "CreateOrAddFileIntoZip failed!";
        return;
    }

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    sprintf_s(filename, MAX_DIR_SIZE, "class.abc");
    UnzipFileCheckPandaFile(archivename, filename, pfData, Z_NO_COMPRESSION);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    sprintf_s(filename, MAX_DIR_SIZE, "classes.abc");
    UnzipFileCheckPandaFile(archivename, filename, pfData, Z_NO_COMPRESSION);

    remove(archivename);
    GTEST_COUT << "Success.\n";
}

TEST(LIBZIPARCHIVE, IllegalPathTest)
{
    static const char *archivename = "__LIBZIPARCHIVE__ILLEGALPATHTEST__.zip";
    int ret =
        CreateOrAddFileIntoZip(archivename, "illegal_path.abc", nullptr, APPEND_STATUS_ADDINZIP, Z_NO_COMPRESSION);
    ASSERT_EQ(ret, ZIPARCHIVE_ERR);
    ZipArchiveHandle zipfile = nullptr;
    ASSERT_EQ(OpenArchive(zipfile, archivename), ZIPARCHIVE_ERR);
    GlobalStat gi = GlobalStat();
    ASSERT_EQ(GetGlobalFileInfo(zipfile, &gi), ZIPARCHIVE_ERR);
    ASSERT_EQ(GoToNextFile(zipfile), ZIPARCHIVE_ERR);
    ASSERT_EQ(LocateFile(zipfile, "illegal_path.abc"), ZIPARCHIVE_ERR);
    EntryFileStat entry = EntryFileStat();
    ASSERT_EQ(GetCurrentFileInfo(zipfile, &entry), ZIPARCHIVE_ERR);
    ASSERT_EQ(CloseArchive(zipfile), ZIPARCHIVE_ERR);

    ASSERT_EQ(OpenArchiveFile(zipfile, nullptr), ZIPARCHIVE_ERR);
    ASSERT_EQ(OpenCurrentFile(zipfile), ZIPARCHIVE_ERR);
    ASSERT_EQ(CloseCurrentFile(zipfile), ZIPARCHIVE_ERR);
    ASSERT_EQ(CloseArchiveFile(zipfile), ZIPARCHIVE_ERR);
}

/*
 * Feature: zip64 support
 * Function: byte-assembly helpers
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Craft stored (uncompressed) archives with full control over zip64 structures
 */
struct Zip64EntrySpec {
    std::string name;
    std::vector<uint8_t> data;
    bool zip64Sizes = false;            // sentinel sizes + zip64 extra field (header id 0x0001) in CD/LFH
    uint64_t declaredUncompressed = 0;  // 64-bit slot value when zip64Sizes (must match data for coherent reads)
    uint64_t declaredCompressed = 0;
    bool unknownExtra = false;         // append a non-zip64 extra field (header id 0x5455)
    bool truncatedZip64Extra = false;  // declare a 16-byte zip64 record but provide only 4 data bytes
};

struct Zip64Layout {
    size_t cdPos = 0;
    size_t eocd64Pos = 0;
    size_t locatorPos = 0;
    size_t eocdPos = 0;
    bool hasZip64 = false;
};

// Zip format constants used by the byte-assembly helpers of the zip64 tests.
constexpr uint32_t ZIP64_TEST_LFH_SIGNATURE = 0x04034b50;
constexpr uint32_t ZIP64_TEST_CDH_SIGNATURE = 0x02014b50;
constexpr uint32_t ZIP64_TEST_EOCD_SIGNATURE = 0x06054b50;
constexpr uint32_t ZIP64_TEST_EOCD64_SIGNATURE = 0x06064b50;
constexpr uint32_t ZIP64_TEST_LOCATOR_SIGNATURE = 0x07064b50;
constexpr uint32_t ZIP64_TEST_BYTE_MASK = 0xFFU;
constexpr uint32_t ZIP64_TEST_BITS_PER_BYTE = 8U;
constexpr uint16_t ZIP64_TEST_VERSION_STORED = 20U;    // version needed of a plain stored entry
constexpr uint16_t ZIP64_TEST_VERSION_ZIP64 = 45U;     // version needed with zip64 extra fields
constexpr uint64_t ZIP64_TEST_EOCD64_TAIL_SIZE = 44U;  // EOCD64 fixed part after the size field
constexpr uint16_t ZIP64_TEST_EXTRA_HEADER_ID = 0x0001U;
constexpr uint16_t ZIP64_TEST_EXTRA_DATA_SIZE = 16U;              // two 8-byte slots of the zip64 record
constexpr size_t ZIP64_TEST_EXTRA_HEADER_SIZE = 4U;               // extra field header id + data size
constexpr uint16_t ZIP64_TEST_UNKNOWN_EXTRA_HEADER_ID = 0x5455U;  // extended timestamp
constexpr uint16_t ZIP64_TEST_UNKNOWN_EXTRA_DATA_SIZE = 8U;
constexpr uint32_t ZIP64_TEST_UNKNOWN_EXTRA_PAYLOAD = 0x67452301U;
constexpr uint32_t ZIP64_TEST_TRUNCATED_EXTRA_PAYLOAD = 0x11223344U;
constexpr uint32_t ZIP64_TEST_TRUNCATED_EXTRA_DATA_SIZE = 4U;
constexpr uint32_t ZIP64_TEST_BROKEN_SIGNATURE = 0xDEADBEEFU;
// First value beyond the 32-bit range, used to prove the 64-bit chain.
constexpr uint64_t ZIP64_TEST_BEYOND_UINT32_SIZE = 0x100000100ULL;
constexpr uint32_t ZIP64_TEST_SENTINEL32 = 0xFFFFFFFF;
constexpr uint16_t ZIP64_TEST_SENTINEL16 = 0xFFFF;
// Entry-count above the 16-bit EOCD limit, used by the large-directory test.
constexpr uint32_t ZIP64_TEST_ENTRY_COUNT_OVERFLOW = 0x10000U;
// Local file header fixed part size, used for data-offset math in the sparse test.
constexpr size_t ZIP64_TEST_LFH_FIXED_SIZE = 30U;
// Sparse-test base: local header of the abc entry sits beyond 4GB; the data offset
// (base + fixed header + entry name) is 4-aligned and beyond the 32-bit range.
constexpr uint64_t ZIP64_TEST_SPARSE_BASE = 0x100000003ULL;

static void AppendLe16(std::vector<uint8_t> &out, uint16_t value)
{
    // Keep the promoted operand unsigned for the bitwise operations below.
    const auto bits = static_cast<unsigned int>(value);
    out.push_back(static_cast<uint8_t>(bits & ZIP64_TEST_BYTE_MASK));
    out.push_back(static_cast<uint8_t>((bits >> ZIP64_TEST_BITS_PER_BYTE) & ZIP64_TEST_BYTE_MASK));
}

static void AppendLe32(std::vector<uint8_t> &out, uint32_t value)
{
    for (uint32_t i = 0; i < 4U; i++) {
        out.push_back(static_cast<uint8_t>((value >> (i * ZIP64_TEST_BITS_PER_BYTE)) & ZIP64_TEST_BYTE_MASK));
    }
}

static void AppendLe64(std::vector<uint8_t> &out, uint64_t value)
{
    for (uint32_t i = 0; i < 8U; i++) {
        out.push_back(static_cast<uint8_t>((value >> (i * ZIP64_TEST_BITS_PER_BYTE)) & ZIP64_TEST_BYTE_MASK));
    }
}

static void AppendExtraField(std::vector<uint8_t> &out, const Zip64EntrySpec &spec, uint64_t uncompressedSize,
                             uint64_t compressedSize)
{
    if (spec.truncatedZip64Extra) {
        // header id 0x0001 + declared data size 16, but only 4 bytes provided
        AppendLe16(out, ZIP64_TEST_EXTRA_HEADER_ID);
        AppendLe16(out, ZIP64_TEST_EXTRA_DATA_SIZE);
        AppendLe32(out, ZIP64_TEST_TRUNCATED_EXTRA_PAYLOAD);
        return;
    }
    if (spec.zip64Sizes) {
        AppendLe16(out, ZIP64_TEST_EXTRA_HEADER_ID);
        AppendLe16(out, ZIP64_TEST_EXTRA_DATA_SIZE);
        AppendLe64(out, uncompressedSize);
        AppendLe64(out, compressedSize);
    }
    if (spec.unknownExtra) {
        AppendLe16(out, ZIP64_TEST_UNKNOWN_EXTRA_HEADER_ID);
        AppendLe16(out, ZIP64_TEST_UNKNOWN_EXTRA_DATA_SIZE);
        AppendLe32(out, 0U);
        AppendLe32(out, ZIP64_TEST_UNKNOWN_EXTRA_PAYLOAD);
    }
}

static size_t ExtraFieldSize(const Zip64EntrySpec &spec)
{
    size_t size = 0;
    if (spec.truncatedZip64Extra) {
        return size + ZIP64_TEST_EXTRA_HEADER_SIZE + ZIP64_TEST_TRUNCATED_EXTRA_DATA_SIZE;
    }
    if (spec.zip64Sizes) {
        size += ZIP64_TEST_EXTRA_HEADER_SIZE + ZIP64_TEST_EXTRA_DATA_SIZE;
    }
    if (spec.unknownExtra) {
        size += ZIP64_TEST_EXTRA_HEADER_SIZE + ZIP64_TEST_UNKNOWN_EXTRA_DATA_SIZE;
    }
    return size;
}

// Appends the local file header (with the entry name, extra field and data) of one stored entry.
static void AppendLocalFileHeader(std::vector<uint8_t> &buf, const Zip64EntrySpec &spec)
{
    const auto crc =
        static_cast<uint32_t>(crc32(crc32(0U, Z_NULL, 0), spec.data.data(), static_cast<uInt>(spec.data.size())));
    const uint32_t sizeField = spec.zip64Sizes ? ZIP64_TEST_SENTINEL32 : static_cast<uint32_t>(spec.data.size());
    AppendLe32(buf, ZIP64_TEST_LFH_SIGNATURE);
    AppendLe16(buf, spec.zip64Sizes ? ZIP64_TEST_VERSION_ZIP64 : ZIP64_TEST_VERSION_STORED);  // version needed
    AppendLe16(buf, 0U);  // flags: no data descriptor
    AppendLe16(buf, 0U);  // method: store
    AppendLe16(buf, 0U);  // time
    AppendLe16(buf, 0U);  // date
    AppendLe32(buf, crc);
    AppendLe32(buf, sizeField);
    AppendLe32(buf, sizeField);
    AppendLe16(buf, static_cast<uint16_t>(spec.name.size()));
    AppendLe16(buf, static_cast<uint16_t>(ExtraFieldSize(spec)));
    buf.insert(buf.end(), spec.name.begin(), spec.name.end());
    AppendExtraField(buf, spec, spec.declaredUncompressed, spec.declaredCompressed);
    buf.insert(buf.end(), spec.data.begin(), spec.data.end());
}

// Appends the central directory record (with the entry name and extra field) of one stored entry.
static void AppendCentralDirEntry(std::vector<uint8_t> &buf, const Zip64EntrySpec &spec, uint64_t localOffset)
{
    const auto crc =
        static_cast<uint32_t>(crc32(crc32(0U, Z_NULL, 0), spec.data.data(), static_cast<uInt>(spec.data.size())));
    const uint32_t sizeField = spec.zip64Sizes ? ZIP64_TEST_SENTINEL32 : static_cast<uint32_t>(spec.data.size());
    AppendLe32(buf, ZIP64_TEST_CDH_SIGNATURE);
    AppendLe16(buf, ZIP64_TEST_VERSION_ZIP64);  // version made by
    AppendLe16(buf, spec.zip64Sizes ? ZIP64_TEST_VERSION_ZIP64 : ZIP64_TEST_VERSION_STORED);
    AppendLe16(buf, 0U);  // flags
    AppendLe16(buf, 0U);  // method
    AppendLe16(buf, 0U);  // time
    AppendLe16(buf, 0U);  // date
    AppendLe32(buf, crc);
    AppendLe32(buf, sizeField);
    AppendLe32(buf, sizeField);
    AppendLe16(buf, static_cast<uint16_t>(spec.name.size()));
    AppendLe16(buf, static_cast<uint16_t>(ExtraFieldSize(spec)));
    AppendLe16(buf, 0U);  // comment size
    AppendLe16(buf, 0U);  // disk number start
    AppendLe16(buf, 0U);  // internal attributes
    AppendLe32(buf, 0U);  // external attributes
    AppendLe32(buf, static_cast<uint32_t>(localOffset));
    buf.insert(buf.end(), spec.name.begin(), spec.name.end());
    AppendExtraField(buf, spec, spec.declaredUncompressed, spec.declaredCompressed);
}

// Appends the ZIP64 EOCD record and the locator pointing to it.
static void AppendZip64Eocd(std::vector<uint8_t> &buf, uint64_t entriesCount, uint64_t cdPos, uint64_t cdSize,
                            Zip64Layout &layout)
{
    layout.eocd64Pos = buf.size();
    AppendLe32(buf, ZIP64_TEST_EOCD64_SIGNATURE);
    AppendLe64(buf, ZIP64_TEST_EOCD64_TAIL_SIZE);
    AppendLe16(buf, ZIP64_TEST_VERSION_ZIP64);  // version made by
    AppendLe16(buf, ZIP64_TEST_VERSION_ZIP64);  // version needed
    AppendLe32(buf, 0U);                        // number of this disk
    AppendLe32(buf, 0U);                        // disk with start of central directory
    AppendLe64(buf, entriesCount);
    AppendLe64(buf, entriesCount);
    AppendLe64(buf, cdSize);
    AppendLe64(buf, cdPos);
    layout.locatorPos = buf.size();
    AppendLe32(buf, ZIP64_TEST_LOCATOR_SIGNATURE);
    AppendLe32(buf, 0U);  // disk with the zip64 eocd
    AppendLe64(buf, layout.eocd64Pos);
    AppendLe32(buf, 1U);  // total disks
}

// Appends the zip32 EOCD; entry counts use sentinels when above 0xFFFF and the CD fields use
// sentinels when @a useZip64Eocd is set.
static void AppendEocd(std::vector<uint8_t> &buf, uint64_t entriesCount, bool useZip64Eocd, uint64_t cdPos,
                       uint64_t cdSize)
{
    const bool countSentinel = entriesCount > ZIP64_TEST_SENTINEL16;
    AppendLe32(buf, ZIP64_TEST_EOCD_SIGNATURE);
    AppendLe16(buf, 0U);  // number of this disk
    AppendLe16(buf, 0U);  // disk with start of central directory
    AppendLe16(buf, countSentinel ? ZIP64_TEST_SENTINEL16 : static_cast<uint16_t>(entriesCount));
    AppendLe16(buf, countSentinel ? ZIP64_TEST_SENTINEL16 : static_cast<uint16_t>(entriesCount));
    AppendLe32(buf, useZip64Eocd ? ZIP64_TEST_SENTINEL32 : static_cast<uint32_t>(cdSize));
    AppendLe32(buf, useZip64Eocd ? ZIP64_TEST_SENTINEL32 : static_cast<uint32_t>(cdPos));
    AppendLe16(buf, 0U);  // comment length
}

// Build a stored (method 0) zip archive. When useZip64Eocd is true, the EOCD CD offset/size fields hold
// sentinel values and a ZIP64 EOCD record + locator are appended; entry counts use sentinels when above
// 0xFFFF. Every entry keeps a real 32-bit local header offset (zip64 extra field slots for offsets are
// not needed).
static void BuildStoredZip(const char *path, const std::vector<Zip64EntrySpec> &specs, bool useZip64Eocd,
                           Zip64Layout &layout)
{
    std::vector<uint8_t> buf;
    std::vector<uint64_t> localOffsets;
    localOffsets.reserve(specs.size());
    for (const auto &spec : specs) {
        localOffsets.push_back(buf.size());
        AppendLocalFileHeader(buf, spec);
    }

    layout.cdPos = buf.size();
    for (size_t i = 0; i < specs.size(); i++) {
        AppendCentralDirEntry(buf, specs[i], localOffsets[i]);
    }
    const uint64_t cdSize = buf.size() - layout.cdPos;

    layout.hasZip64 = useZip64Eocd || specs.size() > ZIP64_TEST_SENTINEL16;
    if (layout.hasZip64) {
        AppendZip64Eocd(buf, specs.size(), layout.cdPos, cdSize, layout);
    }

    layout.eocdPos = buf.size();
    AppendEocd(buf, specs.size(), useZip64Eocd, layout.cdPos, cdSize);

    FILE *fp = fopen(path, "wbe");
    ASSERT_NE(fp, nullptr);
    if (fp != nullptr) {
        ASSERT_EQ(fwrite(buf.data(), 1, buf.size(), fp), buf.size());
        (void)fclose(fp);
    }
}

static void PatchFileBytes(const char *path, size_t offset, const std::vector<uint8_t> &patch)
{
    FILE *fp = fopen(path, "rbe");
    ASSERT_NE(fp, nullptr);
    (void)fseek(fp, 0, SEEK_END);
    const auto fileSize = static_cast<int64_t>(ftell(fp));
    (void)fseek(fp, 0, SEEK_SET);
    std::vector<uint8_t> buffer(static_cast<size_t>(fileSize));
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    ASSERT_EQ(fread(buffer.data(), 1, static_cast<size_t>(fileSize), fp), static_cast<size_t>(fileSize));
    (void)fclose(fp);

    ASSERT_LE(offset + patch.size(), buffer.size());
    std::copy(patch.begin(), patch.end(), buffer.begin() + static_cast<std::ptrdiff_t>(offset));

    fp = fopen(path, "wbe");
    ASSERT_NE(fp, nullptr);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    ASSERT_EQ(fwrite(buffer.data(), 1, static_cast<size_t>(fileSize), fp), static_cast<size_t>(fileSize));
    (void)fclose(fp);
}

/*
 * Feature: zip64 support
 * Function: zip_archive entry metadata (minizip wrapper)
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Sentinel entry sizes are resolved from the zip64 extra field; the 64-bit values
 * must survive GetCurrentFileInfo without 32-bit truncation
 */
TEST(LIBZIPARCHIVE, Zip64EntryInfo)
{
    Zip64EntrySpec spec;
    spec.name = "classes.abc";
    spec.data = {'a', 'b', 'c', 'd'};
    spec.zip64Sizes = true;
    spec.declaredUncompressed = ZIP64_TEST_BEYOND_UINT32_SIZE;
    spec.declaredCompressed = ZIP64_TEST_BEYOND_UINT32_SIZE;

    const char *archivename = "__LIBZIPARCHIVE__Zip64EntryInfo__.zip";
    Zip64Layout layout;
    BuildStoredZip(archivename, {spec}, false, layout);

    ZipArchiveHandle zipfile = nullptr;
    ASSERT_EQ(OpenArchive(zipfile, archivename), ZIPARCHIVE_OK);
    ASSERT_EQ(LocateFile(zipfile, "classes.abc"), ZIPARCHIVE_OK);

    EntryFileStat fileStat = EntryFileStat();
    ASSERT_EQ(GetCurrentFileInfo(zipfile, &fileStat), ZIPARCHIVE_OK);
    EXPECT_EQ(fileStat.GetUncompressedSize(), ZIP64_TEST_BEYOND_UINT32_SIZE);
    EXPECT_EQ(fileStat.GetCompressedSize(), ZIP64_TEST_BEYOND_UINT32_SIZE);

    ASSERT_EQ(CloseArchive(zipfile), ZIPARCHIVE_OK);
    (void)remove(archivename);
}

/*
 * Feature: zip64 support
 * Function: zip_archive EOCD64 handling (minizip wrapper)
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: An archive with sentinel EOCD fields plus a zip64 locator and EOCD record opens
 * and enumerates entries like a plain zip32 archive
 */
TEST(LIBZIPARCHIVE, Zip64Eocd)
{
    const std::vector<uint8_t> payload = {'z', 'i', 'p', '6', '4'};
    std::vector<Zip64EntrySpec> specs;
    Zip64EntrySpec first;
    first.name = "first.txt";
    first.data = payload;
    specs.push_back(first);
    Zip64EntrySpec second;
    second.name = "classes.abc";
    second.data = payload;
    specs.push_back(second);

    const char *archivename = "__LIBZIPARCHIVE__Zip64Eocd__.zip";
    Zip64Layout layout;
    BuildStoredZip(archivename, specs, true, layout);

    ZipArchiveHandle zipfile = nullptr;
    ASSERT_EQ(OpenArchive(zipfile, archivename), ZIPARCHIVE_OK);

    GlobalStat gi = GlobalStat();
    ASSERT_EQ(GetGlobalFileInfo(zipfile, &gi), ZIPARCHIVE_OK);
    ASSERT_EQ(gi.GetNumberOfEntry(), 2U);

    ASSERT_EQ(LocateFile(zipfile, "classes.abc"), ZIPARCHIVE_OK);
    EntryFileStat fileStat = EntryFileStat();
    ASSERT_EQ(GetCurrentFileInfo(zipfile, &fileStat), ZIPARCHIVE_OK);
    EXPECT_EQ(fileStat.GetUncompressedSize(), payload.size());
    EXPECT_EQ(fileStat.GetCompressedSize(), payload.size());

    ASSERT_EQ(CloseArchive(zipfile), ZIPARCHIVE_OK);
    (void)remove(archivename);
}

/*
 * Feature: zip64 support
 * Function: zip_archive malformed zip64 rejection (minizip wrapper)
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: A sentinel EOCD whose zip64 locator signature is corrupted must fail OpenArchive
 */
TEST(LIBZIPARCHIVE, Zip64RejectsBrokenLocator)
{
    std::vector<Zip64EntrySpec> specs;
    Zip64EntrySpec spec;
    spec.name = "classes.abc";
    spec.data = {'d', 'a', 't', 'a'};
    specs.push_back(spec);

    const char *archivename = "__LIBZIPARCHIVE__Zip64RejectsBrokenLocator__.zip";
    Zip64Layout layout;
    BuildStoredZip(archivename, specs, true, layout);

    std::vector<uint8_t> badSignature;
    AppendLe32(badSignature, ZIP64_TEST_BROKEN_SIGNATURE);
    PatchFileBytes(archivename, layout.locatorPos, badSignature);

    ZipArchiveHandle zipfile = nullptr;
    ASSERT_EQ(OpenArchive(zipfile, archivename), ZIPARCHIVE_ERR);
    (void)remove(archivename);
}

// Assembles a minimal abc file and reads its bytes back.
static std::vector<uint8_t> MakeAbcBytes()
{
    const std::string abcPath = "__LIBZIPARCHIVE__MakeAbc__.abc";
    pandasm::Parser parser;
    auto res = parser.Parse("", "src.pa");
    if (parser.ShowError().err != pandasm::Error::ErrorType::ERR_NONE) {
        return {};
    }
    if (!pandasm::AsmEmitter::Emit(abcPath, res.Value())) {
        return {};
    }
    std::ifstream in(abcPath, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    (void)remove(abcPath.c_str());
    return bytes;
}

// Appends the local file header of the filler entry kept at offset zero, so the file starts with
// the zip magic and stays openable as a plain archive reader would expect.
static void AppendFillerLocalHeader(std::vector<uint8_t> &out, const std::string &name)
{
    AppendLe32(out, ZIP64_TEST_LFH_SIGNATURE);
    AppendLe16(out, ZIP64_TEST_VERSION_STORED);
    AppendLe16(out, 0U);  // flags
    AppendLe16(out, 0U);  // method: store
    AppendLe16(out, 0U);  // time
    AppendLe16(out, 0U);  // date
    AppendLe32(out, static_cast<uint32_t>(crc32(0U, Z_NULL, 0)));
    AppendLe32(out, 1U);  // compressed size
    AppendLe32(out, 1U);  // uncompressed size
    AppendLe16(out, static_cast<uint16_t>(name.size()));
    AppendLe16(out, 0U);  // extra size
    out.insert(out.end(), name.begin(), name.end());
    out.push_back('x');
}

// Appends the local file header of the abc entry stored at a sparse base offset (real sizes, no
// extra field, so the data offset stays 4-aligned).
static void AppendAbcLocalHeader(std::vector<uint8_t> &out, const std::string &name, const std::vector<uint8_t> &abc)
{
    const auto crc = static_cast<uint32_t>(crc32(crc32(0U, Z_NULL, 0), abc.data(), static_cast<uInt>(abc.size())));
    const auto sizeField = static_cast<uint32_t>(abc.size());
    AppendLe32(out, ZIP64_TEST_LFH_SIGNATURE);
    AppendLe16(out, ZIP64_TEST_VERSION_ZIP64);
    AppendLe16(out, 0U);  // flags
    AppendLe16(out, 0U);  // method: store
    AppendLe16(out, 0U);  // time
    AppendLe16(out, 0U);  // date
    AppendLe32(out, crc);
    AppendLe32(out, sizeField);
    AppendLe32(out, sizeField);
    AppendLe16(out, static_cast<uint16_t>(name.size()));
    AppendLe16(out, 0U);  // extra size
    out.insert(out.end(), name.begin(), name.end());
}

// Appends the central directory of the sparse archive: the filler entry at offset zero and the abc
// entry whose local header offset holds the sentinel and resolves from the zip64 extra field.
static void AppendSparseCentralDirectory(std::vector<uint8_t> &out, const std::string &fillerName,
                                         const std::string &abcName, const std::vector<uint8_t> &abc,
                                         uint64_t baseOffset)
{
    const auto fillerCrc = static_cast<uint32_t>(crc32(0U, Z_NULL, 0));
    AppendLe32(out, ZIP64_TEST_CDH_SIGNATURE);
    AppendLe16(out, ZIP64_TEST_VERSION_ZIP64);  // version made by
    AppendLe16(out, ZIP64_TEST_VERSION_STORED);
    AppendLe16(out, 0U);  // flags
    AppendLe16(out, 0U);  // method
    AppendLe16(out, 0U);  // time
    AppendLe16(out, 0U);  // date
    AppendLe32(out, fillerCrc);
    AppendLe32(out, 1U);
    AppendLe32(out, 1U);
    AppendLe16(out, static_cast<uint16_t>(fillerName.size()));
    AppendLe16(out, 0U);  // extra size
    AppendLe16(out, 0U);  // comment size
    AppendLe16(out, 0U);  // disk number start
    AppendLe16(out, 0U);  // internal attributes
    AppendLe32(out, 0U);  // external attributes
    AppendLe32(out, 0U);  // local header offset: the filler sits at zero
    out.insert(out.end(), fillerName.begin(), fillerName.end());

    const auto abcCrc = static_cast<uint32_t>(crc32(crc32(0U, Z_NULL, 0), abc.data(), static_cast<uInt>(abc.size())));
    const auto sizeField = static_cast<uint32_t>(abc.size());
    AppendLe32(out, ZIP64_TEST_CDH_SIGNATURE);
    AppendLe16(out, ZIP64_TEST_VERSION_ZIP64);  // version made by
    AppendLe16(out, ZIP64_TEST_VERSION_ZIP64);
    AppendLe16(out, 0U);  // flags
    AppendLe16(out, 0U);  // method
    AppendLe16(out, 0U);  // time
    AppendLe16(out, 0U);  // date
    AppendLe32(out, abcCrc);
    AppendLe32(out, sizeField);
    AppendLe32(out, sizeField);
    AppendLe16(out, static_cast<uint16_t>(abcName.size()));
    AppendLe16(out, ZIP64_TEST_EXTRA_HEADER_SIZE + 8U);  // extra size: header id + one offset slot
    AppendLe16(out, 0U);                                 // comment size
    AppendLe16(out, 0U);                                 // disk number start
    AppendLe16(out, 0U);                                 // internal attributes
    AppendLe32(out, 0U);                                 // external attributes
    AppendLe32(out, ZIP64_TEST_SENTINEL32);              // local header offset sentinel
    out.insert(out.end(), abcName.begin(), abcName.end());
    AppendLe16(out, ZIP64_TEST_EXTRA_HEADER_ID);
    AppendLe16(out, 8U);
    AppendLe64(out, baseOffset);
}

// Writes the sparse package: the filler at offset zero, the abc entry at the sparse base and the
// central-directory tail at its absolute offset (the 4GB hole in between stays unwritten).
// Writes the sparse package: the filler at offset zero, the abc entry (local header plus data,
// built as one contiguous buffer) at the sparse base, and the central-directory tail right after
// it; the hole in between stays unwritten.
static void WriteSparseZip64File(const std::string &path, const std::vector<uint8_t> &filler,
                                 const std::vector<uint8_t> &entry, const std::vector<uint8_t> &tail,
                                 uint64_t baseOffset)
{
    FILE *file = fopen(path.c_str(), "wbe");
    ASSERT_NE(file, nullptr);
    ASSERT_EQ(fwrite(filler.data(), 1, filler.size(), file), filler.size());
    ASSERT_EQ(fseeko(file, static_cast<off_t>(baseOffset), SEEK_SET), 0);
    ASSERT_EQ(fwrite(entry.data(), 1, entry.size(), file), entry.size());
    const uint64_t cdOffset = baseOffset + entry.size();
    ASSERT_EQ(fseeko(file, static_cast<off_t>(cdOffset), SEEK_SET), 0);
    ASSERT_EQ(fwrite(tail.data(), 1, tail.size(), file), tail.size());
    (void)fclose(file);
}

/*
 * Feature: zip64 support
 * Function: zip_archive mmap direct-read loading (minizip wrapper + libarkfile)
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: A sparse package with the abc entry data at a >=4GB offset must load through
 * OpenPandaFileOrZip without 32-bit truncation of the mmap offset
 */
TEST(LIBZIPARCHIVE, Zip64SparseMmapOffset)
{
    // The package offsets beyond the 32-bit range only make sense on a 64-bit platform; on a
    // 32-bit one the minizip file callbacks cannot even address the file (the requirement
    // targets 64-bit PC devices).
    if ((RUNTIME_ARCH == Arch::AARCH32) || (RUNTIME_ARCH == Arch::X86)) {
        GTEST_SKIP() << ">=4GB sparse package offsets need a 64-bit platform";
    }
    const auto abc = MakeAbcBytes();
    ASSERT_FALSE(abc.empty());

    const std::string path = "__LIBZIPARCHIVE__Zip64Sparse__.zip";
    const std::string entryName = "classes.abc";
    const std::string fillerName = "filler.txt";
    const uint64_t dataOffset = ZIP64_TEST_SPARSE_BASE + ZIP64_TEST_LFH_FIXED_SIZE + entryName.size();

    std::vector<uint8_t> tail;
    Zip64Layout layout;
    AppendSparseCentralDirectory(tail, fillerName, entryName, abc, ZIP64_TEST_SPARSE_BASE);
    const uint64_t cdOffset = dataOffset + abc.size();
    const uint64_t cdSize = tail.size();
    AppendZip64Eocd(tail, 2U, cdOffset, cdSize, layout);
    AppendEocd(tail, 2U, true, cdOffset, cdSize);
    // The positions recorded by the helpers are relative to the tail buffer; the sparse layout
    // prefixes it with a 4GB hole, so patch the absolute EOCD64 position into the locator.
    const uint64_t absoluteEocd64 = cdOffset + layout.eocd64Pos;
    const size_t locatorOffsetField = layout.locatorPos + 8U;
    for (uint32_t i = 0; i < 8U; i++) {
        tail[locatorOffsetField + i] = static_cast<uint8_t>((absoluteEocd64 >> (i * 8U)) & ZIP64_TEST_BYTE_MASK);
    }

    std::vector<uint8_t> filler;
    AppendFillerLocalHeader(filler, fillerName);
    std::vector<uint8_t> entry;
    AppendAbcLocalHeader(entry, entryName, abc);
    entry.insert(entry.end(), abc.begin(), abc.end());

    WriteSparseZip64File(path, filler, entry, tail, ZIP64_TEST_SPARSE_BASE);

    // 1) metadata: the data offset beyond the 32-bit range survives without truncation
    ZipArchiveHandle zipfile = nullptr;
    ASSERT_EQ(OpenArchive(zipfile, path.c_str()), ZIPARCHIVE_OK);
    ASSERT_EQ(LocateFile(zipfile, entryName.c_str()), ZIPARCHIVE_OK);
    EntryFileStat fileStat = EntryFileStat();
    ASSERT_EQ(GetCurrentFileInfo(zipfile, &fileStat), ZIPARCHIVE_OK);
    ASSERT_EQ(fileStat.GetUncompressedSize(), abc.size());
    ASSERT_EQ(OpenCurrentFile(zipfile), ZIPARCHIVE_OK);
    GetCurrentFileOffset(zipfile, &fileStat);
    EXPECT_GE(fileStat.GetOffset(), static_cast<uint64_t>(ZIP64_TEST_SENTINEL32) + 1U);
    EXPECT_EQ(fileStat.GetOffset(), dataOffset);
    ASSERT_EQ(CloseCurrentFile(zipfile), ZIPARCHIVE_OK);
    ASSERT_EQ(CloseArchive(zipfile), ZIPARCHIVE_OK);

    // 2) end to end: OpenPandaFileOrZip mmap-loads the abc entry at the >=4GB offset
    const std::string location = path + "!/" + entryName;
    auto pf = ark::panda_file::OpenPandaFileOrZip(location);
    ASSERT_NE(pf, nullptr);
    const auto *header = reinterpret_cast<const uint8_t *>(pf->GetHeader());
    EXPECT_EQ(memcmp(header, abc.data(), sizeof(panda_file::File::Header)), 0);

    (void)remove(path.c_str());
}

/*
 * Feature: zip64 support
 * Function: zip_archive global info (minizip wrapper)
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: An archive with more entries than the 16-bit EOCD limit opens and locates the
 * target entry; the entry count resolves from the EOCD64 record
 */
TEST(LIBZIPARCHIVE, Zip64EntryCountAboveUint16)
{
    const auto abc = MakeAbcBytes();
    ASSERT_FALSE(abc.empty());

    std::vector<Zip64EntrySpec> specs;
    specs.reserve(ZIP64_TEST_ENTRY_COUNT_OVERFLOW + 1U);
    for (uint32_t i = 0; i < ZIP64_TEST_ENTRY_COUNT_OVERFLOW; i++) {
        Zip64EntrySpec spec;
        spec.name = "filler/" + std::to_string(i) + ".txt";
        spec.data = {'f'};
        specs.push_back(spec);
    }
    Zip64EntrySpec abcSpec;
    abcSpec.name = "classes.abc";
    abcSpec.data = abc;
    specs.push_back(abcSpec);

    const std::string path = "__LIBZIPARCHIVE__Zip64EntryCount__.zip";
    Zip64Layout layout;
    BuildStoredZip(path.c_str(), specs, false, layout);
    ASSERT_TRUE(layout.hasZip64);

    ZipArchiveHandle zipfile = nullptr;
    ASSERT_EQ(OpenArchive(zipfile, path.c_str()), ZIPARCHIVE_OK);
    GlobalStat globalStat = GlobalStat();
    ASSERT_EQ(GetGlobalFileInfo(zipfile, &globalStat), ZIPARCHIVE_OK);
    EXPECT_EQ(globalStat.GetNumberOfEntry(), ZIP64_TEST_ENTRY_COUNT_OVERFLOW + 1U);
    ASSERT_EQ(LocateFile(zipfile, "classes.abc"), ZIPARCHIVE_OK);
    EntryFileStat fileStat = EntryFileStat();
    ASSERT_EQ(GetCurrentFileInfo(zipfile, &fileStat), ZIPARCHIVE_OK);
    EXPECT_EQ(fileStat.GetUncompressedSize(), abc.size());
    ASSERT_EQ(CloseArchive(zipfile), ZIPARCHIVE_OK);

    (void)remove(path.c_str());
}

}  // namespace ark::test
