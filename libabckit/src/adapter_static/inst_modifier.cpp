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

#include "inst_modifier.h"
#include "abckit_static.h"

#include "libabckit/src/logger.h"
#include "metadata_inspect_static.h"
#include "name_util.h"
#include "helpers_static.h"
#include "string_util.h"
#include "libarkfile/modifiers.h"

using ark::pandasm::Opcode;

namespace {
using OpcodeList = std::vector<Opcode>;

/**
 * opcodes of using field_id ins
 */
const OpcodeList FIELD_INST_LIST = {Opcode::STSTATIC,
                                    Opcode::STSTATIC_64,
                                    Opcode::STSTATIC_OBJ,
                                    Opcode::STOBJ,
                                    Opcode::STOBJ_64,
                                    Opcode::STOBJ_OBJ,
                                    Opcode::STOBJ_V,
                                    Opcode::STOBJ_V_64,
                                    Opcode::STOBJ_V_OBJ,
                                    Opcode::LDSTATIC,
                                    Opcode::LDSTATIC_64,
                                    Opcode::LDSTATIC_OBJ,
                                    Opcode::LDOBJ,
                                    Opcode::LDOBJ_64,
                                    Opcode::LDOBJ_OBJ,
                                    Opcode::LDOBJ_V,
                                    Opcode::LDOBJ_V_64,
                                    Opcode::LDOBJ_V_OBJ,
                                    Opcode::ETS_LDOBJ_NAME_OBJ,
                                    Opcode::ETS_LDOBJ_NAME,
                                    Opcode::ETS_LDOBJ_NAME_64,
                                    Opcode::ETS_STOBJ_NAME,
                                    Opcode::ETS_STOBJ_NAME_64,
                                    Opcode::ETS_STOBJ_NAME_OBJ};

/**
 * opcodes of using type_id ins
 */
const OpcodeList CLASS_INST_LIST = {
    Opcode::NEWOBJ, Opcode::NEWARR, Opcode::ISINSTANCE, Opcode::CHECKCAST, Opcode::CHECKCAST_NONNULL, Opcode::LDA_TYPE};

/**
 * opcodes of using method_id ins
 */
const OpcodeList METHOD_INST_LIST = {
    Opcode::INITOBJ,
    Opcode::INITOBJ_SHORT,
    Opcode::INITOBJ_RANGE,
    Opcode::CALL,
    Opcode::CALL_SHORT,
    Opcode::CALL_RANGE,
    Opcode::CALL_ACC,
    Opcode::CALL_ACC_SHORT,
    Opcode::CALL_VIRT,
    Opcode::CALL_VIRT_SHORT,
    Opcode::CALL_VIRT_RANGE,
    Opcode::CALL_VIRT_ACC,
    Opcode::CALL_VIRT_ACC_SHORT,
};

/**
 * check whether ins is in the opcode list
 */
bool InOpcodeList(const ark::pandasm::Ins &ins, const OpcodeList &list)
{
    return std::any_of(list.begin(), list.end(), [&](const auto &elem) { return elem == ins.opcode; });
}

constexpr auto ARRAY_SUFFIX = "[]";
constexpr size_t ARRAY_SUFFIX_LEN = 2;
constexpr size_t RESERVE_CAPACITY_FACTOR = 2;
constexpr auto UNION_PREFIX = "{U";
constexpr size_t UNION_PREFIX_LEN = 2;
constexpr auto UNION_SUFFIX = "}";
constexpr size_t UNION_SUFFIX_LEN = 1;
constexpr size_t UNION_PREFIX_SUFFIX_LEN = UNION_PREFIX_LEN + UNION_SUFFIX_LEN;
constexpr auto UNION_DELIMITER = ',';

bool IsUnion(const std::string &name)
{
    return name.rfind(UNION_PREFIX) == 0;
}

bool IsArray(const std::string &name)
{
    if (name.size() < ARRAY_SUFFIX_LEN) {
        return false;
    }
    return name.compare(name.length() - ARRAY_SUFFIX_LEN, ARRAY_SUFFIX_LEN, ARRAY_SUFFIX) == 0;
}

std::vector<std::string> ParseUnionTypes(const std::string &input)
{
    std::vector<std::string> types;

    std::string content = input.substr(UNION_PREFIX_LEN, input.length() - UNION_PREFIX_SUFFIX_LEN);

    std::istringstream iss(content);
    std::string type;
    while (std::getline(iss, type, UNION_DELIMITER)) {
        if (!type.empty()) {
            types.push_back(type);
        }
    }

    return types;
}

std::string JoinUnionTypes(const std::vector<std::string> &types)
{
    std::ostringstream oss;
    oss << UNION_PREFIX;

    for (size_t i = 0; i < types.size(); ++i) {
        if (i > 0) {
            oss << UNION_DELIMITER;
        }
        oss << types[i];
    }

    oss << UNION_SUFFIX;
    return oss.str();
}

ark::pandasm::Record *GetClassRecord(std::variant<AbckitCoreClass *, AbckitCoreInterface *, AbckitCoreEnum *> instance)
{
    return std::visit(
        [&](auto *object) {
            if (object == nullptr) {
                return static_cast<ark::pandasm::Record *>(nullptr);
            }
            // Check if this is an AbckitCoreClass and handle impl variant safely
            if constexpr (std::is_same_v<std::decay_t<decltype(object)>, AbckitCoreClass *>) {
                // Check if the impl variant contains a valid AbckitArktsClass
                if (std::holds_alternative<std::unique_ptr<AbckitArktsClass>>(object->impl)) {
                    auto arktsImpl = std::get<std::unique_ptr<AbckitArktsClass>>(object->impl).get();
                    if (arktsImpl != nullptr) {
                        return arktsImpl->impl.GetStaticClass();
                    }
                }
                return static_cast<ark::pandasm::Record *>(nullptr);
            } else {
                // For AbckitCoreInterface or AbckitCoreEnum, use the original logic
                return object->GetArkTSImpl()->impl.GetStaticClass();
            }
        },
        instance);
}

std::string GetClassRecordName(std::variant<AbckitCoreClass *, AbckitCoreInterface *, AbckitCoreEnum *> instance)
{
    return std::visit(
        [&](auto *object) {
            if (object == nullptr) {
                return std::string();
            }
            // Check if this is an AbckitCoreClass and handle impl variant safely
            if constexpr (std::is_same_v<std::decay_t<decltype(object)>, AbckitCoreClass *>) {
                // Check if the impl variant contains a valid AbckitArktsClass
                if (std::holds_alternative<std::unique_ptr<AbckitArktsClass>>(object->impl)) {
                    auto arktsImpl = std::get<std::unique_ptr<AbckitArktsClass>>(object->impl).get();
                    if (arktsImpl != nullptr) {
                        return arktsImpl->impl.GetStaticClass()->name;
                    }
                }
                return std::string();
            } else {
                // For AbckitCoreInterface or AbckitCoreEnum, use the original logic
                return object->GetArkTSImpl()->impl.GetStaticClass()->name;
            }
        },
        instance);
}

size_t GetElementNameLength(const std::string &name)
{
    size_t end = name.size();
    while (end >= ARRAY_SUFFIX_LEN && name.compare(end - ARRAY_SUFFIX_LEN, ARRAY_SUFFIX_LEN, ARRAY_SUFFIX) == 0) {
        end -= ARRAY_SUFFIX_LEN;
    }
    return end;
}

// AssignObjectLiteral detaches implicit classes from nameToClass. Resolve their old instruction
// names through the literal index, including array elements and union components.
std::string GetReferencedTypeName(AbckitFile *file, const std::string &name)
{
    const auto end = GetElementNameLength(name);
    const auto base = name.substr(0, end);
    const auto suffix = name.substr(end);
    if (auto *literal = libabckit::FindObjectLiteralStatic(file, base); literal != nullptr) {
        return GetClassRecordName(literal) + suffix;
    }
    if (end != name.size()) {
        const auto &records = file->GetStaticProgram()->recordTable;
        if (auto it = records.find(base); it != records.end()) {
            return it->second.name + suffix;
        }
    }
    const auto it = file->nameToClass.find(base);
    return it == file->nameToClass.end() ? name : GetClassRecordName(it->second) + suffix;
}

std::string GetUnionTypeNewName(AbckitFile *file, const std::string &oldName)
{
    const auto end = GetElementNameLength(oldName);
    auto types = ParseUnionTypes(oldName.substr(0, end));
    if (types.empty()) {
        return oldName;
    }
    for (auto &type : types) {
        type = GetReferencedTypeName(file, type);
    }
    return JoinUnionTypes(types) + oldName.substr(end);
}
}  // namespace

