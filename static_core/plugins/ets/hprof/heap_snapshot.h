/**
 * Copyright (c) 2025-2026 Huawei Device Co., Ltd.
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

#ifndef PANDA_PLUGINS_ETS_HPROF_HEAP_SNAPSHOT_H
#define PANDA_PLUGINS_ETS_HPROF_HEAP_SNAPSHOT_H

#include <utility>

#include "plugins/ets/hprof/string_hashmap.h"
#include "plugins/ets/hprof/heap_profiler.h"
#include "runtime/include/panda_vm.h"

namespace ark::ets::hprof {
using StringKey = uint64_t;
using StringId = uint64_t;
class HeapSnapshot;

// For compatibility with ArkTS 1.1, the CLASS node type is kept as HIDDEN
enum class NodeType { HIDDEN, ARRAY, STRING, OBJECT, SYNTHETIC, DEFAULT = OBJECT };

enum class EdgeType { ELEMENT, PROPERTY, SHORTCUT, WEAK, DEFAULT = PROPERTY };

class Node {
public:
    Node(NodeId id, uint32_t index, std::string *name, NodeType type, size_t size, size_t nativeSize, uint32_t traceId,
         ObjectHeader *object, bool isLive = true)
        : id_(id),
          index_(index),
          name_(name),
          type_(type),
          size_(size),
          nativeSize_(nativeSize),
          traceId_(traceId),
          object_(object),
          isLive_(isLive)
    {
    }
    ~Node() = default;
    Node(const Node &) = default;
    Node &operator=(const Node &) = default;
    Node(Node &&) = default;
    Node &operator=(Node &&) = default;

    static constexpr int NODE_FIELD_COUNT = 8;

    NodeId GetId() const
    {
        return id_;
    }
    void SetIndex(uint32_t index)
    {
        index_ = index;
    }
    uint32_t GetIndex() const
    {
        return index_;
    }
    std::string *GetName() const
    {
        return name_;
    }
    void SetName(std::string *name)
    {
        name_ = name;
    }
    NodeType GetType() const
    {
        return type_;
    }
    void SetType(NodeType type)
    {
        type_ = type;
    }
    size_t GetSelfSize() const
    {
        return size_;
    }
    void SetSelfSize(size_t size)
    {
        size_ = size;
    }
    size_t GetNativeSize() const
    {
        return nativeSize_;
    }
    void SetNativeSize(size_t size)
    {
        nativeSize_ = size;
    }
    size_t GetEdgeCount() const
    {
        return edgeCount_;
    }
    void IncEdgeCount()
    {
        edgeCount_++;
    }
    uint32_t GetStackTraceId() const
    {
        return traceId_;
    }
    ObjectHeader *GetObjectHeader() const
    {
        return object_;
    }
    void SetObjectHeader(ObjectHeader *object)
    {
        object_ = object;
    }
    bool IsLive() const
    {
        return isLive_;
    }
    void SetLive(bool isLive)
    {
        isLive_ = isLive;
    }
    void SetTraceId(uint32_t traceId)
    {
        traceId_ = traceId;
    }

private:
    NodeId id_ {0};  // range from 1
    uint32_t index_ {0};
    std::string *name_ {nullptr};
    NodeType type_ {NodeType::DEFAULT};
    size_t size_ {0};
    size_t nativeSize_ {0};
    size_t edgeCount_ {0};
    uint32_t traceId_ {0};
    ObjectHeader *object_ {nullptr};
    bool isLive_ {true};
};

class Edge {
public:
    Edge(EdgeType type, Node *from, Node *to, std::string *name) : edgeType_(type), from_(from), to_(to), name_(name) {}
    Edge(EdgeType type, Node *from, Node *to, uint32_t index) : edgeType_(type), from_(from), to_(to), index_(index) {}
    ~Edge() = default;
    Edge(const Edge &) = default;
    Edge &operator=(const Edge &) = default;
    Edge(Edge &&) = default;
    Edge &operator=(Edge &&) = default;
    static constexpr int EDGE_FIELD_COUNT = 3;

    EdgeType GetType() const
    {
        return edgeType_;
    }
    const Node *GetFrom() const
    {
        return from_;
    }
    const Node *GetTo() const
    {
        return to_;
    }
    std::string *GetName() const
    {
        ASSERT(GetType() != EdgeType::ELEMENT);
        return name_;
    }
    uint32_t GetIndex() const
    {
        ASSERT(GetType() == EdgeType::ELEMENT);
        return index_;
    }
    void SetName(std::string *name)
    {
        ASSERT(GetType() != EdgeType::ELEMENT);
        name_ = name;
    }
    void UpdateFrom(Node *node)
    {
        from_ = node;
    }
    void UpdateTo(Node *node)
    {
        to_ = node;
    }

private:
    EdgeType edgeType_ {EdgeType::DEFAULT};
    Node *from_ {nullptr};
    Node *to_ {nullptr};
    std::string *name_ {nullptr};
    uint32_t index_ {0};
};

class Reference {
public:
    Reference(std::string name, ObjectHeader *object) : name_(std::move(name)), object_(object) {}
    Reference(uint32_t index, ObjectHeader *object, EdgeType type) : index_(index), object_(object), type_(type) {}
    Reference(std::string name, ObjectHeader *object, EdgeType type)
        : name_(std::move(name)), object_(object), type_(type)
    {
    }

    const std::string &GetName() const
    {
        return name_;
    }
    uint32_t GetIndex() const
    {
        return index_;
    }
    ObjectHeader *GetObject() const
    {
        return object_;
    }
    EdgeType GetType() const
    {
        return type_;
    }

private:
    std::string name_;
    uint32_t index_ {-1U};
    ObjectHeader *object_ {nullptr};
    EdgeType type_ {EdgeType::DEFAULT};
};

class HeapEntryMap {
public:
    HeapEntryMap() = default;
    ~HeapEntryMap() = default;
    NO_MOVE_SEMANTIC(HeapEntryMap);
    NO_COPY_SEMANTIC(HeapEntryMap);

    Node *FindOrInsertNode(Node *node);
    Node *FindAndEraseNode(ObjectHeader *object);
    Node *FindEntry(ObjectHeader *object);
    void InsertEntry(Node *node);

private:
    std::unordered_map<ObjectHeader *, Node *> nodesMap_;
};

class HeapSnapshot {
public:
    HeapSnapshot(EntryIdMap *entryIdMap, StringHashMap *stringTable, const DumpSnapShotOption &option)
        : entryIdMap_(entryIdMap), stringTable_(stringTable), option_(option)
    {
    }
    ~HeapSnapshot() = default;
    NO_COPY_SEMANTIC(HeapSnapshot);
    NO_MOVE_SEMANTIC(HeapSnapshot);

    bool BuildUp();

    size_t GetNodeCount() const
    {
        return nodeCount_;
    }
    size_t GetEdgeCount() const
    {
        return edgeCount_;
    }
    void IncreaseNodeCount()
    {
        ++nodeCount_;
    }
    void IncreaseEdgeCount()
    {
        ++edgeCount_;
    }
    std::list<Node> &GetNodes()
    {
        return nodes_;
    }
    std::list<Edge> &GetEdges()
    {
        return edges_;
    }
    HeapEntryMap &GetEntryMap()
    {
        return entryMap_;
    }
    size_t GetTotalNodeSize() const
    {
        return totalNodesSize_;
    }
    void AccumulateNodeSize(size_t size)
    {
        totalNodesSize_ += size;
    }
    void DecreaseNodeSize(size_t size)
    {
        totalNodesSize_ -= size;
    }
    std::string *GetString(const std::string &str)
    {
        return stringTable_->GetString(str);
    }
    StringHashMap *GetStringTable()
    {
        return stringTable_;
    }

private:
    std::list<Node> nodes_;
    std::list<Edge> edges_;
    uint32_t nodeCount_ {0};
    uint32_t edgeCount_ {0};
    size_t totalNodesSize_ {0};
    HeapEntryMap entryMap_;
    EntryIdMap *entryIdMap_ {nullptr};
    StringHashMap *stringTable_ {nullptr};
    DumpSnapShotOption option_;

    bool Verify();
    Node *GenerateNode(ObjectHeader *object);
    void FillNodes();
    void FillEdges();
    void AddSyntheticRoot();
    Node *GenerateArrayNode(ObjectHeader *object, Class *cls);
    Node *GenerateStringNode(ObjectHeader *object, Class *cls);
    Node *GenerateClassNode(ObjectHeader *object, Class *cls);
    Node *GenerateObjectNode(ObjectHeader *object, Class *cls);
    void DumpForSnapshot(Node *entry, std::vector<Reference> &references);
    void DumpArrayClass(ObjectHeader *object, std::vector<Reference> &references);
    void DumpClassClass(ObjectHeader *object, std::vector<Reference> &references);
    void DumpObjectFields(ObjectHeader *object, std::vector<Reference> &references);
    void DumpReference(ObjectHeader *owner, const Field &field, ObjectHeader *toObject,
                       std::vector<Reference> &references);
};
}  // namespace ark::ets::hprof
#endif  // PANDA_PLUGINS_ETS_HPROF_HEAP_SNAPSHOT_H
