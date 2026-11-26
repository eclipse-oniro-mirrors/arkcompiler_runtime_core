#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Copyright (c) 2026 Huawei Device Co., Ltd.
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
"""
Crafts zip64 hap-shaped packages for the linker tests.

Variants:
  basic    - sentinel EOCD central directory fields plus a zip64 EOCD locator and EOCD
             record; the `ets/modules_static.abc` entry is stored with real 32-bit sizes.
  extra    - the abc entry carries sentinel sizes, resolved from a zip64 extra field
             (header id 0x0001) in both the central directory and the local header.
  count    - 65600 entries drive the EOCD entry-count sentinels; the real count comes
             from the EOCD64 record.
  invalid  - like `basic`, but the zip64 EOCD locator signature is corrupted.
"""

import struct
import sys
import zlib

ENTRY_COUNT = 65600  # 0xFFFF + 65, above the 16-bit EOCD count limit

LOCAL_HEADER_SIGNATURE = 0x04034B50
CENTRAL_HEADER_SIGNATURE = 0x02014B50
EOCD_SIGNATURE = 0x06054B50
EOCD64_SIGNATURE = 0x06064B50
LOCATOR_SIGNATURE = 0x07064B50
ZIP64_EXTRA_FIELD_HEADER_ID = 0x0001
SENTINEL32 = 0xFFFFFFFF
SENTINEL16 = 0xFFFF


def le16(value):
    return struct.pack('<H', value)


def le32(value):
    return struct.pack('<I', value)


def le64(value):
    return struct.pack('<Q', value)


def zip64_extra(data_size):
    """The zip64 extra field with two 64-bit slots: uncompressed and compressed size."""
    return le16(ZIP64_EXTRA_FIELD_HEADER_ID) + le16(16) + le64(data_size) + le64(data_size)


def local_part(name, data, zip64_sizes):
    """The local file header (plus name, extra field and payload); stored (method 0)."""
    size_field = SENTINEL32 if zip64_sizes else len(data)
    version_needed = 45 if zip64_sizes else 20
    extra = zip64_extra(len(data)) if zip64_sizes else b''
    return (le32(LOCAL_HEADER_SIGNATURE) + le16(version_needed) + le16(0) + le16(0) +
            le16(0) + le16(0) + le32(zlib.crc32(data) & 0xFFFFFFFF) +
            le32(size_field) + le32(size_field) + le16(len(name)) + le16(len(extra)) +
            name + extra + data)


def central_part(name, data, local_offset, zip64_sizes):
    """The central-directory record; the local header offset stays a real 32-bit value."""
    size_field = SENTINEL32 if zip64_sizes else len(data)
    version_needed = 45 if zip64_sizes else 20
    extra = zip64_extra(len(data)) if zip64_sizes else b''
    return (le32(CENTRAL_HEADER_SIGNATURE) + le16(45) + le16(version_needed) + le16(0) +
            le16(0) + le16(0) + le16(0) + le32(zlib.crc32(data) & 0xFFFFFFFF) +
            le32(size_field) + le32(size_field) + le16(len(name)) + le16(len(extra)) +
            le16(0) + le16(0) + le16(0) + le32(0) + le32(local_offset) + name + extra)


def build_package(abc, variant):
    entries = [(b'ets/modules_static.abc', abc, variant == 'extra')]
    if variant == 'count':
        for i in range(ENTRY_COUNT - 1):
            entries.append((f'filler/{i:05d}.bin'.encode(), bytes([i & 0xFF]), False))

    buf = bytearray()
    local_offsets = []
    for name, data, zip64_sizes in entries:
        local_offsets.append(len(buf))
        buf += local_part(name, data, zip64_sizes)

    cd_pos = len(buf)
    for (name, data, zip64_sizes), local_offset in zip(entries, local_offsets):
        buf += central_part(name, data, local_offset, zip64_sizes)
    cd_size = len(buf) - cd_pos

    count_sentinel = len(entries) > 0xFFFF
    sentinel_cd_fields = variant in ('basic', 'extra', 'invalid')

    # Every variant carries the zip64 EOCD record and locator.
    eocd64_pos = len(buf)
    buf += (le32(EOCD64_SIGNATURE) + le64(44) + le16(45) + le16(45) + le32(0) + le32(0) +
            le64(len(entries)) + le64(len(entries)) + le64(cd_size) + le64(cd_pos))
    locator_pos = len(buf)
    buf += le32(LOCATOR_SIGNATURE) + le32(0) + le64(eocd64_pos) + le32(1)

    buf += (le32(EOCD_SIGNATURE) + le16(0) + le16(0) +
            le16(SENTINEL16 if count_sentinel else len(entries)) +
            le16(SENTINEL16 if count_sentinel else len(entries)) +
            le32(SENTINEL32 if sentinel_cd_fields else cd_size) +
            le32(SENTINEL32 if sentinel_cd_fields else cd_pos) +
            le16(0))

    if variant == 'invalid':
        # Corrupt the zip64 EOCD locator signature.
        buf[locator_pos:locator_pos + 4] = le32(0xDEADBEEF)

    return bytes(buf)


def main():
    variant, abc_path, out_path = sys.argv[1:4]
    with open(abc_path, 'rb') as f:
        abc = f.read()
    with open(out_path, 'wb') as f:
        f.write(build_package(abc, variant))


if __name__ == "__main__":
    main()
