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

#include <algorithm>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
#include <gtest/gtest.h>

#include "libabckit/c/abckit.h"
#include "libabckit/c/ir_core.h"
#include "libabckit/cpp/abckit_cpp.h"
#include "libabckit/src/metadata_inspect_impl.h"
#include "libabckit/src/adapter_static/modify_name_helper.h"
#include "static_core/assembler/assembly-program.h"
#include "assembler/ins_create_api.h"
#include "tests/helpers/helpers.h"
#include "tests/helpers/helpers_runtime.h"

namespace {
constexpr auto INPUT_PATH = ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modify.abc";
constexpr auto OUTPUT_PATH = ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modify_modified.abc";
constexpr auto NEW_NAME = "New";
}  // namespace

namespace libabckit::test {

static auto g_impl = AbckitGetApiImpl(ABCKIT_VERSION_RELEASE_1_0_0);
static auto g_implG = AbckitGetGraphApiImpl(ABCKIT_VERSION_RELEASE_1_0_0);
static auto g_implI = AbckitGetInspectApiImpl(ABCKIT_VERSION_RELEASE_1_0_0);
static auto g_implM = AbckitGetModifyApiImpl(ABCKIT_VERSION_RELEASE_1_0_0);
static auto g_implArkI = AbckitGetArktsInspectApiImpl(ABCKIT_VERSION_RELEASE_1_0_0);
static auto g_implArkM = AbckitGetArktsModifyApiImpl(ABCKIT_VERSION_RELEASE_1_0_0);
static auto g_statG = AbckitGetIsaApiStaticImpl(ABCKIT_VERSION_RELEASE_1_0_0);

// class LibAbcKitArkTSModifyApiModulesTest : public ::testing::Test {};
class LibAbcKitArkTSModifyApiModulesTest : public ::testing::Test {
protected:
    std::unique_ptr<AbckitCoreFunctionParam> CreateTestParameter(AbckitFile *file, const char *name,
                                                                 AbckitTypeId typeId)
    {
        auto *paramNameStr = g_implM->createString(file, name, strlen(name));
        EXPECT_NE(paramNameStr, nullptr);

        auto *paramType = g_implM->createType(file, typeId);
        EXPECT_NE(paramType, nullptr);

        auto param = std::make_unique<AbckitCoreFunctionParam>();
        param->name = paramNameStr;
        param->type = paramType;
        param->function = nullptr;
        param->defaultValue = nullptr;
        auto arktsParam = std::make_unique<AbckitArktsFunctionParam>();
        arktsParam->core = param.get();
        param->impl.emplace<std::unique_ptr<AbckitArktsFunctionParam>>(std::move(arktsParam));

        return param;
    }

    AbckitArktsFunction *CreateTestFunction(AbckitArktsModule *module, AbckitFile *file, const char *funcName,
                                            AbckitTypeId returnTypeId,
                                            const std::vector<std::unique_ptr<AbckitCoreFunctionParam>> &params)
    {
        auto *returnType = g_implM->createType(file, returnTypeId);
        EXPECT_NE(returnType, nullptr);

        // parameter array ends with nullptr
        std::vector<AbckitArktsFunctionParam *> paramPtrs;
        for (const auto &param : params) {
            paramPtrs.push_back(param->GetArkTSImpl());
        }
        paramPtrs.push_back(nullptr);

        AbckitArktsFunctionCreateParams createParams;
        createParams.name = funcName;
        createParams.params = paramPtrs.data();
        createParams.returnType = returnType;
        createParams.isAsync = false;

        auto *newFunction = g_implArkM->moduleAddFunction(module, &createParams);
        EXPECT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
        EXPECT_NE(newFunction, nullptr);

        return newFunction;
    }

    // create a simple function body use iCreateInst API
    void AddSimpleFunctionBody(AbckitArktsFunction *function, int32_t addValue)
    {
        auto *graph = g_implI->createGraphFromFunction(function->core);
        ASSERT_NE(graph, nullptr);
        ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);

        auto *param0 = g_implG->gGetParameter(graph, 0);
        ASSERT_NE(param0, nullptr);

        auto *constValue = g_implG->gFindOrCreateConstantF64(graph, addValue);
        ASSERT_NE(constValue, nullptr);

        auto *addInst = g_statG->iCreateAdd(graph, param0, constValue);
        ASSERT_NE(addInst, nullptr);

        auto *newReturnInst = g_statG->iCreateReturn(graph, addInst);
        ASSERT_NE(newReturnInst, nullptr);

