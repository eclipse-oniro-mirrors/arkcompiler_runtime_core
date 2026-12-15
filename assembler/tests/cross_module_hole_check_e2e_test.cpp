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

/*
 * End-to-end tests for the cross-module hole-check elimination on REAL
 * frontend artifacts. NB: this binary is linked fully STATICALLY
 * (abc2program_frontend_static -> libarkassembler_frontend_static -> ...).
 * Do NOT mix it with the shared assembler/pandafile libraries: the shared and
 * static builds keep separate copies of the libraries' globals, and unloading
 * both copies at process exit double-frees (see __cxa_finalize crash).
 */
#include "cross_module_hole_check.h"
#include "abc2program_compiler.h"

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

using namespace testing::ext;

namespace panda::pandasm {

namespace {

/*
 * The fixtures under tests/js/cross_module_hole_check/ are compiled by the
 * real es2abc in GN actions in both layouts:
 *  - A.abc/B.abc/SRC.abc (+ AP/BP/SRCP): UNMERGED (single-file) .abc — module
 *    and phase literals hang off the shared _ESModuleRecord /
 *    _ModuleRequestPhaseRecord records (the phase record carries the FIXED
 *    field name `moduleRequestPhaseIdx`). The tests load them through the
 *    merge flow's bytecode loader (Abc2ProgramCompiler) and run the
 *    elimination entry point EmitPrograms uses.
 *  - e2e_lazy_merged.abc / e2e_plain_merged.abc: ONE --merge-abc es2abc
 *    invocation per scenario driven by filesInfo.txt (mirroring
 *    dedup_literal_array) — the REAL multi-module pipeline: EmitMergedAbcJob
 *    merges the per-module programs and EmitPrograms runs the elimination
 *    INSIDE the frontend, so the merged artifact already reflects the result.
 * The scenarios:
 *  - lazy:  A -> B(`import lazy {x} from './SRC.js'; export {x};`) -> SRC,
 *    acyclic chain; the frontend rewrites the re-export into an IMPLICIT
 *    INDIRECT export reusing the lazy request index, so the elimination must
 *    KEEP the throw in A;
 *  - plain: AP -> BP(`import {x} from './SRCP.js'; export {x};`) -> SRCP,
 *    acyclic chain with an eager re-export, so the throw must be REMOVED.
 */
/*
 * Count throw.undefinedifholewithname instructions in every func_main_0 of
 * the program (the entry function where the frontend emits import hole
 * checks). Only the consumer module in each fixture has any throws, so the
 * aggregate is deterministic.
 */
size_t CountThrowsInEntryFunctions(const Program &prog)
{
    size_t c = 0U;
    for (const auto &[key, func] : prog.function_table) {
        if (key.find("func_main_0") == std::string::npos) {
            continue;
        }
        for (const auto &insp : func.ins) {
            if (insp->OpcodeToString() == "throw.undefinedifholewithname") {
                ++c;
            }
        }
    }
    return c;
}

/*
 * Load a real es2abc-generated .abc into a mutable pandasm Program via the
 * SAME loader the frontend's merge flow uses for bytecode inputs
 * (Abc2ProgramCompiler::CompileAbcFile). Returns an empty compiler pointer on
 * failure. The compiler owns the program and must outlive it.
 */
struct LoadedAbc {
    std::unique_ptr<abc2program::Abc2ProgramCompiler> compiler;
    Program *prog = nullptr;
};

LoadedAbc LoadRealAbc(const std::string &path)
{
    LoadedAbc out;
    auto compiler = std::make_unique<abc2program::Abc2ProgramCompiler>();
    if (!compiler->OpenAbcFile(path)) {
        return out;
    }
    out.prog = compiler->CompileAbcFile();
    if (out.prog == nullptr) {
        return LoadedAbc {};
    }
    out.compiler = std::move(compiler);
    return out;
}

/*
 * The unmerged layout must match what CollectPhaseLiteralIds expects: module
 * literals hang off the shared `_ESModuleRecord` keyed by the source path.
 * `_ModuleRequestPhaseRecord` is emitted ONLY when the module has at least
 * one lazy request, and it carries the FIXED field name
 * `moduleRequestPhaseIdx` (NOT the source-file path — see the review comment
 * on the phase-record keying).
 */
void ValidateSingleFileLayout(const Program &prog, bool expectLazy)
{
    bool hasESModuleRecord = prog.record_table.find("_ESModuleRecord") != prog.record_table.end();
    EXPECT_TRUE(hasESModuleRecord) << "fixture: module literal must hang off the shared _ESModuleRecord";
    auto phaseIt = prog.record_table.find("_ModuleRequestPhaseRecord");
    if (!expectLazy) {
        EXPECT_EQ(phaseIt, prog.record_table.end()) << "fixture: no lazy requests -> phase record must be absent";
        return;
    }
    ASSERT_NE(phaseIt, prog.record_table.end());
    bool hasFixedNamePhaseField = false;
    for (const auto &field : phaseIt->second.field_list) {
        if (field.name == "moduleRequestPhaseIdx") {
            hasFixedNamePhaseField = true;
        }
    }
    EXPECT_TRUE(hasFixedNamePhaseField) << "fixture: phase record must use the fixed field name";
}

/*
 * Assert the merge-layout premise of the fixture: module and phase literals
 * hang off each module's own record (moduleRecordIdx /
 * moduleRequestPhaseIdx fields), and — for the lazy scenario — the phase
 * literal marks the request lazy (the implicit indirect re-export reuses the
 * lazy request index).
 */
void ValidateMergeLayoutRecord(const Program &prog, const std::string &recordName, bool expectLazy)
{
    auto recIt = prog.record_table.find(recordName);
    ASSERT_NE(recIt, prog.record_table.end());
    bool hasModuleRecordIdx = false;
    bool hasPhaseIdx = false;
    for (const auto &field : recIt->second.field_list) {
        hasModuleRecordIdx = hasModuleRecordIdx || field.name == "moduleRecordIdx";
        hasPhaseIdx = hasPhaseIdx || field.name == "moduleRequestPhaseIdx";
    }
    EXPECT_TRUE(hasModuleRecordIdx) << "fixture: merge layout must carry moduleRecordIdx on the module record";
    EXPECT_EQ(hasPhaseIdx, expectLazy) << "fixture: phase field exists only when a request is lazy";
}

}  // namespace

class CrossModuleHoleCheckE2eTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() {}
    void TearDown() {}
};

HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_single_file_lazy_indirect_reexport_keeps_throw, TestSize.Level1)
{
    auto consumer = LoadRealAbc(GRAPH_TEST_ABC_DIR "A.abc");
    auto reexporter = LoadRealAbc(GRAPH_TEST_ABC_DIR "B.abc");
    auto source = LoadRealAbc(GRAPH_TEST_ABC_DIR "SRC.abc");
    ASSERT_NE(consumer.prog, nullptr);
    ASSERT_NE(reexporter.prog, nullptr);
    ASSERT_NE(source.prog, nullptr);

    ValidateSingleFileLayout(*reexporter.prog, true);
    ASSERT_EQ(CountThrowsInEntryFunctions(*consumer.prog), 1U) << "fixture: import hole check must be emitted";

    // The entry point AsmEmitter::EmitPrograms invokes on the merge flow.
    std::vector<Program *> progs {consumer.prog, reexporter.prog, source.prog};
    EliminateCrossModuleHoleChecks(progs);

    EXPECT_EQ(CountThrowsInEntryFunctions(*consumer.prog), 1U) << "unmerged: lazy INDIRECT re-export -> throw kept";
}

HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_single_file_plain_reexport_removes_throw, TestSize.Level1)
{
    auto consumer = LoadRealAbc(GRAPH_TEST_ABC_DIR "AP.abc");
    auto reexporter = LoadRealAbc(GRAPH_TEST_ABC_DIR "BP.abc");
    auto source = LoadRealAbc(GRAPH_TEST_ABC_DIR "SRCP.abc");
    ASSERT_NE(consumer.prog, nullptr);
    ASSERT_NE(reexporter.prog, nullptr);
    ASSERT_NE(source.prog, nullptr);

    ValidateSingleFileLayout(*reexporter.prog, false);
    ASSERT_EQ(CountThrowsInEntryFunctions(*consumer.prog), 1U) << "fixture: import hole check must be emitted";

    std::vector<Program *> progs {consumer.prog, reexporter.prog, source.prog};
    EliminateCrossModuleHoleChecks(progs);

    EXPECT_EQ(CountThrowsInEntryFunctions(*consumer.prog), 0U) << "unmerged: eager re-export -> throw removed";
}

HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_merge_abc_lazy_indirect_reexport_keeps_throw, TestSize.Level1)
{
    /*
     * The artifact was produced by the REAL multi-module merge pipeline
     * (es2abc --input-file-list --merge-abc): per-module programs were merged
     * by EmitMergedAbcJob -> EmitPrograms, which ran the elimination. The
     * fixture validity (frontend emits the throw; record/phase layout) is
     * pinned by ValidateMergeLayoutRecord below and by the unmerged tests on
     * the SAME sources.
     */
    auto merged = LoadRealAbc(GRAPH_TEST_ABC_DIR "e2e_lazy_merged.abc");
    ASSERT_NE(merged.prog, nullptr);

    ValidateMergeLayoutRecord(*merged.prog, "B", true);
    EXPECT_EQ(CountThrowsInEntryFunctions(*merged.prog), 1U) << "merge: lazy INDIRECT re-export -> throw kept";
}

HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_merge_abc_plain_reexport_removes_throw, TestSize.Level1)
{
    auto merged = LoadRealAbc(GRAPH_TEST_ABC_DIR "e2e_plain_merged.abc");
    ASSERT_NE(merged.prog, nullptr);

    ValidateMergeLayoutRecord(*merged.prog, "BP", false);
    EXPECT_EQ(CountThrowsInEntryFunctions(*merged.prog), 0U) << "merge: eager re-export -> throw removed";
}

/*
 * SDK scenario: AS -> BS -> '@ohos:mock_sdk'. ModulePathToRecordName keeps the
 * colon form verbatim (no '/' or '.' to cut at), so the missing SDK node is
 * named "@ohos:mock_sdk" and IsSdkRecord recognizes it — this pins the REAL
 * frontend record-name format (reviewer-requested e2e for the SDK rule).
 * Per the SDK contract, a pre-compiled SDK module never imports back into
 * project source, so the acyclic chain allows the throw to be removed.
 */

HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_single_file_sdk_import_removes_throw, TestSize.Level1)
{
    auto consumer = LoadRealAbc(GRAPH_TEST_ABC_DIR "AS.abc");
    auto importer = LoadRealAbc(GRAPH_TEST_ABC_DIR "BS.abc");
    ASSERT_NE(consumer.prog, nullptr);
    ASSERT_NE(importer.prog, nullptr);

    ASSERT_EQ(CountThrowsInEntryFunctions(*consumer.prog), 1U) << "fixture: import hole check must be emitted";

    std::vector<Program *> progs {consumer.prog, importer.prog};
    EliminateCrossModuleHoleChecks(progs);

    EXPECT_EQ(CountThrowsInEntryFunctions(*consumer.prog), 0U) << "unmerged: missing SDK -> acyclic -> throw removed";
}

HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_merge_abc_sdk_import_removes_throw, TestSize.Level1)
{
    auto merged = LoadRealAbc(GRAPH_TEST_ABC_DIR "e2e_sdk_merged.abc");
    ASSERT_NE(merged.prog, nullptr);

    EXPECT_EQ(CountThrowsInEntryFunctions(*merged.prog), 0U) << "merge: missing SDK record -> acyclic -> throw removed";
}

