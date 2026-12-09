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

#include "plugins/ets/hprof/heap_snapshot.h"
#include "plugins/ets/runtime/tooling/pt_ets_extension.h"
#include "runtime/mem/gc/gc_root.h"
#include "runtime/mem/refstorage/global_object_storage.h"

namespace ark::ets::hprof {
using VisitGCRootFlags = mem::VisitGCRootFlags;
using GCRoot = mem::GCRoot;
using RootType = mem::RootType;
using Type = panda_file::Type;

void VisitVmRoots(const GCRootVisitor &visitor, PandaVM *vm)
{
    mem::RootManager<EtsLanguageConfig> rootManager(vm);
    rootManager.VisitNonHeapRoots(visitor, VisitGCRootFlags::ACCESS_ROOT_ALL);
    vm->VisitStringTable(visitor, VisitGCRootFlags::ACCESS_ROOT_ALL);
}

Node *HeapEntryMap::FindOrInsertNode(Node *node)
{
    ASSERT(node != nullptr);
    const auto it = nodesMap_.find(node->GetObjectHeader());
    if (it != nodesMap_.end()) {
        return it->second;
    }
    InsertEntry(node);
    return node;
}

Node *HeapEntryMap::FindAndEraseNode(ObjectHeader *object)
{
    const auto it = nodesMap_.find(object);
    if (it != nodesMap_.end()) {
        Node *node = it->second;
        nodesMap_.erase(it);
        return node;
    }
    return nullptr;
}

Node *HeapEntryMap::FindEntry(ObjectHeader *object)
{
    const auto it = nodesMap_.find(object);
    return it != nodesMap_.end() ? it->second : nullptr;
}

void HeapEntryMap::InsertEntry(Node *node)
{
    nodesMap_.emplace(node->GetObjectHeader(), node);
}

bool HeapSnapshot::BuildUp()
{
    FillNodes();
    FillEdges();
    AddSyntheticRoot();
    return Verify();
}

bool HeapSnapshot::Verify()
{
    ASSERT(nodeCount_ == nodes_.size());
    ASSERT(edgeCount_ == edges_.size());
    GetString(std::string("HeapVerify:").append(std::to_string(totalNodesSize_)));
    return (edgeCount_ > nodeCount_) && (totalNodesSize_ > 0);
}

Node *HeapSnapshot::GenerateNode(ObjectHeader *object)
{
    if (object == nullptr) {
        return nullptr;
    }

    Node *node = entryMap_.FindEntry(object);
    if (node != nullptr) {
        node->SetLive(true);
        return node;
    }

    auto cls = object->ClassAddr<Class>();
    ASSERT(!cls->IsDynamicClass());

    if (cls->IsArrayClass()) {
        return GenerateArrayNode(object, cls);
    }
    if (cls->IsStringClass()) {
        return GenerateStringNode(object, cls);
    }
    if (cls->IsClassClass()) {
        return GenerateClassNode(object, cls);
    }
    return GenerateObjectNode(object, cls);
}

void HeapSnapshot::FillNodes()
{
    LOG(INFO, DFX) << "HeapSnapshot::FillNodes";
    auto visitor = [this](const GCRoot &gcRoot) {
        ObjectHeader *rootObject = gcRoot.GetObjectHeader();
        GenerateNode(rootObject);
    };
    PandaVM *vm = ManagedThread::GetCurrent()->GetVM();
    VisitVmRoots(visitor, vm);
}

void HeapSnapshot::FillEdges()
{
    LOG(INFO, DFX) << "HeapSnapshot::FillEdges";
    auto iter = nodes_.begin();
    size_t count = 0;
    while (count++ < nodeCount_) {
        Node *entryFrom = &(*iter);
        std::vector<Reference> references;
        DumpForSnapshot(entryFrom, references);
        for (auto const &it : references) {
            ObjectHeader *toObject = it.GetObject();
            Node *entryTo = entryMap_.FindEntry(toObject);
            if (entryTo == nullptr) {
                entryTo = GenerateNode(toObject);
            }
            if (entryTo != nullptr) {
                it.GetType() == EdgeType::ELEMENT
                    ? edges_.emplace_back(EdgeType::ELEMENT, entryFrom, entryTo, it.GetIndex())
                    : edges_.emplace_back(it.GetType(), entryFrom, entryTo, GetString(it.GetName()));
                IncreaseEdgeCount();
                entryFrom->IncEdgeCount();
            }
        }
        ++iter;
    }
}

void HeapSnapshot::AddSyntheticRoot()
{
    LOG(INFO, DFX) << "HeapSnapshot::AddSyntheticRoot";
    nodes_.emplace(nodes_.begin(),
                   Node(1, nodeCount_++, GetString("SyntheticRoot"), NodeType::SYNTHETIC, 0, 0, 0, nullptr));
    Node *syntheticRoot = &nodes_.front();
    std::unordered_set<ObjectHeader *> roots;
    std::vector<Edge> rootEdges;

    auto visitor = [this, &roots, &rootEdges, &syntheticRoot](const GCRoot &gcRoot) {
        ObjectHeader *rootObject = gcRoot.GetObjectHeader();
        Node *rootNode = entryMap_.FindEntry(rootObject);
        if (rootNode != nullptr) {
            if (roots.insert(rootObject).second) {
                rootEdges.emplace_back(EdgeType::SHORTCUT, syntheticRoot, rootNode, GetString("-subroot-"));
                syntheticRoot->IncEdgeCount();
            }
        }
    };
    PandaVM *vm = ManagedThread::GetCurrent()->GetVM();
    VisitVmRoots(visitor, vm);

    edges_.insert(edges_.begin(), rootEdges.begin(), rootEdges.end());
    edgeCount_ += rootEdges.size();
    uint32_t reindex = 0;
    for (auto &node : nodes_) {
        node.SetIndex(reindex++);
    }
}

Node *HeapSnapshot::GenerateArrayNode(ObjectHeader *object, Class *cls)
{
    auto array = coretypes::Array::Cast(object);
    auto [idExist, nodeId] = entryIdMap_->FindId(object);
    uint32_t selfSize = object->ObjectSize<LangTypeT::LANG_TYPE_STATIC>(cls);
    std::string nodeName = "Array[" + std::to_string(array->GetLength()) + "]";
    nodes_.emplace_back(nodeId, nodeCount_++, GetString(nodeName), NodeType::ARRAY, selfSize, 0, 0, object, true);
    if (!idExist) {
        entryIdMap_->InsertId(object, nodeId);
    }
    Node *node = &nodes_.back();
    entryMap_.InsertEntry(node);
    AccumulateNodeSize(node->GetSelfSize());
    return node;
}

Node *HeapSnapshot::GenerateStringNode(ObjectHeader *object, Class *cls)
{
    auto *strObject = static_cast<coretypes::String *>(object);
    const size_t length = strObject->GetUtf8Length();
    std::string content(length, '\0');
    if (length > 0) {
        const size_t copied = strObject->CopyDataRegionUtf8(reinterpret_cast<uint8_t *>(content.data()), 0,
                                                            strObject->GetLength(), length);
        content.resize(copied);
    }
    auto [idExist, nodeId] = entryIdMap_->FindId(object);
    uint32_t selfSize = object->ObjectSize<LangTypeT::LANG_TYPE_STATIC>(cls);
    nodes_.emplace_back(nodeId, nodeCount_++, GetString(content), NodeType::STRING, selfSize, 0, 0, object, true);
    if (!idExist) {
        entryIdMap_->InsertId(object, nodeId);
    }
    Node *node = &nodes_.back();
    entryMap_.InsertEntry(node);
    AccumulateNodeSize(node->GetSelfSize());
    return node;
}

Node *HeapSnapshot::GenerateClassNode(ObjectHeader *object, Class *cls)
{
    auto runtimeCls = Class::FromClassObject(object);
    auto [idExist, nodeId] = entryIdMap_->FindId(object);
    uint32_t selfSize = object->ObjectSize<LangTypeT::LANG_TYPE_STATIC>(cls);
    nodes_.emplace_back(nodeId, nodeCount_++, GetString(runtimeCls->GetName()), NodeType::HIDDEN, selfSize, 0, 0,
                        object, true);
    if (!idExist) {
        entryIdMap_->InsertId(object, nodeId);
    }
    Node *node = &nodes_.back();
    entryMap_.InsertEntry(node);
    AccumulateNodeSize(node->GetSelfSize());
    return node;
}

Node *HeapSnapshot::GenerateObjectNode(ObjectHeader *object, Class *cls)
{
    auto [idExist, nodeId] = entryIdMap_->FindId(object);
    uint32_t selfSize = object->ObjectSize<LangTypeT::LANG_TYPE_STATIC>(cls);
    nodes_.emplace_back(nodeId, nodeCount_++, GetString(cls->GetName()), NodeType::OBJECT, selfSize, 0, 0, object,
                        true);
    if (!idExist) {
        entryIdMap_->InsertId(object, nodeId);
    }
    Node *node = &nodes_.back();
    entryMap_.InsertEntry(node);
    AccumulateNodeSize(node->GetSelfSize());
    return node;
}

void HeapSnapshot::DumpForSnapshot(Node *entry, std::vector<Reference> &references)
{
    NodeType type = entry->GetType();
    ObjectHeader *object = entry->GetObjectHeader();
    ASSERT(object != nullptr);
    switch (type) {
        case NodeType::ARRAY:
            DumpArrayClass(object, references);
            break;
        case NodeType::HIDDEN:
            DumpClassClass(object, references);
            break;
        case NodeType::OBJECT:
        case NodeType::STRING:
            DumpObjectFields(object, references);
            break;
        default:
            break;
    }
}

void HeapSnapshot::DumpArrayClass(ObjectHeader *object, std::vector<Reference> &references)
{
    auto *cls = object->ClassAddr<Class>();
    ASSERT(cls != nullptr);
    if (cls->IsObjectArrayClass()) {
        auto array = coretypes::Array::Cast(object);
        for (ArraySizeT arrIndex = 0; arrIndex < array->GetLength(); ++arrIndex) {
            auto offset = arrIndex * cls->GetComponentSize();
            ObjectHeader *toObject = array->GetObject(offset);
            references.emplace_back(arrIndex, toObject, EdgeType::ELEMENT);
        }
    }
}

void HeapSnapshot::DumpClassClass(ObjectHeader *object, std::vector<Reference> &references)
{
    auto runtimeCls = Class::FromClassObject(object);
    ASSERT(runtimeCls != nullptr);
    if (!runtimeCls->IsInitializing() && !runtimeCls->IsInitialized()) {
        return;
    }
    for (auto &field : runtimeCls->GetStaticFields()) {
        Type::TypeId typeId = field.GetTypeId();
        if (typeId == Type::TypeId::REFERENCE) {
            ObjectHeader *toObject = runtimeCls->GetFieldObject(field.GetOffset());
            DumpReference(object, field, toObject, references);
        }
    }
}

void HeapSnapshot::DumpObjectFields(ObjectHeader *object, std::vector<Reference> &references)
{
    auto *cls = object->ClassAddr<Class>();
    ASSERT(cls != nullptr);
    do {
        for (Field &field : cls->GetInstanceFields()) {
            Type::TypeId typeId = field.GetTypeId();
            if (typeId == Type::TypeId::REFERENCE) {
                ObjectHeader *toObject = object->GetFieldObject(field.GetOffset());
                DumpReference(object, field, toObject, references);
            }
        }
        cls = cls->GetBase();
    } while (cls != nullptr);
}

void HeapSnapshot::DumpReference(ObjectHeader *owner, const Field &field, ObjectHeader *toObject,
                                 std::vector<Reference> &references)
{
    if (toObject == nullptr) {
        return;
    }

    bool isWeak = PtEtsExtension().IsWeakReferentField(owner, field);
    auto edgeType = isWeak ? EdgeType::WEAK : EdgeType::PROPERTY;
    references.emplace_back(mem::GetFieldName(field), toObject, edgeType);
}
}  // namespace ark::ets::hprof
