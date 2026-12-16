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

#include <string_view>

#include "plugins/ets/hprof/heap_snapshot.h"
#include "plugins/ets/hprof/heap_snapshot_json_serializer.h"

namespace ark::ets::hprof {
bool HeapSnapshotJsonSerializer::Serialize(HeapSnapshot *snapshot, Stream *stream)
{
    LOG(INFO, DFX) << "HeapSnapshotJsonSerializer::Serialize begin";
    auto writer = std::make_unique<StreamWriter>(stream);

    SerializeSnapshotHeader(snapshot, writer.get());     // 1.
    SerializeNodes(snapshot, writer.get());              // 2.
    SerializeEdges(snapshot, writer.get());              // 3.
    SerializeTraceFunctionInfo(snapshot, writer.get());  // 4.
    SerializeTraceTree(snapshot, writer.get());          // 5.
    SerializeSamples(snapshot, writer.get());            // 6.
    SerializeLocations(writer.get());                    // 7.
    SerializeStringTable(snapshot, writer.get());        // 8.
    SerializerSnapshotClosure(writer.get());             // 9.
    return writer->End();
}

void HeapSnapshotJsonSerializer::SerializeSnapshotHeader(HeapSnapshot *snapshot, StreamWriter *writer)
{
    writer->WriteString("{\"snapshot\":\n");  // 1.
    writer->WriteString("{\"meta\":\n");      // 2.
    // NOLINTNEXTLINE(modernize-raw-string-literal)
    writer->WriteString("{\"node_fields\":[\"type\",\"name\",\"id\",\"self_size\",\"edge_count\",\"trace_node_id\",");
    writer->WriteString("\"detachedness\",\"native_size\"],\n");  // 3.
    // NOLINTNEXTLINE(modernize-raw-string-literal)
    writer->WriteString("\"node_types\":[[\"hidden\",\"array\",\"string\",\"object\",\"synthetic\"]");
    // NOLINTNEXTLINE(modernize-raw-string-literal)
    writer->WriteString(",\"string\",\"number\",\"number\",\"number\",\"number\",\"number\"],\n");  // 4.
    // NOLINTNEXTLINE(modernize-raw-string-literal)
    writer->WriteString("\"edge_fields\":[\"type\",\"name_or_index\",\"to_node\"],\n");  // 5.
    // NOLINTNEXTLINE(modernize-raw-string-literal)
    writer->WriteString("\"edge_types\":[[\"element\",\"property\",\"shortcut\", \"weak\"],");
    writer->WriteString("\"string_or_number\",\"node\"],\n");  // 6.
    // NOLINTNEXTLINE(modernize-raw-string-literal)
    writer->WriteString("\"trace_function_info_fields\":[\"function_id\",\"name\",\"script_name\",\"script_id\",");
    // NOLINTNEXTLINE(modernize-raw-string-literal)
    writer->WriteString("\"line\",\"column\"],\n");  // 7.
    // NOLINTNEXTLINE(modernize-raw-string-literal)
    writer->WriteString("\"trace_node_fields\":[\"id\",\"function_info_index\",\"count\",");
    writer->WriteString("\"size\",\"children\"],\n");  // 8.
    // NOLINTNEXTLINE(modernize-raw-string-literal)
    writer->WriteString("\"sample_fields\":[\"timestamp_us\",\"last_assigned_id\"],\n");  // 9.
    // NOLINTNEXTLINE(modernize-raw-string-literal)
    writer->WriteString("\"location_fields\":[\"object_index\",\"script_id\",\"line\",\"column\"]},");
    writer->WriteString("\n\"node_count\":");       // 10.
    writer->WriteNumber(snapshot->GetNodeCount());  // 11.
    writer->WriteString(",\n\"edge_count\":");
    writer->WriteNumber(snapshot->GetEdgeCount());  // 12.
    writer->WriteString(",\n\"trace_function_count\":");
    writer->WriteNumber(0);         // 13.
    writer->WriteString("\n},\n");  // 14.
}

void HeapSnapshotJsonSerializer::SerializeNodes(HeapSnapshot *snapshot, StreamWriter *writer)
{
    writer->WriteString("\"nodes\":[");  // Section Header
    size_t i = 0;
    for (auto &node : snapshot->GetNodes()) {
        if (i > 0) {
            writer->WriteChar(',');  // add comma except first line
        }
        writer->WriteNumber(static_cast<int>(node.GetType()));  // 1.
        writer->WriteChar(',');
        writer->WriteNumber(snapshot->GetStringTable()->GetStringId(node.GetName()));  // 2.
        writer->WriteChar(',');
        writer->WriteNumber(node.GetId());  // 3.
        writer->WriteChar(',');
        writer->WriteNumber(node.GetSelfSize());  // 4.
        writer->WriteChar(',');
        writer->WriteNumber(node.GetEdgeCount());  // 5.
        writer->WriteChar(',');
        writer->WriteNumber(node.GetStackTraceId());  // 6.
        writer->WriteChar(',');
        writer->WriteChar('0');  // 7. detachedness
        writer->WriteChar(',');
        writer->WriteNumber(node.GetNativeSize());  // 8.
        if (i == snapshot->GetNodeCount() - 1) {    // add comma at last the line
            writer->WriteString("],\n");
        } else {
            writer->WriteString("\n");
        }
        i++;
    }
}

void HeapSnapshotJsonSerializer::SerializeEdges(HeapSnapshot *snapshot, StreamWriter *writer)
{
    writer->WriteString("\"edges\":[");
    StringHashMap *stringTable = snapshot->GetStringTable();
    size_t i = 0;
    for (auto &edge : snapshot->GetEdges()) {
        StringId nameOrIndex =
            edge.GetType() == EdgeType::ELEMENT ? edge.GetIndex() : stringTable->GetStringId(edge.GetName());
        if (i > 0) {  // add comma except the first line
            writer->WriteChar(',');
        }
        writer->WriteNumber(static_cast<int>(edge.GetType()));  // 1.
        writer->WriteChar(',');
        writer->WriteNumber(nameOrIndex);  // 2. Use StringId for name
        writer->WriteChar(',');
        writer->WriteNumber(edge.GetTo()->GetIndex() * Node::NODE_FIELD_COUNT);  // 3.

        if (i == snapshot->GetEdgeCount() - 1) {  // add comma at last the line
            writer->WriteString("],\n");
        } else {
            writer->WriteChar('\n');
        }
        i++;
    }
}

void HeapSnapshotJsonSerializer::SerializeTraceFunctionInfo([[maybe_unused]] HeapSnapshot *snapshot,
                                                            StreamWriter *writer)
{
    writer->WriteString("\"trace_function_infos\":[],\n");  // Empty
}

void HeapSnapshotJsonSerializer::SerializeTraceTree([[maybe_unused]] HeapSnapshot *snapshot, StreamWriter *writer)
{
    writer->WriteString("\"trace_tree\":[],\n");  // Empty
}

void HeapSnapshotJsonSerializer::SerializeSamples([[maybe_unused]] HeapSnapshot *snapshot, StreamWriter *writer)
{
    writer->WriteString("\"samples\":[],\n");  // Empty
}

void HeapSnapshotJsonSerializer::SerializeLocations(StreamWriter *writer)
{
    writer->WriteString("\"locations\":[],\n");  // Empty
}

void HeapSnapshotJsonSerializer::SerializeStringTable(HeapSnapshot *snapshot, StreamWriter *writer)
{
    writer->WriteString("\"strings\":[\"<dummy>\",\n");
    writer->WriteString("\"\",\n");
    writer->WriteString("\"GC roots\",\n");
    StringHashMap *stringTable = snapshot->GetStringTable();
    // StringId Range from 3
    size_t capacity = stringTable->GetCapacity();
    ASSERT(capacity > 0);
    size_t i = 0;
    for (auto key : stringTable->GetOrderedKeyStorage()) {
        if (i == capacity - 1) {
            writer->WriteChar('\"');
            SerializeString(stringTable->GetStringByKey(key), writer);  // No Comma for the last line
            writer->WriteString("\"\n");
        } else {
            writer->WriteChar('\"');
            SerializeString(stringTable->GetStringByKey(key), writer);
            writer->WriteString("\",\n");
        }
        i++;
    }
    writer->WriteString("]\n");
}

void HeapSnapshotJsonSerializer::SerializeString(std::string *str, StreamWriter *writer)
{
    if (str == nullptr || writer == nullptr) {
        return;
    }
    const std::string &value = *str;
    size_t pos = 0;
    while (pos < value.size()) {
        auto c = static_cast<uint8_t>(value[pos]);
        if (c == '\"' || c == '\\') {
            writer->WriteChar('\\');
            writer->WriteChar(value[pos]);
            pos++;
        } else if (c == '\n') {
            writer->WriteString("\\n");
            pos++;
        } else if (c == '\b') {
            writer->WriteString("\\b");
            pos++;
        } else if (c == '\f') {
            writer->WriteString("\\f");
            pos++;
        } else if (c == '\r') {
            writer->WriteString("\\r");
            pos++;
        } else if (c == '\t') {
            writer->WriteString("\\t");
            pos++;
        } else if (c > ASCII_US && c < ASCII_DEL) {
            writer->WriteChar(value[pos]);
            pos++;
        } else if (c <= ASCII_US || c == ASCII_DEL) {
            // special char convert to \u unicode
            SerializeUnicodeChar(static_cast<uint32_t>(c), writer);
            pos++;
        } else {
            pos += SerializeUtf8Char(std::string_view(value).substr(pos), writer);
        }
    }
}

size_t HeapSnapshotJsonSerializer::SerializeUtf8Char(std::string_view value, StreamWriter *writer)
{
    auto [unicode, bytes] = ConvertUtf8ToUnicodeChar(reinterpret_cast<const uint8_t *>(value.data()), value.size());
    if (unicode == INVALID_UTF8) {
        LOG(DEBUG, DFX) << "HeapSnapshotJsonSerializer::SerializeString, str is not utf-8";
        writer->WriteChar('?');
        return 1;
    }
    if (bytes == UtfLength::FOUR) {
        // JSON accepts UTF-8 directly. A supplementary code point cannot fit in a single escape.
        for (char byte : value.substr(0, bytes)) {
            writer->WriteChar(byte);
        }
    } else {
        SerializeUnicodeChar(unicode, writer);
    }
    return bytes;
}

void HeapSnapshotJsonSerializer::SerializeUnicodeChar(uint32_t unicodeChar, StreamWriter *writer)
{
    static constexpr std::string_view HEX_CHARS = "0123456789ABCDEF";
    static constexpr uint32_t HEX_NIBBLE_BITS = 4;
    static constexpr uint32_t UNICODE_ESCAPE_BITS = 16;
    writer->WriteString("\\u");
    for (uint32_t bits = UNICODE_ESCAPE_BITS; bits > 0; bits -= HEX_NIBBLE_BITS) {
        writer->WriteChar(HEX_CHARS[(unicodeChar >> (bits - HEX_NIBBLE_BITS)) & MASK_4BIT]);
    }
}

void HeapSnapshotJsonSerializer::SerializerSnapshotClosure(StreamWriter *writer)
{
    writer->WriteString("}\n");
}

std::pair<int32_t, size_t> HeapSnapshotJsonSerializer::ConvertUtf8ToUnicodeChar(const uint8_t *utf8, size_t maxLen)
{
    if (maxLen == 0) {
        return {INVALID_UTF8, 0};
    }
    Span<const uint8_t> sp(utf8, maxLen);
    // one byte
    uint8_t d0 = sp[0];
    if ((d0 & BIT_MASK_1) == 0) {
        return {d0, UtfLength::ONE};
    }
    if (maxLen < UtfLength::TWO) {
        return {INVALID_UTF8, 0};
    }
    // two bytes
    uint8_t d1 = sp[UtfLength::ONE];
    if ((d0 & BIT_MASK_3) == BIT_MASK_2) {
        if ((d1 & BIT_MASK_2) != BIT_MASK_1) {
            return {INVALID_UTF8, 0};
        }
        return {((d0 & MASK_5BIT) << DATA_WIDTH) | (d1 & MASK_6BIT), UtfLength::TWO};
    }
    if (maxLen < UtfLength::THREE) {
        return {INVALID_UTF8, 0};
    }
    // three bytes
    uint8_t d2 = sp[UtfLength::TWO];
    if ((d0 & BIT_MASK_4) == BIT_MASK_3) {
        if (((d1 & BIT_MASK_2) != BIT_MASK_1) || ((d2 & BIT_MASK_2) != BIT_MASK_1)) {
            return {INVALID_UTF8, 0};
        }
        return {((d0 & MASK_4BIT) << UtfOffset::TWELVE) | ((d1 & MASK_6BIT) << DATA_WIDTH) | (d2 & MASK_6BIT),
                UtfLength::THREE};
    }
    if (maxLen < UtfLength::FOUR) {
        return {INVALID_UTF8, 0};
    }
    // four bytes
    uint8_t d3 = sp[UtfLength::THREE];
    if ((d0 & BIT_MASK_5) == BIT_MASK_4) {
        if (((d1 & BIT_MASK_2) != BIT_MASK_1) || ((d2 & BIT_MASK_2) != BIT_MASK_1) ||
            ((d3 & BIT_MASK_2) != BIT_MASK_1)) {
            return {INVALID_UTF8, 0};
        }
        return {((d0 & MASK_4BIT) << UtfOffset::EIGHTEEN) | ((d1 & MASK_6BIT) << UtfOffset::TWELVE) |
                    ((d2 & MASK_6BIT) << DATA_WIDTH) | (d3 & MASK_6BIT),
                UtfLength::FOUR};
    }
    return {INVALID_UTF8, 0};
}
}  // namespace ark::ets::hprof