        auto *originalReturnInst = helpers::FindFirstInst(graph, ABCKIT_ISA_API_STATIC_OPCODE_RETURN_VOID);
        g_implG->iInsertBefore(addInst, originalReturnInst);
        g_implG->iInsertBefore(newReturnInst, originalReturnInst);
        g_implG->iRemove(originalReturnInst);

        g_implM->functionSetGraph(function->core, graph);
        g_impl->destroyGraph(graph);
        ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    }

    // modify main function call the new created function
    void ModifyMainFunction(AbckitFile *file, AbckitArktsFunction *testFunction, int32_t argValue)
    {
        auto *mainFunc = helpers::FindMethodByName(file, "main");
        auto *mainGraph = g_implI->createGraphFromFunction(mainFunc);
        ASSERT_NE(mainGraph, nullptr);

        auto *consoleLog = helpers::FindFirstInst(mainGraph, ABCKIT_ISA_API_STATIC_OPCODE_CALL_STATIC);
        ASSERT_NE(consoleLog, nullptr);

        auto *constArg = g_implG->gFindOrCreateConstantF64(mainGraph, argValue);
        auto *callInst = g_statG->iCreateCallStatic(mainGraph, testFunction->core, 1, constArg);
        ASSERT_NE(callInst, nullptr);

        g_implG->iInsertBefore(callInst, consoleLog);
        g_implG->iSetInput(consoleLog, callInst, 1);

        g_implM->functionSetGraph(mainFunc, mainGraph);
        g_impl->destroyGraph(mainGraph);
        ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    }
};

// Test: test-kind=api, api=ArktsModifyApiImpl::moduleAddFunction, abc-kind=ArkTS2,
// category=positive
TEST_F(LibAbcKitArkTSModifyApiModulesTest, ModuleAddFunctionStatic)
{
    AbckitFile *file = nullptr;
    helpers::AssertOpenAbc(INPUT_PATH, &file);

    helpers::ModuleByNameContext ctxFinder = {nullptr, "modules_static_modify"};
    g_implI->fileEnumerateModules(file, &ctxFinder, helpers::ModuleByNameFinder);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(ctxFinder.module, nullptr);

    auto *arkModule = g_implArkI->coreModuleToArktsModule(ctxFinder.module);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(arkModule, nullptr);

    std::vector<std::unique_ptr<AbckitCoreFunctionParam>> params;
    params.push_back(CreateTestParameter(file, "x", ABCKIT_TYPE_ID_F64));

    auto *testFunction = CreateTestFunction(arkModule, file, "testFunction", ABCKIT_TYPE_ID_F64, params);
    ASSERT_NE(testFunction, nullptr);

    for (auto &param : params) {
        param.release();
    }

    AddSimpleFunctionBody(testFunction, 10);

    ModifyMainFunction(file, testFunction, 5);

    g_impl->writeAbc(file, OUTPUT_PATH, strlen(OUTPUT_PATH));
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    g_impl->closeFile(file);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_EQ(helpers::ExecuteStaticAbc(OUTPUT_PATH, "modules_static_modify", "main"), "15\nPartial  undefined\n");
}

using StaticFile = std::unique_ptr<AbckitFile, decltype(g_impl->closeFile)>;
static constexpr auto LITERAL_INPUT = ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/literal_modified.abc";
static const std::string LITERAL_SUFFIX = ".modules_static_modify$%%partial-Issue$ObjectLiteral";

static bool IsInitObject(const ark::pandasm::Ins &insn)
{
    using ark::pandasm::Opcode;
    return insn.opcode == Opcode::INITOBJ_SHORT || insn.opcode == Opcode::INITOBJ ||
           insn.opcode == Opcode::INITOBJ_RANGE;
}

