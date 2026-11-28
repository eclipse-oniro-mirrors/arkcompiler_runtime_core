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

#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>

#include "abc2program_compiler.h"
#include "configs/guard_context.h"
#include "obfuscate/program.h"
#include "os/thread.h"
#include "util/file_util.h"
#include "utils/json_builder.h"

using namespace testing::ext;

namespace panda::guard {
namespace {
constexpr char LOCAL_ABC[] = PANDA_GUARD_MODULE_ABC_DIR "module_references_local.abc";
constexpr char EXTENDED_ABC[] = PANDA_GUARD_MODULE_ABC_DIR "module_references_extended.abc";
constexpr char EXTERNAL_ABC[] = PANDA_GUARD_MODULE_ABC_DIR "module_references_external.abc";
constexpr char ENTRY[] = "&library/entry&1.0.0";
constexpr char PROVIDER[] = "&library/provider&1.0.0";
constexpr char BRIDGE[] = "&library/bridge&1.0.0";
constexpr char KEPT[] = "&stable/kept&1.0.0";
constexpr char ADDED[] = "&library/added&1.0.0";
constexpr char EXTERNAL[] = "&library/external&1.0.0";
constexpr char ABSENT[] = "&external/absent&1.0.0";
constexpr char URL_PREFIX[] = "@normalized:N&&";
constexpr char TARGET_API[] = "26.1.0";

struct Rules {
    bool renameFiles = true;
    bool renameExports = true;
    bool keepRecord = false;
    bool keepPackage = false;
};

void AddObfuscationRules(JsonObjectBuilder &rules, const Rules &settings, const std::string &originalCache,
                         bool applyCache)
{
    if (applyCache) {
        rules.AddProperty("applyNameCache", originalCache);
    }
    rules.AddProperty("enableExportObfuscation", settings.renameExports);
    rules.AddProperty("recordNameWhiteList", [&](JsonArrayBuilder &records) {
        records.Add(ENTRY);
        if (settings.keepRecord) {
            records.Add(KEPT);
        }
    });
    rules.AddProperty("fileNameObfuscation", [&](JsonObjectBuilder &files) {
        files.AddProperty("enable", settings.renameFiles);
        if (!settings.keepPackage) {
            return;
        }
        files.AddProperty("reservedRemoteHarPkgNames", [](JsonArrayBuilder &packages) { packages.Add("stable"); });
    });
    rules.AddProperty("propertyObfuscation", [&](JsonObjectBuilder &properties) {
        properties.AddProperty("enable", settings.renameExports);
        properties.AddProperty("reservedProperties", [](JsonArrayBuilder &names) { names.Add("print"); });
    });
    rules.AddProperty("toplevelObfuscation",
                      [&](JsonObjectBuilder &names) { names.AddProperty("enable", settings.renameExports); });
}

struct LocalNames {
    std::string provider;
    std::string bridge;
    std::string answer;
    std::string exposed;
};

void ExpectImport(const Program &guard, const ModuleRecord &module, size_t nameIndex, const std::string &name,
                  const std::string &request)
{
    const auto &literals = guard.prog_->literalarray_table.at(module.literalArrayIdx_).literals_;
    EXPECT_EQ(std::get<std::string>(literals.at(nameIndex).value_), name);
    // Each import entry ends with a request-table index. The requests follow their count in the module literal.
    auto requestIndex = std::get<uint16_t>(literals.at(nameIndex + 1).value_);
    EXPECT_EQ(std::get<std::string>(literals.at(requestIndex + 1U).value_), std::string(URL_PREFIX) + request);
}

void ExpectRegularImport(const Program &guard, const ModuleRecord &module, std::string_view binding,
                         const std::string &name, const std::string &request)
{
    const auto &imports = module.regularImportList_;
    auto item = std::find_if(imports.begin(), imports.end(),
                             [binding](const RegularImportItem &entry) { return entry.localName_ == binding; });
    ASSERT_NE(item, imports.end()) << binding;
    ExpectImport(guard, module, item->importNameIndex_, name, request);
}

void ExpectImportInstruction(const Program &guard, const std::string &record, const std::string &request)
{
    const auto url = std::string(URL_PREFIX) + request;
    for (const auto &[name, function] : guard.prog_->function_table) {
        if (name.compare(0, record.size() + 1, record + ".") != 0) {
            continue;
        }
        for (size_t i = 1; i < function.ins.size(); ++i) {
            if (function.ins[i]->GetOpcode() == pandasm::Opcode::DYNAMICIMPORT &&
                function.ins[i - 1]->GetOpcode() == pandasm::Opcode::LDA_STR && function.ins[i - 1]->GetId(0) == url) {
                return;
            }
        }
    }
    ADD_FAILURE() << "Missing dynamic import of " << url << " in " << record;
}

void ExpectNamespaceProperty(const Program &guard, const std::string &name)
{
    const std::string entryPrefix = std::string(ENTRY) + ".";
    size_t propertyAccesses = 0;
    for (const auto &[functionName, function] : guard.prog_->function_table) {
        if (functionName.rfind(entryPrefix, 0) != 0) {
            continue;
        }
        for (const auto &ins : function.ins) {
            if (ins->GetOpcode() == pandasm::Opcode::LDOBJBYNAME && ins->GetId(0) == name) {
                ++propertyAccesses;
            }
        }
    }
    // The static namespace import and the dynamic import callback both read this property.
    EXPECT_EQ(propertyAccesses, 2U) << name;
}

LocalNames ReadLocalNames(const Program &guard)
{
    const auto &mapping = GuardContext::GetInstance()->GetNameMapping();
    return {guard.nodeTable_.at(PROVIDER)->obfName_, guard.nodeTable_.at(BRIDGE)->obfName_,
            mapping->GetName("answer", false), mapping->GetName("exposed", false)};
}

void ExpectLocalReferences(const Program &guard, const LocalNames &names)
{
    const auto &entry = guard.nodeTable_.at(ENTRY)->moduleRecord_;
    ASSERT_EQ(entry.regularImportList_.size(), 3U);
    ASSERT_EQ(entry.nameSpaceImportList_.size(), 1U);

    ExpectRegularImport(guard, entry, "imported", names.answer, names.provider);
    ExpectImport(guard, entry, entry.nameSpaceImportList_[0].localNameIndex_,
                 entry.nameSpaceImportList_[0].obfLocalName_, names.provider);
    ExpectRegularImport(guard, entry, "exposed", names.exposed, names.bridge);

    const auto &bridge = guard.nodeTable_.at(BRIDGE)->moduleRecord_;
    ASSERT_EQ(bridge.indirectExportList_.size(), 1U);
    const auto &reexport = bridge.indirectExportList_[0];
    const auto &literals = guard.prog_->literalarray_table.at(bridge.literalArrayIdx_).literals_;
    EXPECT_EQ(std::get<std::string>(literals.at(reexport.exportNameIndex_).value_), names.exposed);
    ExpectImport(guard, bridge, reexport.importNameIndex_, names.answer, names.provider);

    const auto &provider = guard.nodeTable_.at(PROVIDER)->moduleRecord_;
    ASSERT_EQ(provider.localExportList_.size(), 1U);
    const auto &providerLiterals = guard.prog_->literalarray_table.at(provider.literalArrayIdx_).literals_;
    EXPECT_EQ(std::get<std::string>(providerLiterals.at(provider.localExportList_[0].exportNameIndex_).value_),
              names.answer);
    ExpectImportInstruction(guard, ENTRY, names.provider);
    ExpectNamespaceProperty(guard, names.answer);
}
}  // namespace

class ModuleReferencesTest : public testing::Test {
protected:
    void SetUp() override
    {
        const std::string dirname = "panda-guard-module-" + std::to_string(os::thread::GetPid()) + "-" +
                                    testing::UnitTest::GetInstance()->current_test_info()->name();
        directory_ = std::filesystem::temp_directory_path() / dirname;
        ASSERT_TRUE(std::filesystem::create_directory(directory_)) << directory_;
        created_ = true;
    }

