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

#include "core/metadata/metadata_model.h"

#include "core/model/physical_program.h"
#include "utils/bit_utils.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <sstream>
#include <string>
#include <string_view>

namespace panda::bytecode_explorer {

void MergeMetadataObjectEvidence(MetadataObject *target, const MetadataObject &source)
{
    if (!target->range.has_value()) {
        target->range = source.range;
    }
    if (ShouldReplaceMetadataObjectPreview(*target, source)) {
        target->preview = source.preview;
        target->truncated = source.truncated;
    }
    metadata_model_detail::AppendMissing(&target->origins, source.origins);
    metadata_model_detail::AppendMissing(&target->entityIds, source.entityIds);
    metadata_model_detail::AppendMissing(&target->diagnostics, source.diagnostics);
    target->referenceCount += source.referenceCount;
}

namespace metadata_model_detail {

size_t Utf8SequenceLength(uint8_t first)
{
    if (first <= 0x7FU) {
        return 1U;
    }
    if (first >= 0xC2U && first <= 0xDFU) {
        return 2U;
    }
    if (first >= 0xE0U && first <= 0xEFU) {
        return 3U;
    }
    if (first >= 0xF0U && first <= 0xF4U) {
        return 4U;
    }
    return 0U;
}

bool IsValidUtf8Sequence(const uint8_t *bytes, size_t length)
{
    if ((length > 1U && !IsUtf8Continuation(bytes[1U])) || (length > 2U && !IsUtf8Continuation(bytes[2U])) ||
        (length > 3U && !IsUtf8Continuation(bytes[3U]))) {
        return false;
    }
    const auto first = bytes[0U];
    const auto second = length > 1U ? bytes[1U] : 0U;
    return !((first == 0xE0U && second < 0xA0U) || (first == 0xEDU && second > 0x9FU) ||
             (first == 0xF0U && second < 0x90U) || (first == 0xF4U && second > 0x8FU));
}

void AppendBoundedUtf8(std::string *target, std::string_view source, size_t limit)
{
    size_t offset = 0U;
    while (offset < source.size() && target->size() < limit) {
        const auto first = static_cast<uint8_t>(source[offset]);
        const auto length = Utf8SequenceLength(first);
        if (length == 0U || length > source.size() - offset || length > limit - target->size()) {
            return;
        }
        uint8_t bytes[4U] {first, 0U, 0U, 0U};
        for (size_t index = 1U; index < length; ++index) {
            bytes[index] = static_cast<uint8_t>(source[offset + index]);
        }
        if (!IsValidUtf8Sequence(bytes, length)) {
            return;
        }
        target->append(source.data() + offset, length);
        offset += length;
    }
}

void AppendBoundedUtf8(std::string *target, const char *source, size_t limit)
{
    if (source == nullptr) {
        return;
    }
    while (target->size() < limit) {
        const auto first = static_cast<uint8_t>(*source);
        if (first == 0U) {
            return;
        }
        const auto length = Utf8SequenceLength(first);
        if (length == 0U || length > limit - target->size()) {
            return;
        }
        uint8_t bytes[4U] {first, 0U, 0U, 0U};
        for (size_t index = 1U; index < length; ++index) {
            bytes[index] = static_cast<uint8_t>(source[index]);
            if (bytes[index] == 0U) {
                return;
            }
        }
        if (!IsValidUtf8Sequence(bytes, length)) {
            return;
        }
        target->append(source, length);
        source += length;
    }
}

}  // namespace metadata_model_detail

namespace {

std::string HexOffsetText(uint64_t offset)
{
    std::ostringstream text;
    text << std::hex << std::showbase << offset;
    return "@" + text.str();
}

double DecodeDoubleBits(uint64_t bits)
{
    return bit_cast<double>(bits);
}

float DecodeFloatBits(uint64_t bits)
{
    return bit_cast<float>(static_cast<uint32_t>(bits));
}

std::string FormatFloating(double value)
{
    std::ostringstream text;
    text << value;
    return text.str();
}

std::optional<std::string> ResolveString(const MetadataLiteralResolvers &resolvers, uint64_t rawValue)
{
    if (resolvers.resolveString == nullptr) {
        return std::nullopt;
    }
    return resolvers.resolveString(static_cast<uint32_t>(rawValue));
}

std::optional<std::string> ResolveMethod(const MetadataLiteralResolvers &resolvers, uint64_t rawValue)
{
    if (resolvers.resolveMethod == nullptr) {
        return std::nullopt;
    }
    return resolvers.resolveMethod(static_cast<uint32_t>(rawValue));
}

std::string RenderRunElement(const PhysicalLiteral &literal, uint64_t element,
                             const MetadataLiteralResolvers &resolvers)
{
    switch (literal.tag) {
        case PhysicalLiteralTag::ARRAY_I8:
            return std::to_string(static_cast<int8_t>(element));
        case PhysicalLiteralTag::ARRAY_I16:
            return std::to_string(static_cast<int16_t>(element));
        case PhysicalLiteralTag::ARRAY_I32:
            return std::to_string(static_cast<int32_t>(element));
        case PhysicalLiteralTag::ARRAY_I64:
            return std::to_string(static_cast<int64_t>(element));
        case PhysicalLiteralTag::ARRAY_F32:
            return FormatFloating(DecodeFloatBits(element));
        case PhysicalLiteralTag::ARRAY_F64:
            return FormatFloating(DecodeDoubleBits(element));
        case PhysicalLiteralTag::ARRAY_STRING: {
            const auto text = ResolveString(resolvers, element);
            return text.has_value() ? "'" + *text + "'" : HexOffsetText(element);
        }
        default:
            return std::to_string(element);
    }
}

// Renders a resolved string slot, falling back to the raw offset text.
std::string RenderResolvedString(const MetadataLiteralResolvers &resolvers, uint64_t rawValue)
{
    const auto text = ResolveString(resolvers, rawValue);
    return text.has_value() ? "'" + *text + "'" : HexOffsetText(rawValue);
}

// Renders a resolved method slot, falling back to the raw offset text.
std::string RenderResolvedMethod(const MetadataLiteralResolvers &resolvers, uint64_t rawValue)
{
    const auto name = ResolveMethod(resolvers, rawValue);
    return name.has_value() ? *name : HexOffsetText(rawValue);
}

// Renders one inlined array run: the leading element count, a comma-separated
// prefix of the run elements and an ellipsis whenever the cap truncated it.
std::string RenderArrayRunText(const PhysicalLiteral &literal, const MetadataLiteralResolvers &resolvers)
{
    const auto rendered = std::min(literal.elements.size(), MAX_LITERAL_RUN_ELEMENTS_RENDERED);
    std::string text = std::to_string(literal.value) + " x [";
    for (size_t index = 0U; index < rendered; ++index) {
        if (index != 0U) {
            text += ", ";
        }
        text += RenderRunElement(literal, literal.elements[index], resolvers);
    }
    if (rendered < literal.elements.size()) {
        text += rendered == 0U ? "..." : ", ...";
    }
    text += "]";
    return text;
}

}  // namespace

std::string LiteralTagName(const PhysicalLiteral &literal)
{
    static const std::map<PhysicalLiteralTag, std::string_view> names = {
        {PhysicalLiteralTag::INTEGER, "INTEGER"},
        {PhysicalLiteralTag::LITERALBUFFERINDEX, "LITERALBUFFERINDEX"},
        {PhysicalLiteralTag::ETS_IMPLEMENTS, "ETS_IMPLEMENTS"},
        {PhysicalLiteralTag::FLOAT, "FLOAT"},
        {PhysicalLiteralTag::DOUBLE, "DOUBLE"},
        {PhysicalLiteralTag::BOOL, "BOOL"},
        {PhysicalLiteralTag::TAGVALUE, "TAGVALUE"},
        {PhysicalLiteralTag::BUILTINTYPEINDEX, "BUILTINTYPEINDEX"},
        {PhysicalLiteralTag::ACCESSOR, "ACCESSOR"},
        {PhysicalLiteralTag::NULLVALUE, "NULLVALUE"},
        {PhysicalLiteralTag::METHODAFFILIATE, "METHODAFFILIATE"},
        {PhysicalLiteralTag::STRING, "STRING"},
        {PhysicalLiteralTag::LITERALARRAY, "LITERALARRAY"},
        {PhysicalLiteralTag::METHOD, "METHOD"},
        {PhysicalLiteralTag::GENERATORMETHOD, "GENERATORMETHOD"},
        {PhysicalLiteralTag::ASYNCGENERATORMETHOD, "ASYNCGENERATORMETHOD"},
        {PhysicalLiteralTag::GETTER, "GETTER"},
        {PhysicalLiteralTag::SETTER, "SETTER"},
        {PhysicalLiteralTag::ARRAY_U1, "ARRAY_U1"},
        {PhysicalLiteralTag::ARRAY_U8, "ARRAY_U8"},
        {PhysicalLiteralTag::ARRAY_I8, "ARRAY_I8"},
        {PhysicalLiteralTag::ARRAY_U16, "ARRAY_U16"},
        {PhysicalLiteralTag::ARRAY_I16, "ARRAY_I16"},
        {PhysicalLiteralTag::ARRAY_U32, "ARRAY_U32"},
        {PhysicalLiteralTag::ARRAY_I32, "ARRAY_I32"},
        {PhysicalLiteralTag::ARRAY_U64, "ARRAY_U64"},
        {PhysicalLiteralTag::ARRAY_I64, "ARRAY_I64"},
        {PhysicalLiteralTag::ARRAY_F32, "ARRAY_F32"},
        {PhysicalLiteralTag::ARRAY_F64, "ARRAY_F64"},
        {PhysicalLiteralTag::ARRAY_STRING, "ARRAY_STRING"},
    };
    const auto name = names.find(literal.tag);
    return name != names.end() ? std::string(name->second) : "UNKNOWN";
}

std::string RenderLiteralValue(const PhysicalLiteral &literal, const MetadataLiteralResolvers &resolvers)
{
    switch (literal.tag) {
        case PhysicalLiteralTag::STRING:
            return RenderResolvedString(resolvers, literal.value);
        case PhysicalLiteralTag::METHOD:
        case PhysicalLiteralTag::GENERATORMETHOD:
        case PhysicalLiteralTag::ASYNCGENERATORMETHOD:
        case PhysicalLiteralTag::GETTER:
        case PhysicalLiteralTag::SETTER:
            return RenderResolvedMethod(resolvers, literal.value);
        case PhysicalLiteralTag::LITERALARRAY:
            return "literal array " + HexOffsetText(literal.value);
        case PhysicalLiteralTag::DOUBLE:
            return FormatFloating(DecodeDoubleBits(literal.value));
        case PhysicalLiteralTag::FLOAT:
            return FormatFloating(DecodeFloatBits(literal.value));
        case PhysicalLiteralTag::BOOL:
            return literal.value == 0U ? "false" : "true";
        case PhysicalLiteralTag::NULLVALUE:
            return "null";
        case PhysicalLiteralTag::ETS_IMPLEMENTS:
            return HexOffsetText(literal.value);
        case PhysicalLiteralTag::INTEGER:
        case PhysicalLiteralTag::LITERALBUFFERINDEX:
        case PhysicalLiteralTag::TAGVALUE:
        case PhysicalLiteralTag::BUILTINTYPEINDEX:
        case PhysicalLiteralTag::ACCESSOR:
        case PhysicalLiteralTag::METHODAFFILIATE:
            return std::to_string(literal.value);
        case PhysicalLiteralTag::ARRAY_U1:
        case PhysicalLiteralTag::ARRAY_U8:
        case PhysicalLiteralTag::ARRAY_I8:
        case PhysicalLiteralTag::ARRAY_U16:
        case PhysicalLiteralTag::ARRAY_I16:
        case PhysicalLiteralTag::ARRAY_U32:
        case PhysicalLiteralTag::ARRAY_I32:
        case PhysicalLiteralTag::ARRAY_U64:
        case PhysicalLiteralTag::ARRAY_I64:
        case PhysicalLiteralTag::ARRAY_F32:
        case PhysicalLiteralTag::ARRAY_F64:
        case PhysicalLiteralTag::ARRAY_STRING:
            return RenderArrayRunText(literal, resolvers);
    }
    return std::to_string(literal.value);
}

}  // namespace panda::bytecode_explorer