static void PrepareUnhostedLiteral()
{
    StaticFile file(g_impl->openAbc(INPUT_PATH, strlen(INPUT_PATH)), g_impl->closeFile);
    ASSERT_NE(file, nullptr);
    auto *program = file->GetStaticProgram();
    const auto name = "modules_static_modify" + LITERAL_SUFFIX;
    auto record = program->recordTable.find(name);
    ASSERT_NE(record, program->recordTable.end());
    const auto error =
        record->second.metadata->RemoveAttributeValue("ets.implements", "modules_static_modify.%%partial-Issue");
    ASSERT_FALSE(error.has_value());

    // Retain the console output and construction. The detached literal can no longer be passed to
    // process(Partial<Issue>).
    auto main = program->functionStaticTable.find("modules_static_modify.ETSGLOBAL.main:void;");
    ASSERT_NE(main, program->functionStaticTable.end());
    auto &insns = main->second.ins;
    const auto init = std::find_if(insns.begin(), insns.end(), IsInitObject);
    ASSERT_NE(init, insns.end());
    ASSERT_FALSE(init->IDEmpty());
    ASSERT_EQ(init->GetID(0), name + "._ctor_:" + name + ";void;");
    insns.erase(std::next(init), insns.end());
    insns.emplace_back(ark::pandasm::Create_CHECKCAST(name));
    insns.emplace_back(ark::pandasm::Create_ISINSTANCE(name));
    insns.emplace_back(ark::pandasm::Create_LDA_TYPE(name));
    const auto unionType = "{U" + name + ",std.core.Object}";
    for (const auto &type : {name + "[]", unionType, unionType + "[][]"}) {
        auto [it, inserted] = program->recordTable.try_emplace(type, type, program->lang);
        ASSERT_TRUE(inserted);
        ASSERT_FALSE(it->second.metadata->SetAttribute("external").has_value());
        insns.emplace_back(ark::pandasm::Create_LDA_TYPE(type));
    }
    insns.emplace_back(ark::pandasm::Create_RETURN_VOID());
    g_impl->writeAbc(file.get(), LITERAL_INPUT, strlen(LITERAL_INPUT));
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
}

// Test: test-kind=api, api=ArktsModifyApiImpl::moduleSetName, abc-kind=ArkTS2, category=positive, extension=c
TEST_F(LibAbcKitArkTSModifyApiModulesTest, ModuleSetNameRefreshesUnhostedObjectLiteral)
{
    ASSERT_NO_FATAL_FAILURE(PrepareUnhostedLiteral());
    StaticFile file(g_impl->openAbc(LITERAL_INPUT, strlen(LITERAL_INPUT)), g_impl->closeFile);
    ASSERT_NE(file, nullptr);
    const auto oldName = "modules_static_modify" + LITERAL_SUFFIX;
    const auto newName = NEW_NAME + LITERAL_SUFFIX;
    const auto &records = file->GetStaticProgram()->recordTable;
    ASSERT_NE(records.find(oldName), records.end());
    ASSERT_TRUE(records.at(oldName).metadata->GetAttributeValues("ets.implements").empty());
    ASSERT_EQ(file->localModules.count("modules_static_modify"), 1U);
    auto *module = file->localModules.at("modules_static_modify").get();
    ASSERT_TRUE(g_implArkM->moduleSetName(g_implArkI->coreModuleToArktsModule(module), NEW_NAME));
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);

    // Check the constructor before emission so an unresolved method cannot trap the assembler.
    const auto ctor = newName + "._ctor_:" + newName + ";void;";
    ASSERT_EQ(records.count(newName), 1U);
    ASSERT_EQ(records.count(oldName), 0U);
    ASSERT_EQ(file->GetStaticProgram()->functionInstanceTable.count(ctor), 1U);
    g_impl->writeAbc(file.get(), OUTPUT_PATH, strlen(OUTPUT_PATH));
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    file.reset(g_impl->openAbc(OUTPUT_PATH, strlen(OUTPUT_PATH)));
    ASSERT_NE(file, nullptr);
    const auto *reopened = file->GetStaticProgram();
    EXPECT_EQ(reopened->functionInstanceTable.count(ctor), 1U);
    EXPECT_EQ(reopened->functionInstanceTable.count(newName + ".%%get-title:" + newName + ";std.core.String;"), 1U);
    EXPECT_EQ(reopened->functionInstanceTable.count(newName + ".%%set-title:" + newName + ";std.core.String;void;"),
              1U);
    const auto mainIt = reopened->functionStaticTable.find("New.ETSGLOBAL.main:void;");
    ASSERT_NE(mainIt, reopened->functionStaticTable.end());
    const auto &insns = mainIt->second.ins;
    const auto init = std::find_if(insns.begin(), insns.end(), IsInitObject);
    ASSERT_NE(init, insns.end());
    ASSERT_FALSE(init->IDEmpty());
    EXPECT_EQ(init->GetID(0), ctor);
    const auto unionType = "{U" + newName + ",std.core.Object}";
    const std::vector<std::string> expected {newName, newName, newName, newName + "[]", unionType, unionType + "[][]"};
    std::vector<std::string> ids;
    for (auto it = std::next(init); it != insns.end(); ++it) {
        if (!it->IDEmpty()) {
            ids.push_back(it->GetID(0));
        }
    }
    ASSERT_EQ(ids, expected);
    EXPECT_EQ(helpers::ExecuteStaticAbc(LITERAL_INPUT, "modules_static_modify", "main"), "25\n");
    EXPECT_EQ(helpers::ExecuteStaticAbc(OUTPUT_PATH, NEW_NAME, "main"), "25\n");
}