void libabckit::InstModifier::EnumerateInst(const std::function<void(ark::pandasm::Ins &ins)> &visitor) const
{
    LIBABCKIT_LOG_FUNC;

    for (auto &[funcName, function] : this->file_->nameToFunctionStatic) {
        LIBABCKIT_LOG(DEBUG) << "Enumerate function inst for:" << funcName << std::endl;
        for (auto &ins : function->GetArkTSImpl()->GetStaticImpl()->ins) {
            visitor(ins);
        }
    }

    for (auto &[funcName, function] : this->file_->nameToFunctionInstance) {
        LIBABCKIT_LOG(DEBUG) << "Enumerate function inst for:" << funcName << std::endl;
        for (auto &ins : function->GetArkTSImpl()->GetStaticImpl()->ins) {
            visitor(ins);
        }
    }
}

static void ProcessFunctionMap(const std::unordered_map<std::string, AbckitCoreFunction *> &functionMap,
                               std::unordered_map<ark::pandasm::Function *, AbckitCoreFunction *> &pandasmToFunction)
{
    for (const auto &[name, func] : functionMap) {
        if (func == nullptr) {
            continue;
        }
        auto *impl = func->GetArkTSImpl();
        if (impl == nullptr) {
            continue;
        }
        ark::pandasm::Function *pandasmFunc = impl->GetStaticImpl();
        if (pandasmFunc != nullptr) {
            pandasmToFunction[pandasmFunc] = func;
        }
    }
}