/*
 * Rule S try/catch regression on a REAL es2abc artifact (reviewer-requested).
 * try_catch.js: `try { x = 1; } catch (e) { y = x; } let x;` — the frontend
 * emits a write-side throw + Rule S store inside the try, and a read-side
 * throw in the catch. Rule S's soundness at the handler relies on the
 * try_begin/try_end predecessor intersection (the store's gen must NOT reach
 * the handler entry), so the OPTIMIZED func_main_0 must keep BOTH throws:
 * the write-side throw (the catch contains a rethrowing check for the same
 * variable) and the catch's read-side throw (x is still hole there).
 */
HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_try_catch_rule_s_keeps_throw, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "try_catch.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsInEntryFunctions(*compiled.prog), 2U) << "Rule S: try store must not reach the catch handler";
}

// Counts throw.undefinedifholewithname across ALL functions of a program
// (the entry-seed scenarios assert throws in NESTED functions).
size_t CountThrowsAllFunctions(const Program &prog)
{
    size_t c = 0U;
    for (const auto &[key, func] : prog.function_table) {
        for (const auto &insp : func.ins) {
            if (insp->OpcodeToString() == "throw.undefinedifholewithname") {
                ++c;
            }
        }
    }
    return c;
}

/*
 * Entry-seed soundness regression on a REAL es2abc artifact (opt-level 2 runs
 * HoleCheckElimination inside the frontend). cond_seed.js: inside `make`, a
 * CONDITIONAL store (`if (c) { tmp = 1; }`) precedes the arrow's definefunc
 * only in LINEAR instruction order — the branch is skipped at c=false, so the
 * store must NOT seed the nested arrow function. The call `make(false)()`
 * runs inside tmp's TDZ, so BOTH throws must survive: make's write-side throw
 * AND the arrow's read-side throw (the latter lives in a nested function, not
 * func_main_0, so this counts throws across ALL functions).
 */
HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_cond_store_before_definefunc_keeps_throw, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "cond_seed.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 2U) << "a conditional store before definefunc must not seed";
}

/*
 * Entry-seed soundness, LOOP shape. cond_seed_loop.js: the store lives in a
 * `while (n > 0)` body that executes ZERO times at n=0 — linearly before the
 * arrow's definefunc but guarded by the loop condition, so it must NOT seed
 * the nested function. Both throws must survive (make's write-side + the
 * arrow's read-side).
 */
HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_zero_iteration_loop_store_keeps_throw, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "cond_seed_loop.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 2U) << "a zero-iteration loop store must not seed";
}

/*
 * Entry-seed PRECISION (no over-blocking). cond_seed_branches.js: BOTH
 * branches of the if store to tmp, so a store executed on EVERY path from
 * make's entry to the arrow's definefunc — the must-join of predecessor OUTs
 * still seeds the nested function and the arrow's read-side throw IS
 * eliminated. Only the two write-side throws (one per branch) remain.
 */
HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_both_branches_store_eliminate_read_throw, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "cond_seed_branches.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 2U)
        << "a store on every path must still seed (only the two write-side throws remain)";
}

/*
 * Entry-seed soundness, MODULE_LOCAL kind. cond_seed_module_var.js: the same
 * conditional-store pattern as cond_seed.js but on an EXPORTED module
 * variable (stmodulevar / ldlocalmodulevar) — the frontend records the same
 * module-level var_id for these throws/stores, so the CFG must-analysis must
 * likewise withhold the seed. Both throws must survive.
 */
HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_cond_module_var_store_keeps_throw, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "cond_seed_module_var.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 2U) << "a conditional module-var store must not seed";
}

/*
 * Entry-seed soundness, NESTED closures + fixpoint. cond_seed_nested.js: the
 * conditional store lives in the OUTERMOST function, the read in a
 * doubly-nested arrow — the seed fixpoint must propagate the empty must-fact
 * through BOTH nesting levels (no seed for the middle arrow, hence none for
 * the inner arrow). Both throws must survive.
 */
HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_nested_cond_store_keeps_throw, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "cond_seed_nested.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 2U) << "a conditional store must not seed through nesting";
}