// Test: test-kind=api, api=ArktsModifyApiImpl::moduleSetName, abc-kind=ArkTS2, category=negative, extension=c
TEST_F(LibAbcKitArkTSModifyApiModulesTest, ModuleSetNameRejectsLiteralCollisionBeforeMutation)
{
    ASSERT_NO_FATAL_FAILURE(PrepareUnhostedLiteral());
    StaticFile file(g_impl->openAbc(LITERAL_INPUT, strlen(LITERAL_INPUT)), g_impl->closeFile);
    ASSERT_NE(file, nullptr);
    auto *program = file->GetStaticProgram();
    ASSERT_EQ(file->localModules.count("modules_static_modify"), 1U);
    auto *module = file->localModules.at("modules_static_modify").get();
    const auto target = NEW_NAME + LITERAL_SUFFIX;
    auto [it, inserted] = program->recordTable.try_emplace(target, target, program->lang);
    ASSERT_TRUE(inserted);
    ASSERT_FALSE(it->second.metadata->SetAttribute("external").has_value());
    auto *arkModule = g_implArkI->coreModuleToArktsModule(module);
    ASSERT_NE(arkModule, nullptr);
    EXPECT_FALSE(g_implArkM->moduleSetName(arkModule, NEW_NAME));
    EXPECT_EQ(g_impl->getLastError(), ABCKIT_STATUS_INTERNAL_ERROR);
    EXPECT_EQ(module->moduleName->impl, "modules_static_modify");
    EXPECT_EQ(program->recordTable.count("modules_static_modify.ETSGLOBAL"), 1U);
    EXPECT_EQ(program->recordTable.count("New.ETSGLOBAL"), 0U);
    EXPECT_EQ(program->recordTable.count("modules_static_modify" + LITERAL_SUFFIX), 1U);
    // Exercise a second modifier pass on the same file. The first write must have reindexed the literal.
    for (const auto *next : {"Retry", "Again"}) {
        ASSERT_TRUE(g_implArkM->moduleSetName(arkModule, next));
        ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
        g_impl->writeAbc(file.get(), OUTPUT_PATH, strlen(OUTPUT_PATH));
        ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
        EXPECT_EQ(module->moduleName->impl, next);
        const auto main = program->functionStaticTable.find(std::string(next) + ".ETSGLOBAL.main:void;");
        ASSERT_NE(main, program->functionStaticTable.end());
        const auto &insns = main->second.ins;
        ASSERT_TRUE(std::any_of(insns.begin(), insns.end(), [next](const auto &insn) {
            return insn.opcode == ark::pandasm::Opcode::CHECKCAST && !insn.IDEmpty() &&
                   insn.GetID(0) == next + LITERAL_SUFFIX;
        }));
    }
}

// Test: test-kind=api, api=ArktsModifyApiImpl::moduleSetName, abc-kind=ArkTS2, category=negative, extension=c
TEST_F(LibAbcKitArkTSModifyApiModulesTest, ModuleSetNameRejectsWriteAfterPartialRename)
{
    StaticFile file(g_impl->openAbc(INPUT_PATH, strlen(INPUT_PATH)), g_impl->closeFile);
    ASSERT_NE(file, nullptr);
    auto *program = file->GetStaticProgram();
    ASSERT_EQ(file->localModules.count("modules_static_modify"), 1U);
    auto *module = file->localModules.at("modules_static_modify").get();
    // Simulate an inconsistent function table discovered after ETSGLOBAL has changed.
    auto main = program->functionStaticTable.extract("modules_static_modify.ETSGLOBAL.main:void;");
    ASSERT_FALSE(main.empty());
    main.key() = "invalid";
    program->functionStaticTable.insert(std::move(main));
    EXPECT_FALSE(g_implArkM->moduleSetName(g_implArkI->coreModuleToArktsModule(module), NEW_NAME));
    EXPECT_EQ(g_impl->getLastError(), ABCKIT_STATUS_INTERNAL_ERROR);
    g_impl->writeAbc(file.get(), OUTPUT_PATH, strlen(OUTPUT_PATH));
    EXPECT_EQ(g_impl->getLastError(), ABCKIT_STATUS_WRONG_STATE);
}