void libabckit::InstModifier::EnsurePandasmToFunctionIndex() const
{
    if (!pandasmToFunction_.empty()) {
        return;
    }
    ProcessFunctionMap(this->file_->nameToFunctionStatic, pandasmToFunction_);
    ProcessFunctionMap(this->file_->nameToFunctionInstance, pandasmToFunction_);
}

AbckitCoreFunction *libabckit::InstModifier::GetFunction(const std::string &name) const
{
    auto itStatic = this->file_->nameToFunctionStatic.find(name);
    if (itStatic != this->file_->nameToFunctionStatic.end()) {
        return itStatic->second;
    }
    auto itInstance = this->file_->nameToFunctionInstance.find(name);
    if (itInstance != this->file_->nameToFunctionInstance.end()) {
        return itInstance->second;
    }
    return nullptr;
}

void libabckit::InstModifier::ModifyInstFunction(ark::pandasm::Ins &ins) const
{
    if (!ins.HasFlag(ark::pandasm::STATIC_METHOD_ID) && !ins.HasFlag(ark::pandasm::METHOD_ID) &&
        !InOpcodeList(ins, METHOD_INST_LIST)) {
        return;
    }

    LIBABCKIT_LOG_FUNC;

    auto oldName = ins.GetID(0);
    auto function = this->GetFunction(oldName);
    if (oldName.find("%%union_prop") != std::string::npos) {
        return;
    }

    // If GetFunction fails, the function may have been renamed (nameToFunction key is newName)
    // while the instruction still holds oldName, and functionTable may still have oldName as key.
    // Resolve via reverse index pandasm::Function* -> AbckitCoreFunction* to avoid O(N) scan.
    if (function == nullptr) {
        const auto prog = this->file_->GetStaticProgram();
        ark::pandasm::Function *pandasmFunc = nullptr;
        auto staticIt = prog->functionStaticTable.find(oldName);
        if (staticIt != prog->functionStaticTable.end()) {
            pandasmFunc = &staticIt->second;
        } else {
            auto instanceIt = prog->functionInstanceTable.find(oldName);
            if (instanceIt != prog->functionInstanceTable.end()) {
                pandasmFunc = &instanceIt->second;
            }
        }
        if (pandasmFunc != nullptr) {
            EnsurePandasmToFunctionIndex();
            auto it = pandasmToFunction_.find(pandasmFunc);
            if (it != pandasmToFunction_.end()) {
                function = it->second;
            }
        }
    }

    if (function == nullptr) {
        return;
    }

    if (FunctionIsExternalStatic(function)) {  // ignore external function
        return;
    }

    const auto newName = NameUtil::GetFullName(function);
    if (oldName == newName) {
        return;
    }

    LIBABCKIT_LOG(DEBUG) << "ins old function: " << oldName << std::endl;
    LIBABCKIT_LOG(DEBUG) << "ins new function: " << newName << std::endl;

    ins.SetID(0, newName);
}

