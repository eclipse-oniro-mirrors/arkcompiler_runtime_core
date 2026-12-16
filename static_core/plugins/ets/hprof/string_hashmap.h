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

#ifndef PANDA_PLUGINS_ETS_HPROF_STRING_HASHMAP_H
#define PANDA_PLUGINS_ETS_HPROF_STRING_HASHMAP_H

#include "runtime/include/panda_vm.h"

namespace ark::ets::hprof {
using StringKey = uint64_t;
using StringId = uint64_t;

class StringHashMap {
public:
    StringHashMap() = default;
    ~StringHashMap() = default;
    NO_MOVE_SEMANTIC(StringHashMap);
    NO_COPY_SEMANTIC(StringHashMap);

    StringId GetStringId(std::string *str) const;
    const std::list<StringKey> &GetOrderedKeyStorage() const
    {
        return orderedKey_;
    }
    std::string *GetStringByKey(StringKey key) const;
    std::pair<uint64_t, std::string *> GetStringAndIdPair(StringKey key) const;
    StringId InsertStrAndGetStringId(const std::string &str);
    size_t GetCapacity() const
    {
        ASSERT(orderedKey_.size() == hashmap_.size());
        return orderedKey_.size();
    }
    std::string *GetString(const std::string &str);
    void Clear()
    {
        orderedKey_.clear();
        indexMap_.clear();
        hashmap_.clear();
        index_ = LAST_RESERVED_ID;
    }

private:
    StringKey GenerateStringKey(const std::string &str) const;
    std::string *FindOrInsertString(const std::string &str);

    static constexpr size_t LAST_RESERVED_ID = 2;  // The first three entries are emitted by the serializer.

    std::list<StringKey> orderedKey_;  // Used for Serialize Order
    size_t index_ {LAST_RESERVED_ID};
    std::unordered_map<StringKey, StringId> indexMap_;
    std::unordered_map<StringKey, std::unique_ptr<std::string>> hashmap_;
};
}  // namespace ark::ets::hprof
#endif  // PANDA_PLUGINS_ETS_HPROF_STRING_HASHMAP_H