// Test: test-kind=api, api=ArktsModifyApiImpl::moduleSetName, abc-kind=ArkTS2, category=positive, extension=c
TEST_F(LibAbcKitArkTSModifyApiModulesTest, ModuleSetNameRefreshesLiteralWithCrossModuleNamespaceHost)
{
    StaticFile file(g_impl->openAbc(INPUT_PATH, strlen(INPUT_PATH)), g_impl->closeFile);
    ASSERT_NE(file, nullptr);
    auto *program = file->GetStaticProgram();
    const std::string name = "User.modules_static_modify$NS1$NS2$Iface$ObjectLiteral";
    program->recordTable.try_emplace("User.ETSGLOBAL", "User.ETSGLOBAL", program->lang);
    auto [it, inserted] = program->recordTable.try_emplace(name, name, program->lang);
    ASSERT_TRUE(inserted);
    ASSERT_FALSE(
        it->second.metadata->SetAttributeValue("ets.implements", "modules_static_modify.NS1.NS2.Iface").has_value());
    ASSERT_FALSE(it->second.metadata->SetAttributeValue("ets.extends", "std.core.Object").has_value());
    g_impl->writeAbc(file.get(), LITERAL_INPUT, strlen(LITERAL_INPUT));
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);

    for (bool hostFirst : {true, false}) {
        file.reset(g_impl->openAbc(LITERAL_INPUT, strlen(LITERAL_INPUT)));
        ASSERT_NE(file, nullptr);
        ASSERT_EQ(file->localModules.count("modules_static_modify"), 1U);
        ASSERT_EQ(file->localModules.count("User"), 1U);
        auto *host = g_implArkI->coreModuleToArktsModule(file->localModules.at("modules_static_modify").get());
        auto *owner = g_implArkI->coreModuleToArktsModule(file->localModules.at("User").get());
        ASSERT_TRUE(g_implArkM->moduleSetName(hostFirst ? host : owner, hostFirst ? "Host" : "Owner"));
        ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
        ASSERT_TRUE(g_implArkM->moduleSetName(hostFirst ? owner : host, hostFirst ? "Owner" : "Host"));
        ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
        g_impl->writeAbc(file.get(), OUTPUT_PATH, strlen(OUTPUT_PATH));
        ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
        file.reset(g_impl->openAbc(OUTPUT_PATH, strlen(OUTPUT_PATH)));
        ASSERT_NE(file, nullptr);
        const auto &records = file->GetStaticProgram()->recordTable;
        ASSERT_EQ(records.count(name), 0U);
        const auto literal = records.find("Owner.Host$NS1$NS2$Iface$ObjectLiteral");
        ASSERT_NE(literal, records.end());
        EXPECT_EQ(literal->second.metadata->GetAttributeValues("ets.implements"),
                  std::vector<std::string> {"Host.NS1.NS2.Iface"});
    }
}

// Test : test - kind = api, api = ArktsModifyApiImpl::moduleSetName, abc - kind = ArkTS2,
//               category = positive
TEST_F(LibAbcKitArkTSModifyApiModulesTest, ModuleSetNameStatic)
{
    AbckitFile *file = nullptr;
    helpers::AssertOpenAbc(INPUT_PATH, &file);

    helpers::ModuleByNameContext ctxFinder = {nullptr, "modules_static_modify"};
    g_implI->fileEnumerateModules(file, &ctxFinder, helpers::ModuleByNameFinder);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(ctxFinder.module, nullptr);
    auto module = ctxFinder.module;
    auto arkModule = g_implArkI->coreModuleToArktsModule(module);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(arkModule, nullptr);

    ASSERT_TRUE(g_implArkM->moduleSetName(arkModule, NEW_NAME));
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(arkModule, nullptr);

    g_impl->writeAbc(file, OUTPUT_PATH, strlen(OUTPUT_PATH));
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    g_impl->closeFile(file);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);

    helpers::AssertOpenAbc(OUTPUT_PATH, &file);
    helpers::ModuleByNameContext newFinder = {nullptr, NEW_NAME};
    g_implI->fileEnumerateModules(file, &newFinder, helpers::ModuleByNameFinder);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(newFinder.module, nullptr);

    g_impl->closeFile(file);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_EQ(helpers::ExecuteStaticAbc(INPUT_PATH, "modules_static_modify", "main"),
              helpers::ExecuteStaticAbc(OUTPUT_PATH, "New", "main"));
}