void libabckit::InstModifier::ModifyInstField(ark::pandasm::Ins &ins) const
{
    if (!InOpcodeList(ins, FIELD_INST_LIST)) {
        return;
    }

    LIBABCKIT_LOG_FUNC;

    const auto oldName = ins.GetID(0);
    const auto funcName = StringUtil::GetFuncNameWithSquareBrackets(__func__);

    auto range = this->file_->nameToField.equal_range(oldName);
    if (range.first == range.second) {
        return;
    }

    // When a class declares a static and an instance field with the same simple name,
    // nameToField holds two entries under the same fully-qualified key.
    const bool insIsStatic = ins.HasFlag(ark::pandasm::InstFlags::STATIC_FIELD_ID);
    auto chosen = range.first;
    for (auto it = range.first; it != range.second; ++it) {
        bool matched = std::visit(
                           [](auto *object) -> bool {
                               if (object == nullptr) {
                                   return false;
                               }
                               auto *fieldImpl = object->GetArkTSImpl()->GetStaticImpl();
                               if (fieldImpl == nullptr || fieldImpl->metadata == nullptr) {
                                   return false;
                               }
                               return (fieldImpl->metadata->GetAccessFlags() & ark::ACC_STATIC) != 0;
                           },
                           it->second) == insIsStatic;
        if (matched) {
            chosen = it;
            break;
        }
    }

    std::visit(
        [&](auto *object) {
            const auto newName =
                object->GetOwnerStaticImpl()->name + "." + object->GetArkTSImpl()->GetStaticImpl()->name;
            if (oldName == newName) {
                return;
            }

            LIBABCKIT_LOG_NO_FUNC(DEBUG) << funcName << "ins old fieldName: " << oldName << std::endl;
            LIBABCKIT_LOG_NO_FUNC(DEBUG) << funcName << "ins new fieldName: " << newName << std::endl;

            ins.SetID(0, newName);
        },
        chosen->second);
}

void libabckit::InstModifier::ModifyInstClass(ark::pandasm::Ins &ins) const
{
    if (!InOpcodeList(ins, CLASS_INST_LIST)) {
        return;
    }
    LIBABCKIT_LOG_FUNC;

    const std::string oldName = ins.GetID(0);
    const auto prog = this->file_->GetStaticProgram();
    auto rewriteRecordTableKey = [prog](const std::string &oldKey, const std::string &newKey) {
        if (oldKey == newKey) {
            return;
        }
        auto oldIt = prog->recordTable.find(oldKey);
        if (oldIt == prog->recordTable.end()) {
            return;
        }
        if (prog->recordTable.find(newKey) != prog->recordTable.end()) {
            return;
        }
        auto entry = prog->recordTable.extract(oldKey);
        entry.key() = newKey;
        entry.mapped().name = newKey;
        prog->recordTable.insert(std::move(entry));
    };

    // Union types (including union arrays such as "{U...}[]"). The full union
    // string is not always registered in file_->nameToClass, but its component
    // classes are. Always recompute the new name from components.
    if (IsUnion(oldName)) {
        const std::string newName = GetUnionTypeNewName(this->file_, oldName);
        if (newName.empty() || newName == oldName) {
            return;
        }
        rewriteRecordTableKey(oldName, newName);
        LIBABCKIT_LOG(DEBUG) << "ins old className: " << oldName << std::endl;
        LIBABCKIT_LOG(DEBUG) << "ins new className: " << newName << std::endl;
        ins.SetID(0, newName);
        return;
    }

    if (IsArray(oldName)) {
        const std::string newName = GetReferencedTypeName(this->file_, oldName);
        if (newName.empty() || newName == oldName) {
            return;
        }
        rewriteRecordTableKey(oldName, newName);
        LIBABCKIT_LOG(DEBUG) << "ins old className: " << oldName << std::endl;
        LIBABCKIT_LOG(DEBUG) << "ins new className: " << newName << std::endl;
        ins.SetID(0, newName);
        return;
    }

    // Simple class / interface / enum names.
    const auto it = this->file_->nameToClass.find(oldName);
    if (it == this->file_->nameToClass.end()) {
        if (auto *literal = FindObjectLiteralStatic(file_, oldName); literal != nullptr) {
            ins.SetID(0, GetClassRecordName(literal));
            return;
        }
        // ETSGLOBAL module remapping fallback (only valid for simple names).
        auto lastDotPos = oldName.rfind('.');
        if (lastDotPos == std::string::npos) {
            return;
        }
        const std::string suffix = oldName.substr(lastDotPos + 1);
        if (suffix != "ETSGLOBAL") {
            return;
        }

        const std::string moduleName = oldName.substr(0, lastDotPos);

        // Try local modules first
        auto localModIt = this->file_->localModules.find(moduleName);
        if (localModIt != this->file_->localModules.end()) {
            const std::string newModuleName = localModIt->second->moduleName->impl.data();
            if (moduleName != newModuleName) {
                ins.SetID(0, newModuleName + "." + suffix);
            }
            return;
        }

        // Try external modules
        auto externalModIt = this->file_->externalModules.find(moduleName);
        if (externalModIt != this->file_->externalModules.end()) {
            const std::string newModuleName = externalModIt->second->moduleName->impl.data();
            if (moduleName != newModuleName) {
                ins.SetID(0, newModuleName + "." + suffix);
            }
            return;
        }
        return;
    }

    const std::string newName = GetClassRecordName(it->second);
    if (newName.empty() || newName == oldName) {
        return;
    }
    LIBABCKIT_LOG(DEBUG) << "ins old className: " << oldName << std::endl;
    LIBABCKIT_LOG(DEBUG) << "ins new className: " << newName << std::endl;
    ins.SetID(0, newName);
}

