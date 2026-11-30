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

#include "core/reader/literal_array_reader.h"

#include "libpandafile/file-inl.h"
#include "libpandafile/helpers.h"
#include "libpandafile/literal_data_accessor.h"

#include <map>
#include <utility>

namespace panda::bytecode_explorer {
namespace {

std::string LiteralContext(uint32_t literalOffset, size_t literal)
{
    return "literal array " + std::to_string(literalOffset) + " literal " + std::to_string(literal);
}

// Maps a literal tag onto the model-level literal tag. Unknown tags abort the walk,
// mirroring the scalar consumer below.
PhysicalLiteralTag MapLiteralTag(panda_file::LiteralTag tag)
{
    static const std::map<panda_file::LiteralTag, PhysicalLiteralTag> mapped = {
        {panda_file::LiteralTag::INTEGER, PhysicalLiteralTag::INTEGER},
        {panda_file::LiteralTag::LITERALBUFFERINDEX, PhysicalLiteralTag::LITERALBUFFERINDEX},
        {panda_file::LiteralTag::ETS_IMPLEMENTS, PhysicalLiteralTag::ETS_IMPLEMENTS},
        {panda_file::LiteralTag::FLOAT, PhysicalLiteralTag::FLOAT},
        {panda_file::LiteralTag::DOUBLE, PhysicalLiteralTag::DOUBLE},
        {panda_file::LiteralTag::BOOL, PhysicalLiteralTag::BOOL},
        {panda_file::LiteralTag::TAGVALUE, PhysicalLiteralTag::TAGVALUE},
        {panda_file::LiteralTag::BUILTINTYPEINDEX, PhysicalLiteralTag::BUILTINTYPEINDEX},
        {panda_file::LiteralTag::ACCESSOR, PhysicalLiteralTag::ACCESSOR},
        {panda_file::LiteralTag::NULLVALUE, PhysicalLiteralTag::NULLVALUE},
        {panda_file::LiteralTag::METHODAFFILIATE, PhysicalLiteralTag::METHODAFFILIATE},
        {panda_file::LiteralTag::STRING, PhysicalLiteralTag::STRING},
        {panda_file::LiteralTag::LITERALARRAY, PhysicalLiteralTag::LITERALARRAY},
        {panda_file::LiteralTag::METHOD, PhysicalLiteralTag::METHOD},
        {panda_file::LiteralTag::GENERATORMETHOD, PhysicalLiteralTag::GENERATORMETHOD},
        {panda_file::LiteralTag::ASYNCGENERATORMETHOD, PhysicalLiteralTag::ASYNCGENERATORMETHOD},
        {panda_file::LiteralTag::GETTER, PhysicalLiteralTag::GETTER},
        {panda_file::LiteralTag::SETTER, PhysicalLiteralTag::SETTER},
        {panda_file::LiteralTag::ARRAY_U1, PhysicalLiteralTag::ARRAY_U1},
        {panda_file::LiteralTag::ARRAY_U8, PhysicalLiteralTag::ARRAY_U8},
        {panda_file::LiteralTag::ARRAY_I8, PhysicalLiteralTag::ARRAY_I8},
        {panda_file::LiteralTag::ARRAY_U16, PhysicalLiteralTag::ARRAY_U16},
        {panda_file::LiteralTag::ARRAY_I16, PhysicalLiteralTag::ARRAY_I16},
        {panda_file::LiteralTag::ARRAY_U32, PhysicalLiteralTag::ARRAY_U32},
        {panda_file::LiteralTag::ARRAY_I32, PhysicalLiteralTag::ARRAY_I32},
        {panda_file::LiteralTag::ARRAY_U64, PhysicalLiteralTag::ARRAY_U64},
        {panda_file::LiteralTag::ARRAY_I64, PhysicalLiteralTag::ARRAY_I64},
        {panda_file::LiteralTag::ARRAY_F32, PhysicalLiteralTag::ARRAY_F32},
        {panda_file::LiteralTag::ARRAY_F64, PhysicalLiteralTag::ARRAY_F64},
        {panda_file::LiteralTag::ARRAY_STRING, PhysicalLiteralTag::ARRAY_STRING},
    };
    const auto entry = mapped.find(tag);
    if (entry == mapped.end()) {
        throw panda_file::helpers::FileAccessException("Invalid literal tag");
    }
    return entry->second;
}

// Width of one element of an inlined run, in bytes.
size_t ArrayElementSize(panda_file::LiteralTag tag)
{
    switch (tag) {
        case panda_file::LiteralTag::ARRAY_U1:
        case panda_file::LiteralTag::ARRAY_U8:
        case panda_file::LiteralTag::ARRAY_I8:
            return 1U;
        case panda_file::LiteralTag::ARRAY_U16:
        case panda_file::LiteralTag::ARRAY_I16:
            return 2U;
        case panda_file::LiteralTag::ARRAY_U32:
        case panda_file::LiteralTag::ARRAY_I32:
        case panda_file::LiteralTag::ARRAY_F32:
        case panda_file::LiteralTag::ARRAY_STRING:
            return 4U;
        case panda_file::LiteralTag::ARRAY_U64:
        case panda_file::LiteralTag::ARRAY_I64:
        case panda_file::LiteralTag::ARRAY_F64:
            return 8U;
        default:
            throw panda_file::helpers::FileAccessException("Invalid literal tag");
    }
}

// Reads one fixed-width little-endian integer of the given size. The span bounds
// every read, so corrupt element counts abort the walk instead of overflowing.
uint64_t ReadElement(Span<const uint8_t> *span, size_t size)
{
    switch (size) {
        case 1U:
            return panda_file::helpers::Read<sizeof(uint8_t)>(span);
        case 2U:
            return panda_file::helpers::Read<sizeof(uint16_t)>(span);
        case 4U:
            return panda_file::helpers::Read<sizeof(uint32_t)>(span);
        case 8U:
            return panda_file::helpers::Read<sizeof(uint64_t)>(span);
        default:
            throw panda_file::helpers::FileAccessException("Invalid literal tag");
    }
}

// Reports whether the tag starts an inlined element run, which terminates the walk.
bool IsArrayElementRun(panda_file::LiteralTag tag)
{
    switch (tag) {
        case panda_file::LiteralTag::ARRAY_U1:
        case panda_file::LiteralTag::ARRAY_U8:
        case panda_file::LiteralTag::ARRAY_I8:
        case panda_file::LiteralTag::ARRAY_U16:
        case panda_file::LiteralTag::ARRAY_I16:
        case panda_file::LiteralTag::ARRAY_U32:
        case panda_file::LiteralTag::ARRAY_I32:
        case panda_file::LiteralTag::ARRAY_U64:
        case panda_file::LiteralTag::ARRAY_I64:
        case panda_file::LiteralTag::ARRAY_F32:
        case panda_file::LiteralTag::ARRAY_F64:
        case panda_file::LiteralTag::ARRAY_STRING:
            return true;
        default:
            return false;
    }
}

// Consumes the payload of one scalar literal and returns it as a raw bit pattern.
// The INTEGER literal additionally carries the instance method count; an unknown
// tag aborts the walk.
uint64_t ConsumeScalarLiteral(panda_file::LiteralTag tag, Span<const uint8_t> *span, uint32_t *instanceMethodCount,
                              bool *hasInstanceMethodCount)
{
    switch (tag) {
        case panda_file::LiteralTag::INTEGER: {
            const auto value = panda_file::helpers::Read<sizeof(uint32_t)>(span);
            *instanceMethodCount = value;
            *hasInstanceMethodCount = true;
            return value;
        }
        case panda_file::LiteralTag::LITERALBUFFERINDEX:
        case panda_file::LiteralTag::FLOAT:
        case panda_file::LiteralTag::ETS_IMPLEMENTS:
            return panda_file::helpers::Read<sizeof(uint32_t)>(span);
        case panda_file::LiteralTag::DOUBLE:
            return panda_file::helpers::Read<sizeof(uint64_t)>(span);
        case panda_file::LiteralTag::BOOL:
        case panda_file::LiteralTag::TAGVALUE:
        case panda_file::LiteralTag::BUILTINTYPEINDEX:
        case panda_file::LiteralTag::ACCESSOR:
        case panda_file::LiteralTag::NULLVALUE:
            return panda_file::helpers::Read<sizeof(uint8_t)>(span);
        case panda_file::LiteralTag::METHODAFFILIATE:
            return panda_file::helpers::Read<sizeof(uint16_t)>(span);
        default:
            throw panda_file::helpers::FileAccessException("Invalid literal tag");
    }
}

// Records the metadata reference of one string literal.
void AppendStringLiteral(PhysicalLiteralArray *physical, uint32_t literalOffset, size_t literal, uint32_t stringOffset)
{
    physical->metadataReferences.push_back(
        {PhysicalMetadataTargetKind::STRING, PhysicalMetadataReferenceKind::LITERAL_STRING, stringOffset,
         physical->range, std::nullopt, static_cast<uint32_t>(literal), LiteralContext(literalOffset, literal)});
}

// Records the nested array offset and its metadata reference for one nested array literal.
void AppendNestedArrayLiteral(PhysicalLiteralArray *physical, uint32_t literalOffset, size_t literal,
                              uint32_t nestedOffset)
{
    physical->nestedArrayOffsets.push_back(nestedOffset);
    physical->metadataReferences.push_back(
        {PhysicalMetadataTargetKind::LITERAL_ARRAY, PhysicalMetadataReferenceKind::NESTED_LITERAL_ARRAY, nestedOffset,
         physical->range, std::nullopt, static_cast<uint32_t>(literal), LiteralContext(literalOffset, literal)});
}

// Records the method entry and metadata reference of one method-typed literal.
void AppendMethodLiteral(PhysicalLiteralArray *physical, uint32_t literalOffset, size_t literal, uint32_t methodOffset,
                         PhysicalLiteralMethodKind kind)
{
    physical->methods.push_back({methodOffset, {}, kind, false});
    physical->metadataReferences.push_back(
        {PhysicalMetadataTargetKind::METHOD, PhysicalMetadataReferenceKind::LITERAL_METHOD, methodOffset,
         physical->range, std::nullopt, static_cast<uint32_t>(literal), LiteralContext(literalOffset, literal)});
}

// State of one literal-array walk: the moving span cursor, the output array with its file offset
// and the instance-method counter with its presence flag.
struct LiteralArrayWalk {
    Span<const uint8_t> *span {nullptr};
    PhysicalLiteralArray *physical {nullptr};
    uint32_t literalOffset {0U};
    const uint8_t *spanStart {nullptr};
    uint32_t *instanceMethodCount {nullptr};
    bool *hasInstanceMethodCount {nullptr};
};

// Stamps the byte range of the literal entry just consumed onto its record. The
// range covers the entry's own bytes — the tag byte plus its value payload —
// anchored to the array's file offset through the span the walk consumed.
void RecordEntryRange(const LiteralArrayWalk &walk, const uint8_t *entryStart)
{
    if (walk.physical->literals.empty()) {
        return;
    }
    const auto start = walk.literalOffset + static_cast<uint32_t>(entryStart - walk.spanStart);
    const auto size = static_cast<uint32_t>(walk.span->data() - entryStart);
    walk.physical->literals.back().range = FileRange {start, size};
}

// Records one decoded literal into the array snapshot.
void RecordLiteral(LiteralArrayWalk *walk, size_t literal, PhysicalLiteralTag tag, uint64_t value)
{
    walk->physical->literals.push_back({static_cast<uint32_t>(literal), tag, value, {}, {}});
}

// Decodes one literal entry: entity literals append their methods and references, scalar literals only
// consume their payload, and unknown tags abort the walk. Every literal is recorded.
void ApplyLiteral(panda_file::LiteralTag tag, size_t literal, LiteralArrayWalk *walk)
{
    switch (tag) {
        case panda_file::LiteralTag::STRING: {
            const auto value = panda_file::helpers::Read<sizeof(uint32_t)>(walk->span);
            AppendStringLiteral(walk->physical, walk->literalOffset, literal, value);
            RecordLiteral(walk, literal, MapLiteralTag(tag), value);
            return;
        }
        case panda_file::LiteralTag::LITERALARRAY: {
            const auto value = panda_file::helpers::Read<sizeof(uint32_t)>(walk->span);
            AppendNestedArrayLiteral(walk->physical, walk->literalOffset, literal, value);
            RecordLiteral(walk, literal, MapLiteralTag(tag), value);
            return;
        }
        case panda_file::LiteralTag::METHOD:
        case panda_file::LiteralTag::GENERATORMETHOD:
        case panda_file::LiteralTag::ASYNCGENERATORMETHOD: {
            const auto value = panda_file::helpers::Read<sizeof(uint32_t)>(walk->span);
            AppendMethodLiteral(walk->physical, walk->literalOffset, literal, value, PhysicalLiteralMethodKind::METHOD);
            RecordLiteral(walk, literal, MapLiteralTag(tag), value);
            return;
        }
        case panda_file::LiteralTag::GETTER: {
            const auto value = panda_file::helpers::Read<sizeof(uint32_t)>(walk->span);
            AppendMethodLiteral(walk->physical, walk->literalOffset, literal, value, PhysicalLiteralMethodKind::GETTER);
            RecordLiteral(walk, literal, MapLiteralTag(tag), value);
            return;
        }
        case panda_file::LiteralTag::SETTER: {
            const auto value = panda_file::helpers::Read<sizeof(uint32_t)>(walk->span);
            AppendMethodLiteral(walk->physical, walk->literalOffset, literal, value, PhysicalLiteralMethodKind::SETTER);
            RecordLiteral(walk, literal, MapLiteralTag(tag), value);
            return;
        }
        default:
            RecordLiteral(
                walk, literal, MapLiteralTag(tag),
                ConsumeScalarLiteral(tag, walk->span, walk->instanceMethodCount, walk->hasInstanceMethodCount));
    }
}

// Decodes one inlined element run: a tag, a uint32 element count, then that many
// fixed-width elements. The run terminates the walk, matching the ABC literal-array
// format; bounded span reads abort on corrupt counts before memory can grow.
void DecodeArrayElementRun(panda_file::LiteralTag tag, size_t literal, LiteralArrayWalk *walk)
{
    const auto tagSize = ArrayElementSize(tag);
    const auto elementCount = panda_file::helpers::Read<sizeof(uint32_t)>(walk->span);
    PhysicalLiteral record {static_cast<uint32_t>(literal), MapLiteralTag(tag), elementCount, {}, {}};
    record.elements.reserve(std::min<size_t>(elementCount, 1024U));
    for (uint32_t index = 0U; index < elementCount; ++index) {
        record.elements.push_back(ReadElement(walk->span, tagSize));
    }
    walk->physical->literals.push_back(std::move(record));
}

PhysicalLiteralArray ReadOne(const panda_file::File &file, uint32_t offset, bool snapshotReferences)
{
    const auto id = panda_file::File::EntityId(offset);
    auto span = file.GetSpanFromId(id);
    const auto *const spanStart = span.data();
    const auto valueCount = panda_file::helpers::Read<panda_file::ID_SIZE>(&span);
    PhysicalLiteralArray physical {FileRange {offset, 0U}, valueCount, {}, {}, {}};
    if (!snapshotReferences) {
        return physical;
    }

    uint32_t instanceMethodCount = 0U;
    bool hasInstanceMethodCount = false;
    LiteralArrayWalk walk {&span, &physical, offset, spanStart, &instanceMethodCount, &hasInstanceMethodCount};
    size_t index = 0;
    while (index < valueCount) {
        const auto *const entryStart = span.data();
        const auto tag = static_cast<panda_file::LiteralTag>(panda_file::helpers::Read<panda_file::TAG_SIZE>(&span));
        if (IsArrayElementRun(tag)) {
            DecodeArrayElementRun(tag, index, &walk);
            RecordEntryRange(walk, entryStart);
            // An inlined element run is always the last element of its array.
            break;
        }
        ApplyLiteral(tag, index, &walk);
        RecordEntryRange(walk, entryStart);
        index += 2U;
    }
    if (hasInstanceMethodCount) {
        for (size_t methodIndex = instanceMethodCount; methodIndex < physical.methods.size(); ++methodIndex) {
            physical.methods[methodIndex].isStatic = true;
        }
    }
    // The walk consumed exactly this array's bytes, so the cursor now sits on its
    // end: that makes the range navigable in the HEX view.
    physical.range.size = static_cast<uint64_t>(span.data() - spanStart);
    return physical;
}

}  // namespace

std::vector<PhysicalLiteralArray> LiteralArrayReader::Read(const panda_file::File &file, std::set<uint32_t> inventory,
                                                           std::set<uint32_t> traversable,
                                                           const std::set<uint32_t> &excludedOffsets)
{
    std::map<uint32_t, PhysicalLiteralArray> snapshots;
    for (const auto offset : inventory) {
        if (excludedOffsets.find(offset) == excludedOffsets.end()) {
            traversable.emplace(offset);
        }
    }
    while (!traversable.empty()) {
        const auto offset = *traversable.begin();
        traversable.erase(traversable.begin());
        if (snapshots.find(offset) != snapshots.end() || excludedOffsets.find(offset) != excludedOffsets.end()) {
            continue;
        }
        auto literal = ReadOne(file, offset, true);
        for (const auto nestedOffset : literal.nestedArrayOffsets) {
            inventory.emplace(nestedOffset);
            traversable.emplace(nestedOffset);
        }
        snapshots.emplace(offset, std::move(literal));
    }

    std::vector<PhysicalLiteralArray> result;
    result.reserve(inventory.size());
    for (const auto offset : inventory) {
        // Module data shares the literal-array index but is not a literal array; excluded
        // offsets must not be materialized as placeholder entities.
        if (excludedOffsets.find(offset) != excludedOffsets.end()) {
            continue;
        }
        const auto snapshot = snapshots.find(offset);
        result.push_back(snapshot == snapshots.end() ? ReadOne(file, offset, false) : std::move(snapshot->second));
    }
    return result;
}

PhysicalLiteralArray LiteralArrayReader::ReadSingle(const panda_file::File &file, uint32_t offset)
{
    return ReadOne(file, offset, true);
}

}  // namespace panda::bytecode_explorer