// Test: test-kind=api, api=ArktsModifyApiImpl::ModuleAddField, abc-kind=ArkTS2, category=positive, extension=c
TEST_F(LibAbcKitArkTSModifyApiModulesTest, ModuleAddField)
{
    AbckitFile *file = nullptr;
    helpers::AssertOpenAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/module_static_modify2.abc", &file);

    helpers::ModuleByNameContext ctxFinder = {nullptr, "module_static_modify2"};
    g_implI->fileEnumerateModules(file, &ctxFinder, helpers::ModuleByNameFinder);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(ctxFinder.module, nullptr);
    auto module = ctxFinder.module;

    struct AbckitArktsFieldCreateParams params;
    params.name = "newModuleFieldUnique";
    params.type = g_implM->createType(file, AbckitTypeId::ABCKIT_TYPE_ID_STRING);
    std::string moduleFieldValue = "hello";
    params.value = g_implM->createValueString(file, moduleFieldValue.c_str(), moduleFieldValue.length());
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    params.isStatic = true;
    params.fieldVisibility = AbckitArktsFieldVisibility::PUBLIC;

    auto ret = g_implArkM->moduleAddField(g_implArkI->coreModuleToArktsModule(module), &params);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_TRUE(ret);

    g_impl->writeAbc(file, OUTPUT_PATH, strlen(OUTPUT_PATH));
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    g_impl->closeFile(file);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    helpers::AssertOpenAbc(OUTPUT_PATH, &file);
    ctxFinder = {nullptr, "module_static_modify2"};
    g_implI->fileEnumerateModules(file, &ctxFinder, helpers::ModuleByNameFinder);
    ASSERT_NE(ctxFinder.module, nullptr);
    module = ctxFinder.module;

    std::vector<std::string> FieldNames;
    g_implI->moduleEnumerateFields(module, &FieldNames, [](AbckitCoreModuleField *field, void *data) {
        auto ctx = static_cast<std::vector<std::string> *>(data);
        auto filedName = g_implI->abckitStringToString(g_implI->moduleFieldGetName(field));
        (*ctx).emplace_back(filedName);
        return true;
    });
    std::vector<std::string> actualFieldNames = {"newModuleFieldUnique"};
    ASSERT_EQ(FieldNames, actualFieldNames);
    g_impl->closeFile(file);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_EQ(helpers::ExecuteStaticAbc(ABCKIT_ABC_DIR
                                        "ut/extensions/arkts/modify_api/modules/module_static_modify2.abc",
                                        "module_static_modify2", "main"),
              helpers::ExecuteStaticAbc(OUTPUT_PATH, "module_static_modify2", "main"));
}

// Test: test-kind=api, api=ArktsModifyApiImpl::fileAddExternalModuleArktsV2, abc-kind=ArkTS2, category=positive
TEST_F(LibAbcKitArkTSModifyApiModulesTest, FileAddExternalModuleArktsV2)
{
    auto output =
        helpers::ExecuteStaticAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modify.abc",
                                  "modules_static_modify", "main");
    AbckitFile *file = nullptr;
    helpers::AssertOpenAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modify.abc", &file);

    const char *externalModuleName = "std.math";
    g_implArkM->fileAddExternalModuleArktsV2(file, externalModuleName);
    g_impl->writeAbc(file, ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc",
                     strlen(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc"));
    g_impl->closeFile(file);

    helpers::AssertOpenAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc", &file);
    helpers::ModuleByNameContext ctxFinder = {nullptr, externalModuleName};
    g_implI->fileEnumerateModules(file, &ctxFinder, helpers::ModuleByNameFinder);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(ctxFinder.module, nullptr);
    auto name = g_implI->moduleGetName(ctxFinder.module);
    ASSERT_TRUE(helpers::Match(externalModuleName, g_implI->abckitStringToString(name)));
    g_impl->closeFile(file);

    auto modifiedOutput =
        helpers::ExecuteStaticAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc",
                                  "modules_static_modify", "main");
    ASSERT_TRUE(helpers::Match(modifiedOutput, output));
}

