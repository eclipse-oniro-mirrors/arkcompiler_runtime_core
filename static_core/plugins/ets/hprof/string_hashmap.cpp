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

#include "plugins/ets/hprof/string_hashmap.h"

namespace ark::ets::hprof {
std::string *StringHashMap::FindOrInsertString(const std::string &str)
{
    StringKey key = GenerateStringKey(str);
    auto it = hashmap_.find(key);
    if (it != hashmap_.end()) {
        return it->second.get();
    }
    index_++;
    auto newStr = std::make_unique<std::string>(str);
    std::string *strPtr = newStr.get();
    hashmap_.emplace(key, std::move(newStr));
    orderedKey_.emplace_back(key);
    indexMap_.emplace(key, index_);
    return strPtr;
}

StringId StringHashMap::GetStringId(std::string *str) const
{
    auto it = indexMap_.find(GenerateStringKey(*str));
    return it != indexMap_.end() ? it->second : 1;  // 1 is invalid
}

std::string *StringHashMap::GetStringByKey(StringKey key) const
{
    auto it = hashmap_.find(key);
    if (it != hashmap_.end()) {
        return it->second.get();
    }
    return nullptr;
}

std::pair<uint64_t, std::string *> StringHashMap::GetStringAndIdPair(StringKey key) const
{
    auto it = hashmap_.find(key);
    if (it != hashmap_.end()) {
        return {indexMap_.at(key), it->second.get()};
    }
    return {1, nullptr};  // 1 is invalid
}

StringId StringHashMap::InsertStrAndGetStringId(const std::string &str)
{
    StringKey key = GenerateStringKey(str);
    auto it = indexMap_.find(key);
    if (it != indexMap_.end()) {
        return it->second;
    }
    index_++;
    auto newStr = std::make_unique<std::string>(str);
    hashmap_.emplace(key, std::move(newStr));
    orderedKey_.emplace_back(key);
    indexMap_.emplace(key, index_);
    return index_;
}

StringKey StringHashMap::GenerateStringKey(const std::string &str) const
{
    return std::hash<std::string> {}(str);
}

std::string *StringHashMap::GetString(const std::string &str)
{
    return FindOrInsertString(str);
}
}  // namespace ark::ets::hprof