void libabckit::InstModifier::RefreshFunctions(std::unordered_map<std::string, AbckitCoreFunction *> &nameToFunction)
{
    LIBABCKIT_LOG_FUNC;

    // Reserve space to prevent rehash during iteration which would invalidate iterators
    nameToFunction.reserve(nameToFunction.size() * RESERVE_CAPACITY_FACTOR);

    for (auto it = nameToFunction.begin(); it != nameToFunction.end();) {
        auto name = GetMangleFuncName(it->second);
        if (name != it->first) {
            LIBABCKIT_LOG(DEBUG) << "refresh file nameToFunction: " << it->first << " --> " << name << std::endl;
            auto node = nameToFunction.extract(it++);
            node.key() = name;
            nameToFunction.insert(std::move(node));
        } else {
            ++it;
        }
    }
}

void libabckit::InstModifier::RefreshFields()
{
    LIBABCKIT_LOG_FUNC;
    const auto funcName = StringUtil::GetFuncNameWithSquareBrackets(__func__);
    for (auto it = this->file_->nameToField.begin(); it != this->file_->nameToField.end();) {
        std::visit(
            [&](auto *object) {
                const auto name =
                    object->GetOwnerStaticImpl()->name + "." + object->GetArkTSImpl()->GetStaticImpl()->name;
                if (name != it->first) {
                    LIBABCKIT_LOG_NO_FUNC(DEBUG)
                        << funcName << "refresh file nameToField: " << it->first << " --> " << name << std::endl;
                    auto node = this->file_->nameToField.extract(it++);
                    node.key() = name;
                    this->file_->nameToField.insert(std::move(node));
                } else {
                    ++it;
                }
            },
            it->second);
    }
}

void libabckit::InstModifier::RefreshClasses()
{
    LIBABCKIT_LOG_FUNC;

    // Phase 1: Collect all updates (to avoid iterator invalidation)
    struct Update {
        std::string oldKey;
        std::string newKey;
    };
    std::vector<Update> updates;

    for (const auto &[name, value] : this->file_->nameToClass) {
        const bool isUnion = IsUnion(name);
        const bool isArray = IsArray(name);
        // Composite records still need reindexing when an element is an implicit class.
        if (!isUnion && !isArray &&
            (name.find("%%partial-") != std::string::npos || name.find("$ObjectLiteral") != std::string::npos)) {
            continue;
        }

        std::string newName;
        if (isUnion) {
            // Union wrappers can share a short name. Use the exact key moved by ModifyInstClass.
            if (file_->GetStaticProgram()->recordTable.count(name) == 0) {
                newName = GetUnionTypeNewName(file_, name);
            }
        } else if (isArray) {
            newName = GetReferencedTypeName(file_, name);
        } else if (const auto *record = GetClassRecord(value); record != nullptr) {
            newName = record->name;
        }

        if (!newName.empty() && newName != name) {
            updates.push_back({name, newName});
        }
    }

    for (const auto &update : updates) {
        auto node = this->file_->nameToClass.extract(update.oldKey);
        if (!node.empty()) {
            node.key() = update.newKey;
            this->file_->nameToClass.insert(std::move(node));
        }
    }
}

void libabckit::InstModifier::Modify()
{
    LIBABCKIT_LOG_FUNC;

    ASSERT(this->file_ != nullptr);

    this->EnumerateInst([this](ark::pandasm::Ins &ins) {
        this->ModifyInstFunction(ins);
        this->ModifyInstField(ins);
        this->ModifyInstClass(ins);
    });

    RefreshFunctions(this->file_->nameToFunctionStatic);
    RefreshFunctions(this->file_->nameToFunctionInstance);

    this->RefreshFields();
    this->RefreshClasses();
    RefreshObjectLiteralNamesStatic(file_);
}