// Test: test-kind=api, api=ArktsModifyApiImpl::moduleImportClassFromArktsV2ToArktsV2, abc-kind=ArkTS2,
// category=positive
TEST_F(LibAbcKitArkTSModifyApiModulesTest, ModuleImportClassFromArktsV2ToArktsV2)
{
    AbckitFile *file = nullptr;
    helpers::AssertOpenAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modify.abc", &file);

    helpers::ModuleByNameContext ctxFinder = {nullptr, "std.core"};
    g_implI->fileEnumerateExternalModules(file, &ctxFinder, helpers::ModuleByNameFinder);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(ctxFinder.module, nullptr);
    auto module = ctxFinder.module;
    auto arkModule = g_implArkI->coreModuleToArktsModule(module);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(arkModule, nullptr);

    auto arkClass = g_implArkM->moduleImportClassFromArktsV2toArktsV2(arkModule, "Boolean");
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(arkClass, nullptr);

    g_impl->writeAbc(file, ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc",
                     strlen(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc"));
    g_impl->closeFile(file);

    helpers::AssertOpenAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc", &file);
    g_implI->fileEnumerateExternalModules(file, &ctxFinder, helpers::ModuleByNameFinder);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(ctxFinder.module, nullptr);
    module = ctxFinder.module;

    helpers::ClassByNameContext classFinder = {nullptr, "Boolean"};
    g_implI->moduleEnumerateClasses(module, &classFinder, helpers::ClassByNameFinder);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(classFinder.klass, nullptr);

    g_impl->closeFile(file);
}

// Test: test-kind=api, api=ArktsModifyApiImpl::moduleImportStaticFunction, abc-kind=ArkTS2, category=positive
TEST_F(LibAbcKitArkTSModifyApiModulesTest, ModuleImportStaticFunction)
{
    // 1. add externalModule and write back
    AbckitFile *file = nullptr;
    auto output =
        helpers::ExecuteStaticAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modify.abc",
                                  "modules_static_modify", "main");
    ASSERT_TRUE(helpers::Match(output, "25\nPartial  undefined\n"));
    helpers::AssertOpenAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modify.abc", &file);
    auto arkModule = g_implArkM->fileAddExternalModuleArktsV2(file, "std.math");
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(arkModule, nullptr);
    g_impl->writeAbc(file, ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc",
                     strlen(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc"));
    g_impl->closeFile(file);

    helpers::AssertOpenAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc", &file);
    helpers::ModuleByNameContext ctxFinder = {nullptr, "std.math"};
    g_implI->fileEnumerateModules(file, &ctxFinder, helpers::ModuleByNameFinder);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(ctxFinder.module, nullptr);
    auto module = ctxFinder.module;
    arkModule = g_implArkI->coreModuleToArktsModule(module);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(arkModule, nullptr);

    // 2. externalModule import static function
    const char *params[] = {"f64"};
    auto arkFunc = g_implArkM->moduleImportStaticFunctionFromArktsV2ToArktsV2(arkModule, "abs", "f64", params, 1);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(arkFunc, nullptr);
    auto *coreFunc = g_implArkI->arktsFunctionToCoreFunction(arkFunc);

    // 3. modify certain function's graph to call imported external function
    auto *method = helpers::FindMethodByName(file, "main");
    AbckitGraph *graph = g_implI->createGraphFromFunction(method);
    auto *callInst = helpers::FindFirstInst(graph, ABCKIT_ISA_API_STATIC_OPCODE_CALL_STATIC);
    auto *value = g_implG->gFindOrCreateConstantF64(graph, -302);
    auto *call = g_statG->iCreateCallStatic(graph, coreFunc, 1, value);
    g_implG->iInsertBefore(call, callInst);
    g_implG->iSetInput(callInst, call, 1);
    g_implM->functionSetGraph(method, graph);
    g_impl->destroyGraph(graph);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);

    // 4. write back and execute abc
    g_impl->writeAbc(file, ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc",
                     strlen(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc"));
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    g_impl->closeFile(file);
    output =
        helpers::ExecuteStaticAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc",
                                  "modules_static_modify", "main");
    ASSERT_TRUE(helpers::Match(output, "302\nPartial  undefined\n"));
}

// Test: test-kind=api, api=ArktsModifyApiImpl::moduleImportClassMethod, abc-kind=ArkTS2, category=positive
TEST_F(LibAbcKitArkTSModifyApiModulesTest, ModuleImportClassMethod)
{
    // 1. add externalModule and write back
    AbckitFile *file = nullptr;
    auto output =
        helpers::ExecuteStaticAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modify.abc",
                                  "modules_static_modify", "main");
    ASSERT_TRUE(helpers::Match(output, "25\nPartial  undefined\n"));
    helpers::AssertOpenAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modify.abc", &file);
    auto coreModule = g_implArkM->fileAddExternalModuleArktsV2(file, "std.core");
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(coreModule, nullptr);
    // 2. import class method
    const char *params[] = {"std.core.String"};
    auto logFunc =
        g_implArkM->moduleImportClassMethodFromArktsV2ToArktsV2(coreModule, "Console", "log", "void", params, 1);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(logFunc, nullptr);
    auto *coreFunc = g_implArkI->arktsFunctionToCoreFunction(logFunc);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(coreFunc, nullptr);

    auto *method = helpers::FindMethodByName(file, "main");
    AbckitGraph *graph = g_implI->createGraphFromFunction(method);
    auto *returnInst = helpers::FindFirstInst(graph, ABCKIT_ISA_API_STATIC_OPCODE_RETURN_VOID);
    auto *loadStaticInst = helpers::FindFirstInst(graph, ABCKIT_ISA_API_STATIC_OPCODE_LOADSTATIC);
    auto str = g_implM->createString(file, "hellostring", strlen("hellostring"));
    AbckitInst *loadString = g_statG->iCreateLoadString(graph, str);
    g_implG->iInsertBefore(loadString, returnInst);
    auto *call = g_statG->iCreateCallStatic(graph, coreFunc, 2, loadStaticInst, loadString);
    g_implG->iInsertBefore(call, returnInst);
    g_implM->functionSetGraph(method, graph);
    g_impl->destroyGraph(graph);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);

    // 4. write back and execute abc
    g_impl->writeAbc(file, ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc",
                     strlen(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc"));
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);

    g_impl->closeFile(file);
    output =
        helpers::ExecuteStaticAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modified.abc",
                                  "modules_static_modify", "main");
    ASSERT_TRUE(helpers::Match(output, "25\nPartial  undefined\nhellostring\n"));
}

// Test: exercise ModifyNameHelper::ModuleRefreshName for branch coverage (static adapter)
TEST_F(LibAbcKitArkTSModifyApiModulesTest, ModuleRefreshNameForCoverage)
{
    AbckitFile *file = nullptr;
    helpers::AssertOpenAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modify.abc", &file);

    helpers::ModuleByNameContext ctxFinder = {nullptr, "modules_static_modify"};
    g_implI->fileEnumerateModules(file, &ctxFinder, helpers::ModuleByNameFinder);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(ctxFinder.module, nullptr);

    AbckitCoreModule *module = ctxFinder.module;
    const std::string newName = "RefreshedModuleForCoverage";
    bool ok = libabckit::ModifyNameHelper::ModuleRefreshName(module, newName);
    ASSERT_TRUE(ok);

    auto *nameStr = g_implI->moduleGetName(module);
    ASSERT_NE(nameStr, nullptr);
    std::string name = g_implI->abckitStringToString(nameStr);
    ASSERT_EQ(name, newName);

    g_impl->closeFile(file);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
}

// Test: exercise ModifyNameHelper::ClassRefreshName for branch coverage (static adapter)
TEST_F(LibAbcKitArkTSModifyApiModulesTest, ClassRefreshNameForCoverage)
{
    AbckitFile *file = nullptr;
    helpers::AssertOpenAbc(ABCKIT_ABC_DIR "ut/extensions/arkts/modify_api/modules/modules_static_modify.abc", &file);

    helpers::ModuleByNameContext modCtx = {nullptr, "modules_static_modify"};
    g_implI->fileEnumerateModules(file, &modCtx, helpers::ModuleByNameFinder);
    ASSERT_NE(modCtx.module, nullptr);

    helpers::ClassByNameContext classCtx = {nullptr, "C1"};
    g_implI->moduleEnumerateClasses(modCtx.module, &classCtx, helpers::ClassByNameFinder);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
    ASSERT_NE(classCtx.klass, nullptr);

    bool ok = libabckit::ModifyNameHelper::ClassRefreshName(classCtx.klass, "RefreshedClassForCoverage");
    ASSERT_TRUE(ok);

    g_impl->closeFile(file);
    ASSERT_EQ(g_impl->getLastError(), ABCKIT_STATUS_NO_ERROR);
}

}  // namespace libabckit::test