/*
 * Entry-seed PRECISION regressions, loop shapes (reviewer-requested): a
 * bottom-started (least-fixpoint) must-dataflow loses loop-carried facts at
 * the loop headers — the back edge's OUT starts empty and the header's
 * intersection never regrows it. These three fixtures pin the TOP-started
 * (greatest-fixpoint) behavior on REAL es2abc artifacts (opt-level 2 runs
 * HoleCheckElimination inside the frontend):
 *  - seed_loop_body.js: an UNCONDITIONAL store dominates a loop, the arrow's
 *    definefunc is INSIDE the loop body — the store must seed through the
 *    loop header, so only make's write-side throw remains;
 *  - seed_loop_after.js: the same dominating store, the definefunc AFTER the
 *    loop (the zero-iteration path still passes the store) — only make's
 *    write-side throw remains;
 *  - seed_loop_entry.js: the dominating store is in func_main (make's
 *    inherited entry seed), and make has NO local store — the inherited seed
 *    must survive make's loop header — only func_main's write-side throw
 *    remains.
 */
HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_loop_dominated_store_in_body_seeds, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "seed_loop_body.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 1U)
        << "a store dominating the loop must seed a closure defined in the loop body";
}

HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_loop_dominated_store_after_loop_seeds, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "seed_loop_after.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 1U)
        << "a store dominating the loop must seed a closure defined after the loop";
}

HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_loop_inherited_entry_seed_seeds, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "seed_loop_entry.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 1U)
        << "the inherited entry seed must survive the loop header and seed the closure";
}

/*
 * Entry-seed PRECISION, exception shapes (reviewer-requested): the catch
 * handler is entered only by an exception thrown inside the try region, and
 * every region point's must-state contains the region entry's, so a store
 * (or the inherited seed) that dominates the try entry still seeds a closure
 * defined in or after the handler. On REAL es2abc artifacts (opt-level 2):
 *  - seed_try_after.js: an unconditional store before the try, the definefunc
 *    after the try/catch — only make's write-side throw remains;
 *  - seed_catch_body.js: the same store, the definefunc INSIDE the handler —
 *    only make's write-side throw remains;
 *  - seed_catch_return.js: the handler ends with `return` (returnundefined,
 *    which carries no InstFlags::RETURN) and must not contribute a
 *    fallthrough edge to the join after the try/catch — only make's
 *    write-side throw remains;
 *  - seed_try_entry.js: an inherited entry seed survives the try/catch of the
 *    DEFINING function — only func_main's write-side throw remains.
 */
HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_try_store_before_region_seeds_after, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "seed_try_after.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 1U)
        << "a store dominating the try region must seed a closure after the try/catch";
}

HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_catch_handler_closure_seeds, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "seed_catch_body.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 1U)
        << "a store dominating the try region must seed a closure defined in the handler";
}

HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_catch_return_handler_not_falling_through, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "seed_catch_return.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 1U)
        << "a returnundefined-terminated handler must not drag the join after the try/catch to bottom";
}

HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_try_inherited_entry_seed_seeds, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "seed_try_entry.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 1U)
        << "the inherited entry seed must survive the try/catch and seed the closure";
}

/*
 * SOLVER CONVERGENCE regression (P0, found via test262 S12.8_A4_T2 on the
 * ArkSteed VM): a `break LABEL` leaves its continuation as dead code whose
 * while-0 back edge still targets a LIVE loop header. The seed solve used
 * to oscillate between fixpoints on that shape and hang es2abc — the
 * fixture's mere presence in the build pins that the compile terminates.
 * seed_dead_backedge.js also checks the precision side: the store before
 * the loops seeds the closure defined after them (only make's write-side
 * throw remains).
 */
HWTEST_F(CrossModuleHoleCheckE2eTest, e2e_dead_back_edge_compiles_and_seeds, TestSize.Level1)
{
    auto compiled = LoadRealAbc(GRAPH_TEST_ABC_DIR "seed_dead_backedge.abc");
    ASSERT_NE(compiled.prog, nullptr);

    EXPECT_EQ(CountThrowsAllFunctions(*compiled.prog), 1U)
        << "a break's dead continuation with a live back edge must converge and still seed";
}

}  // namespace panda::pandasm