    void TearDown() override
    {
        if (created_) {
            std::filesystem::remove_all(directory_);
        }
    }

    void InitContext(const char *abc, const Rules &settings, bool applyCache)
    {
        JsonObjectBuilder config;
        config.AddProperty("abcFilePath", abc);
        config.AddProperty("obfAbcFilePath", (directory_ / "obfuscated.abc").string());
        config.AddProperty("compileSdkVersion", "");
        config.AddProperty("entryPackageInfo", "");
        config.AddProperty("targetApiVersion", TARGET_API);
        config.AddProperty("useNormalizedOHMUrl", true);
        const auto originalCache = (directory_ / "name-cache.json").string();
        config.AddProperty("defaultNameCachePath",
                           applyCache ? (directory_ / "extended-cache.json").string() : originalCache);
        config.AddProperty("obfuscationRules", [&](JsonObjectBuilder &rules) {
            AddObfuscationRules(rules, settings, originalCache, applyCache);
        });
        const auto configPath = (directory_ / "config.json").string();
        FileUtil::WriteFile(configPath, std::move(config).Build());
        const char *argv[] = {"panda_guard", configPath.c_str()};
        GuardContext::GetInstance()->Init(static_cast<int>(std::size(argv)), argv);
    }

    template <class Check>
    void Obfuscate(const char *abc, const Rules &rules, Check check, bool applyCache = false)
    {
        InitContext(abc, rules, applyCache);
        auto context = GuardContext::GetInstance();
        abc2program::Abc2ProgramCompiler compiler;
        ASSERT_TRUE(compiler.OpenAbcFile(abc)) << abc;
        auto *program = compiler.CompileAbcFile();
        ASSERT_NE(program, nullptr);
        context->CreateGraphContext(compiler.GetAbcFile());
        Program guard(program);
        guard.Create();
        guard.Obfuscate();
        context->GetNameCache()->WriteCache();
        check(guard);
        context->Finalize();
    }

private:
    std::filesystem::path directory_;
    bool created_ = false;
};

HWTEST_F(ModuleReferencesTest, file_and_export_names, TestSize.Level1)
{
    Obfuscate(LOCAL_ABC, {}, [](const Program &guard) {
        const auto names = ReadLocalNames(guard);
        EXPECT_NE(names.provider, PROVIDER);
        EXPECT_NE(names.bridge, BRIDGE);
        EXPECT_NE(names.answer, "answer");
        EXPECT_NE(names.exposed, "exposed");
        ExpectLocalReferences(guard, names);
    });
}

HWTEST_F(ModuleReferencesTest, file_names_only, TestSize.Level1)
{
    Rules rules;
    rules.renameExports = false;
    Obfuscate(LOCAL_ABC, rules, [](const Program &guard) {
        const auto names = ReadLocalNames(guard);
        EXPECT_NE(names.provider, PROVIDER);
        ExpectLocalReferences(guard, {names.provider, names.bridge, "answer", "exposed"});
    });
}

HWTEST_F(ModuleReferencesTest, export_names_only, TestSize.Level1)
{
    Rules rules;
    rules.renameFiles = false;
    Obfuscate(LOCAL_ABC, rules, [](const Program &guard) {
        const auto names = ReadLocalNames(guard);
        EXPECT_NE(names.answer, "answer");
        EXPECT_NE(names.exposed, "exposed");
        ExpectLocalReferences(guard, {PROVIDER, BRIDGE, names.answer, names.exposed});
    });
}

HWTEST_F(ModuleReferencesTest, renaming_disabled, TestSize.Level1)
{
    Rules rules;
    rules.renameFiles = false;
    rules.renameExports = false;
    Obfuscate(LOCAL_ABC, rules, [](const Program &guard) {
        EXPECT_EQ(guard.nodeTable_.at(PROVIDER)->obfName_, PROVIDER);
        ExpectLocalReferences(guard, {PROVIDER, BRIDGE, "answer", "exposed"});
    });
}

HWTEST_F(ModuleReferencesTest, record_whitelist, TestSize.Level1)
{
    Rules rules;
    rules.keepRecord = true;
    Obfuscate(LOCAL_ABC, rules, [](const Program &guard) {
        EXPECT_EQ(guard.nodeTable_.at(KEPT)->obfName_, KEPT);
        EXPECT_NE(guard.nodeTable_.at(PROVIDER)->obfName_, PROVIDER);
        const auto &entry = guard.nodeTable_.at(ENTRY)->moduleRecord_;
        ASSERT_EQ(entry.regularImportList_.size(), 3U);
        const auto &mapping = GuardContext::GetInstance()->GetNameMapping();
        ExpectRegularImport(guard, entry, "stable", mapping->GetName("stable", false), KEPT);
    });
}

HWTEST_F(ModuleReferencesTest, reserved_package, TestSize.Level1)
{
    Rules rules;
    rules.keepPackage = true;
    Obfuscate(LOCAL_ABC, rules, [](const Program &guard) {
        EXPECT_EQ(guard.nodeTable_.at(KEPT)->obfName_, KEPT);
        EXPECT_NE(guard.nodeTable_.at(PROVIDER)->obfName_, PROVIDER);
        const auto &entry = guard.nodeTable_.at(ENTRY)->moduleRecord_;
        ASSERT_EQ(entry.regularImportList_.size(), 3U);
        ExpectRegularImport(guard, entry, "stable", "stable", KEPT);
    });
}

HWTEST_F(ModuleReferencesTest, missing_external_module, TestSize.Level1)
{
    Obfuscate(EXTERNAL_ABC, {}, [](const Program &guard) {
        const auto &node = guard.nodeTable_.at(EXTERNAL);
        const auto &module = node->moduleRecord_;
        ASSERT_EQ(module.regularImportList_.size(), 1U);
        ASSERT_EQ(module.indirectExportList_.size(), 1U);
        ExpectImport(guard, module, module.regularImportList_[0].importNameIndex_, "externalValue", ABSENT);
        ExpectImport(guard, module, module.indirectExportList_[0].importNameIndex_, "externalValue", ABSENT);
        ExpectImportInstruction(guard, node->obfName_, ABSENT);
    });
}

HWTEST_F(ModuleReferencesTest, applied_cache_with_added_module, TestSize.Level1)
{
    LocalNames original;
    ASSERT_NO_FATAL_FAILURE(Obfuscate(LOCAL_ABC, {}, [&](const Program &guard) { original = ReadLocalNames(guard); }));
    Obfuscate(
        EXTENDED_ABC, {},
        [&](const Program &guard) {
            const auto names = ReadLocalNames(guard);
            EXPECT_EQ(names.provider, original.provider);
            EXPECT_EQ(names.bridge, original.bridge);
            EXPECT_EQ(names.answer, original.answer);
            EXPECT_EQ(names.exposed, original.exposed);
            ExpectLocalReferences(guard, names);

            const auto &added = guard.nodeTable_.at(ADDED);
            EXPECT_NE(added->obfName_, ADDED);
            EXPECT_NE(added->obfName_, names.provider);
            EXPECT_NE(added->obfName_, names.bridge);
            ASSERT_EQ(added->moduleRecord_.regularImportList_.size(), 1U);
            ExpectImport(guard, added->moduleRecord_, added->moduleRecord_.regularImportList_[0].importNameIndex_,
                         names.answer, names.provider);
        },
        true);
}
}  // namespace panda::guard
