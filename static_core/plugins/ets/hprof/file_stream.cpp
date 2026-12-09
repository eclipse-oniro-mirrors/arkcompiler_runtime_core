/**
 * Copyright (c) 2025-2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <unistd.h>

#include <filesystem>

#include "libarkbase/utils/logger.h"
#include "plugins/ets/hprof/file_stream.h"

namespace ark::ets::hprof {
FileStream::FileStream(const std::string &fileName)
{
    Initialize(fileName);
}

FileStream::~FileStream()
{
    EndOfStream();
}

void FileStream::EndOfStream()
{
    if (fileStream_.is_open()) {
        fileStream_.close();
    }
}

bool FileStream::Good()
{
    return fileStream_.good();
}

void FileStream::Initialize(const std::string &fileName)
{
    // check file name
    std::pair<bool, std::string> realPath = FilePathValid(fileName);
    if (!realPath.first) {
        LOG(ERROR, DFX) << "FileStream: check file path failed";
        return;
    }

    fileStream_.open(realPath.second.c_str(), std::ios::out);
    if (fileStream_.fail()) {
        LOG(ERROR, DFX) << "FileStream: open file failed";
    }
}

std::pair<bool, std::string> FileStream::FilePathValid(const std::string &fileName)
{
    if (fileName.empty() || fileName.size() >= PATH_MAX) {
        return std::make_pair(false, "");
    }
    std::error_code error;
    auto resolvedPath = std::filesystem::canonical(fileName, error);
    if (!error) {
        return std::make_pair(true, resolvedPath.string());
    }
    if (error == std::errc::no_such_file_or_directory) {
        return std::make_pair(true, fileName);
    }
    return std::make_pair(false, "");
}

bool FileStream::WriteChunk(char *data, int32_t size)
{
    if (fileStream_.fail()) {
        return false;
    }
    fileStream_.write(data, size);
    return true;
}

FileDescriptorStream::~FileDescriptorStream()
{
    EndOfStream();
}

void FileDescriptorStream::EndOfStream()
{
    if (Good()) {
        close(fd_);
        fd_ = -1;
    }
}

bool FileDescriptorStream::Good()
{
    return fd_ >= 0;
}

bool FileDescriptorStream::WriteChunk(char *data, int32_t size)
{
    if (fd_ < 0) {
        return false;
    }

    ssize_t ret = write(fd_, data, size);
    if (ret < 0) {
        LOG(ERROR, DFX) << "Write FD print failed, ret" << ret;
        return false;
    }
    if (ret != size) {
        LOG(ERROR, DFX) << "Write FD incomplete, wrote " << ret << " bytes out of " << size;
        return false;
    }

    ret = fsync(fd_);
    if (ret < 0) {
        LOG(ERROR, DFX) << "Write FD file failed, ret" << ret;
        return false;
    }
    return true;
}

bool FileDescriptorStream::WriteBinBlock(char *data, int32_t size)
{
    if (fd_ < 0) {
        return false;
    }

    ssize_t totalWritten = 0;
    while (totalWritten < size) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        ssize_t written = write(fd_, data + totalWritten, size - totalWritten);
        if (written == -1) {
            LOG(ERROR, DFX) << "Failed to write to file descriptor: " << strerror(errno);
            return false;
        }
        totalWritten += written;
    }
    return true;
}
}  // namespace ark::ets::hprof
