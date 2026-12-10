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

#include "hole_check_elimination.h"

#include "hole_check_target.h"
#include "ins_level_cfg.h"
#include "compiler/optimizer/analysis/loop_analyzer.h"
#include "compiler/optimizer/ir/basicblock.h"
#include "compiler/optimizer/ir/graph.h"
#include "compiler/optimizer/ir/inst.h"
#include "compiler/optimizer/ir/runtime_interface.h"
#include "utils/logger.h"

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>
#include <unordered_set>

namespace panda::bytecodeopt {

using compiler::BasicBlock;
using compiler::Graph;
using compiler::Inst;
using compiler::RuntimeInterface;
using pandasm::HoleCheckTarget;

namespace {

constexpr int STORED_VALUE_INPUT_INDEX = 0;

/*
 * The seed fixpoint iterates once per function-nesting level; each round
 * rescans only the functions whose inherited seed changed, so extra rounds
 * are cheap. Real bundles can nest deeper than the module average
 * (typescript.js needs 7); the cap is a safety bound only — truncating
 * keeps the seeds a sound under-approximation.
 */
constexpr int MAX_SEED_ITERATIONS = 32;

/*
 * True when the function contains an instruction that can seed a nested
 * function (definefunc / definemethod / defineclasswithbuffer). Functions
 * without one can neither consume nor produce seeds: on a real bundle most
 * functions contain none, so this cheap linear scan skips their CFG build
 * and dataflow solve entirely.
 */
bool HasSeedableIns(const pandasm::Function &func)
{
    for (const auto &insp : func.ins) {
        auto op = insp->GetOpcode();
        if (op == pandasm::Opcode::DEFINEFUNC || op == pandasm::Opcode::DEFINEMETHOD ||
            op == pandasm::Opcode::DEFINECLASSWITHBUFFER) {
            return true;
        }
    }
    return false;
}

bool IsHoleCheckThrow(const Inst *inst)
{
    return inst->IsIntrinsic() && inst->CastToIntrinsic()->GetIntrinsicId() ==
                                      RuntimeInterface::IntrinsicId::THROW_UNDEFINEDIFHOLEWITHNAME_PREF_ID16;
}

/*
 * Per-method context: the frontend-recorded tables (throw/store pandasm::Ins
 * -> HoleCheckTarget) and the pc->pandasm::Ins map. Absent when the graph was
 * built without the pandasm Program (no frontend record -> no elimination).
 * `table` maps throws; `storeTable` maps declaration/reassignment stores.
 */
struct HoleCheckCtx {
    const std::unordered_map<const pandasm::Ins *, HoleCheckTarget> *table {nullptr};
    const std::unordered_map<const pandasm::Ins *, HoleCheckTarget> *storeTable {nullptr};
    const std::unordered_map<size_t, pandasm::Ins *> *pc_map {nullptr};
};

/*
 * Look up an instruction's variable identity from the frontend-recorded
 * table (inst PC -> pc_map -> pandasm::Ins -> table) — the absolute varId
 * for lexical / local-module bindings. External imports (ldexternalmodulevar)
 * are not recorded here: their cross-module check is done at ins level in
 * AsmEmitter::EmitPrograms (EliminateCrossModuleHoleChecks).
 */
HoleCheckTarget LookupTarget(const Inst *inst, HoleCheckCtx ctx)
{
    if (ctx.table != nullptr && ctx.pc_map != nullptr) {
        auto pit = ctx.pc_map->find(inst->GetPc());
        if (pit != ctx.pc_map->end() && pit->second != nullptr) {
            auto tit = ctx.table->find(pit->second);
            if (tit != ctx.table->end() && tit->second.IsValid()) {
                return tit->second;
            }
        }
    }
    return HoleCheckTarget::Invalid();
}

/*
 * Look up a store instruction's variable identity from the frontend-recorded
 * storeVarTable (same PC -> pandasm::Ins -> storeTable mechanism as
 * LookupTarget, but for stlexvar/stmodulevar stores). Returns Invalid when the
 * instruction is not a frontend-recorded store.
 */
HoleCheckTarget LookupStoreTarget(const Inst *inst, HoleCheckCtx ctx)
{
    if (ctx.storeTable != nullptr && ctx.pc_map != nullptr) {
        auto pit = ctx.pc_map->find(inst->GetPc());
        if (pit != ctx.pc_map->end() && pit->second != nullptr) {
            auto tit = ctx.storeTable->find(pit->second);
            if (tit != ctx.storeTable->end() && tit->second.IsValid()) {
                return tit->second;
            }
        }
    }
    return HoleCheckTarget::Invalid();
}

// BFS the catch subgraph; return true if any hole-check throw for the same
// variable is reachable from `inst`'s catch handlers.
bool CatchReachableRethrow(const Graph *graph, const Inst *inst, const HoleCheckTarget &target, HoleCheckCtx ctx)
{
    if (!graph->IsInstThrowable(inst)) {
        return false;
    }
    std::unordered_set<const BasicBlock *> visited;
    std::vector<const BasicBlock *> queue;
    for (const auto *catchBb : graph->GetThrowableInstHandlers(inst)) {
        if (catchBb != nullptr) {
            queue.push_back(catchBb);
        }
    }
    while (!queue.empty()) {
        const auto *bb = queue.back();
        queue.pop_back();
        if (bb == nullptr || !visited.insert(bb).second) {
            continue;
        }
        for (const auto *i : bb->Insts()) {
            if (!IsHoleCheckThrow(i)) {
                continue;
            }
            auto t = LookupTarget(i, ctx);
            if (t.IsValid() && t.IsSameObject(target)) {
                return true;
            }
        }
        for (const auto *succ : bb->GetSuccsBlocks()) {
            if (succ != nullptr) {
                queue.push_back(succ);
            }
        }
    }
    return false;
}

/*
 * Transfer function:
 *   * Rule T: a hole-check throw of V -> gen V (if it executed without
 *     throwing, V was non-hole). For a caught throw, only gen when the
 *     catch subgraph does not re-check V.
 *   * Rule S: a declaration/reassignment store of V (stlexvar/stmodulevar
 *     recorded in storeVarTable) -> gen V. The frontend records stores only
 *     for let/const/class bindings, and its emission guarantees the stored
 *     value is non-hole: declaration stores evaluate the RHS first (a prior
 *     throw fires if the RHS reads an uninitialized let/const), and
 *     reassignment stores are preceded by a write-side throw. Per ECMA, once
 *     initialized a binding never becomes hole again, so the store proves V
 *     non-hole for all subsequent points on the fall-through path. Stores do
 *     not throw, so no CatchReachableRethrow guard is needed; the must-analysis
 *     intersection at catch-handler entry correctly withholds the gen on
 *     exception paths where the store did not execute.
 */
void ApplyTransfer(const Inst *inst, std::unordered_set<uint32_t> &nonHole, const Graph *graph, HoleCheckCtx ctx)
{
    if (IsHoleCheckThrow(inst)) {
        auto t = LookupTarget(inst, ctx);
        if (t.IsValid() && (!graph->IsInstThrowable(inst) || !CatchReachableRethrow(graph, inst, t, ctx))) {
            nonHole.insert(t.GetVarId());
        }
        return;
    }
    /*
     * Rule S: gen from declaration/reassignment stores recorded by the
     * frontend. Covers the case where a declaration store and a subsequent
     * read of the same variable are in the SAME function (e.g. `export class
     * A {}` followed by `let b = new A()` in func_main_0) — the entry-seed
     * mechanism only propagates to NESTED functions, not within the same one.
     */
    auto st = LookupStoreTarget(inst, ctx);
    if (st.IsValid()) {
        nonHole.insert(st.GetVarId());
    }
}

// Intersect predecessor OUT sets to compute this block's IN set (forward
// must-analysis: IN = intersection of all predecessor OUT sets).
std::unordered_set<uint32_t> IntersectPredecessorOuts(
    const BasicBlock *bb, const std::unordered_map<const BasicBlock *, std::unordered_set<uint32_t>> &outSets)
{
    const auto &preds = bb->GetPredsBlocks();
    if (preds.empty()) {
        return {};
    }
    auto it = outSets.find(preds[0U]);
    std::unordered_set<uint32_t> inSet = (it != outSets.end()) ? it->second : std::unordered_set<uint32_t> {};
    for (size_t i = 1U; i < preds.size(); ++i) {
        it = outSets.find(preds[i]);
        if (it == outSets.end()) {
            return {};
        }
        const auto &predOut = it->second;
        for (auto sit = inSet.begin(); sit != inSet.end();) {
            if (predOut.count(*sit) != 0U) {
                ++sit;
            } else {
                sit = inSet.erase(sit);
            }
        }
    }
    return inSet;
}

/*
 * Forward must-availability dataflow fixpoint. "V non-hole" is available at a
 * point iff on every path from function entry a witness (a throw of V that
 * already executed) occurs and is not killed. The entry block's IN is the
 * seed (external precondition), not recomputed from preds.
 */
std::unordered_map<const BasicBlock *, std::unordered_set<uint32_t>> ComputeAvailability(
    const Graph *graph, HoleCheckCtx ctx, const std::unordered_set<uint32_t> &entrySeed)
{
    auto *entryBlock = graph->GetStartBlock();
    std::unordered_map<const BasicBlock *, std::unordered_set<uint32_t>> inSets;
    std::unordered_map<const BasicBlock *, std::unordered_set<uint32_t>> outSets;
    bool changed = true;
    while (changed) {
        changed = false;
        for (auto *bb : graph->GetBlocksRPO()) {
            if (bb == nullptr) {
                continue;
            }
            std::unordered_set<uint32_t> inSet;
            if (bb == entryBlock && !entrySeed.empty()) {
                inSet = entrySeed;
            } else {
                inSet = IntersectPredecessorOuts(bb, outSets);
            }
            auto cur = inSet;
            for (auto *inst : bb->Insts()) {
                ApplyTransfer(inst, cur, graph, ctx);
            }
            if (cur != outSets[bb]) {
                outSets[bb] = std::move(cur);
                changed = true;
            }
            inSets[bb] = std::move(inSet);
        }
    }
    return inSets;
}

/*
 * Find throws whose variable is proven non-hole at the load that feeds them.
 * A throw is redundant iff its variable is non-hole at the load (evaluated by
 * replaying the block from IN up to the load).
 */
ArenaVector<Inst *> CollectRedundantThrows(
    const Graph *graph, HoleCheckCtx ctx,
    const std::unordered_map<const BasicBlock *, std::unordered_set<uint32_t>> &inSets)
{
    auto isNonHoleAt = [&graph, &ctx, &inSets](const Inst *load, uint32_t varId) -> bool {
        auto *bb = load->GetBasicBlock();
        if (bb == nullptr) {
            return false;
        }
        auto it = inSets.find(bb);
        auto nonHole = (it != inSets.end()) ? it->second : std::unordered_set<uint32_t> {};
        for (auto *inst : bb->Insts()) {
            if (inst == load) {
                return nonHole.count(varId) != 0U;
            }
            ApplyTransfer(inst, nonHole, graph, ctx);
        }
        return false;
    };

    ArenaVector<Inst *> toRemove(graph->GetLocalAllocator()->Adapter());
    for (auto *bb : graph->GetBlocksRPO()) {
        if (bb == nullptr) {
            continue;
        }
        for (auto *inst : bb->Insts()) {
            if (!IsHoleCheckThrow(inst)) {
                continue;
            }
            auto target = LookupTarget(inst, ctx);
            if (!target.IsValid()) {
                continue;
            }
            auto *load = inst->GetInput(STORED_VALUE_INPUT_INDEX).GetInst();
            if (load != nullptr && isNonHoleAt(load, target.GetVarId())) {
                toRemove.push_back(inst);
            }
        }
    }
    return toRemove;
}

/*
 * The seed dataflow state: a bitset over the scan's varId universe (the
 * inherited seed ∪ the function's storeVarTable varIds — over a thousand ids
 * for the nested closures of a large bundle). The state is copied and joined
 * per block per solver pass, which with node-based sets meant an allocation
 * per element per pass; the bitset turns those into a few machine words. The
 * encoding is a vector of uint64_t words with no trailing zero word; a bit
 * index at or beyond the vector is a fact that does not hold, so a shorter
 * state is simply one that knows fewer facts and joins conservatively.
 */
class SeedBits {
public:
    SeedBits() = default;

    static SeedBits AllOnes(size_t wordCount)
    {
        SeedBits bits;
        bits.words_.assign(wordCount, ~uint64_t {0U});
        return bits;
    }

    void Set(size_t index)
    {
        const size_t word = index >> 6U;
        if (word >= words_.size()) {
            words_.resize(word + 1U, 0U);
        }
        words_[word] |= uint64_t {1U} << (index & 63U);
    }

    bool Test(size_t index) const
    {
        const size_t word = index >> 6U;
        return word < words_.size() && ((words_[word] >> (index & 63U)) & 1U) != 0U;
    }

    bool operator==(const SeedBits &other) const
    {
        return words_ == other.words_;
    }

    bool operator!=(const SeedBits &other) const
    {
        return !(*this == other);
    }

private:
    friend void JoinSeedBits(SeedBits *state, const SeedBits &other);

    std::vector<uint64_t> words_;
};

const SeedBits EMPTY_SEED {};

/*
 * Must-join of the bitset states: intersect `other` into `state` in place.
 * Words beyond either vector's end are facts that do not hold, so the join
 * intersects over the shorter length and drops the rest, then drops trailing
 * zero words to keep the encoding normalized.
 */
void JoinSeedBits(SeedBits *state, const SeedBits &other)
{
    if (state->words_.size() > other.words_.size()) {
        state->words_.resize(other.words_.size());
    }
    for (size_t i = 0U; i < state->words_.size(); ++i) {
        state->words_[i] &= other.words_[i];
    }
    while (!state->words_.empty() && state->words_.back() == 0U) {
        state->words_.pop_back();
    }
}

/*
 * Rule S transfer at ins level: a declaration/reassignment store recorded by
 * the frontend in storeVarTable gens the varId into the non-hole set. The
 * opcode check runs before the table lookup: without it the lookup executed
 * for EVERY instruction of every seeding function on every solver pass, which
 * dominated the pre-pass runtime on large bundles.
 */
struct StoreTransfer {
    const std::unordered_map<const pandasm::Ins *, HoleCheckTarget> *storeTable {nullptr};
    const std::unordered_map<uint32_t, size_t> *varIndex {nullptr};

    static bool IsVarStore(const pandasm::Ins &ins)
    {
        auto op = ins.GetOpcode();
        return op == pandasm::Opcode::STLEXVAR || op == pandasm::Opcode::WIDE_STLEXVAR ||
               op == pandasm::Opcode::DEPRECATED_STLEXVAR || op == pandasm::Opcode::STMODULEVAR ||
               op == pandasm::Opcode::WIDE_STMODULEVAR;
    }

    void operator()(const pandasm::Ins &ins, SeedBits &state) const
    {
        if (storeTable == nullptr || !IsVarStore(ins)) {
            return;
        }
        auto tit = storeTable->find(&ins);
        if (tit != storeTable->end() && tit->second.IsValid()) {
            auto iit = varIndex->find(tit->second.GetVarId());
            if (iit != varIndex->end()) {
                state.Set(iit->second);
            }
        }
    }
};

/*
 * Insert a seed for a function NAME. The same name can be defined at several
 * program points (the same name referenced by two definefunc sites, or a
 * method of a class literalarray referenced by several
 * defineclasswithbuffer sites): the closure created at ANY of those points
 * runs with this seed, so only a fact available at EVERY point may be
 * claimed — the sound seed is the INTERSECTION of the per-point must-sets.
 * (Assignment semantics would let the last site win, which is unsound for
 * the closures created at the earlier sites.)
 *
 * A definition point that is itself not provably executed (dead code, or a
 * catch handler reachable only through an exception) contributes to the
 * intersection only what its own bottom-started state proves — typically
 * the empty set. That can shrink the name's seed and lose an optimization,
 * but never claims a fact the live sites did not prove, so it stays sound.
 */
void InsertSeed(std::unordered_map<std::string, SeedBits> *seeds, const std::string &name, const SeedBits &nonHole)
{
    auto [it, inserted] = seeds->try_emplace(name, nonHole);
    if (!inserted) {
        JoinSeedBits(&it->second, nonHole);
    }
}

/*
 * Seed methods defined in a class literalarray (defineclasswithbuffer).
 */
void SeedClassMethodsFromLiteralArray(const pandasm::Program *prog, const std::string &litId, const SeedBits &nonHole,
                                      std::unordered_map<std::string, SeedBits> *seeds)
{
    auto litIt = prog->literalarray_table.find(litId);
    if (litIt == prog->literalarray_table.end()) {
        return;
    }
    for (const auto &lit : litIt->second.literals_) {
        if (lit.tag_ != panda_file::LiteralTag::METHOD && lit.tag_ != panda_file::LiteralTag::GETTER &&
            lit.tag_ != panda_file::LiteralTag::SETTER && lit.tag_ != panda_file::LiteralTag::GENERATORMETHOD &&
            lit.tag_ != panda_file::LiteralTag::ASYNCGENERATORMETHOD) {
            continue;
        }
        const auto *methodName = std::get_if<std::string>(&lit.value_);
        if (methodName != nullptr) {
            InsertSeed(seeds, *methodName, nonHole);
        }
    }
}

/*
 * Snapshot `nonHole` as the entry seed of the function(s) defined by a
 * definefunc / definemethod / defineclasswithbuffer ins. Returns whether
 * `ins` was such a function definition. Opcode comparison is numeric:
 * this runs for every instruction of every function on each fixpoint
 * round, and OpcodeToString() would allocate a string per call.
 */
bool SeedDefinedFunction(const pandasm::Program *prog, const pandasm::Ins *ins, const SeedBits &nonHole,
                         std::unordered_map<std::string, SeedBits> *seeds)
{
    auto op = ins->GetOpcode();
    if (op == pandasm::Opcode::DEFINEFUNC || op == pandasm::Opcode::DEFINEMETHOD) {
        const auto &ids = ins->Ids();
        if (!ids.empty()) {
            InsertSeed(seeds, ids[0U], nonHole);
        }
        return true;
    }
    if (op == pandasm::Opcode::DEFINECLASSWITHBUFFER) {
        const auto &ids = ins->Ids();
        if (!ids.empty()) {
            InsertSeed(seeds, ids[0U], nonHole);
        }
        if (ids.size() > 1U) {
            SeedClassMethodsFromLiteralArray(prog, ids[1U], nonHole, seeds);
        }
        return true;
    }
    return false;
}

/*
 * Pre-solve initialization of the seed dataflow to TOP.
 *
 * A must-analysis has to iterate from TOP DOWN to the greatest fixpoint.
 * The solver's default-constructed bottom start converges to the LEAST
 * fixpoint instead, where a loop header's IN — the intersection of the
 * forward edge's OUT with the back edge's OUT, which starts empty —
 * permanently loses every fact not re-gen'd inside the loop. Both an
 * unconditional store BEFORE the loop and the inherited entrySeed are lost
 * that way for a definefunc inside (or after) the loop: sound, but a
 * precision regression (the old linear scan still eliminated those).
 *
 * TOP is the universe entrySeed ∪ every storeVarTable varId (the transfer
 * gens only from those). Only blocks the builder marked reachable are
 * raised (see InsCfgBlock::reachable): an unreachable block must stay
 * bottom so a dead definefunc cannot pollute the seed of a name that is
 * also defined on a live path (a dead cycle of blocks would otherwise keep
 * its TOP initialization forever — its blocks have predecessors, so no IN
 * policy forces them down).
 */
template <typename State>
void InitTopStates(std::vector<pandasm::InsDataflowBlock<State>> &blocks, const State &top)
{
    for (auto &bb : blocks) {
        if (bb.reachable && bb.begin != bb.end) {
            bb.in = top;
            bb.out = top;
            bb.outValid = true;
        }
    }
}

/*
 * The varId universe shared by the whole pre-pass: every fact it can claim
 * originates from a storeVarTable entry, so the union of those varIds over
 * the program is a complete domain. All states — block IN/OUTs, snapshots,
 * contributions, accumulated seeds — are bitsets over it (see SeedBits), and
 * only the final outSeeds is materialized back into sets.
 */
struct VarUniverse {
    std::vector<uint32_t> ids;                     // sorted, unique
    std::unordered_map<uint32_t, size_t> indexOf;  // varId -> bit index
    size_t Words() const
    {
        return (ids.size() + 63U) >> 6U;
    }
};

/*
 * The seed channel's entry into the shared solver: same call shape as Level
 * 2's, with the seed-channel IN policy (the template argument; the default
 * is the cross-module level's bottom/join-everything policy).
 */
template <typename State, typename TransferFn, typename JoinFn>
void SolveSeedDataflow(std::vector<pandasm::InsDataflowBlock<State>> &blocks, const pandasm::Function &func,
                       const State &entryState, TransferFn transfer, JoinFn joinInPlace)
{
    // The template argument selects the seed-channel IN policy.
    pandasm::SolveInsMustDataflow<State, TransferFn, JoinFn, true>(blocks, func, entryState, transfer, joinInPlace);
}

/*
 * Scan one function: solve the CFG must-availability of non-hole varIds
 * (entry state = the function's inherited seed, transfer = Rule S stores from
 * storeVarTable) with the shared ins-level dataflow — initialized to TOP so
 * loop-carried facts survive the loop headers (see InitTopStates) — then
 * snapshot the available set at each definefunc/defineclasswithbuffer's
 * PROGRAM POINT as the defined function's entry seed. The snapshots land in
 * `outSnapshots` (intersected per defined name), NOT in the global seed map:
 * the caller decides how the per-function contributions combine.
 *
 * Soundness: the closure of a definefunc exists only after the enclosing
 * function executed up to that definefunc, and the must-analysis guarantees
 * every witnessing store executed on every path there; per ECMA a binding
 * never becomes hole again once initialized. A store that merely PRECEDES the
 * definefunc in linear instruction order (e.g. guarded by a branch that is
 * not taken, or by a loop that runs zero times) proves nothing — this is
 * exactly what the previous linear scan got wrong. The TOP start does not
 * weaken that: a fact survives only the intersection at a join/loop header,
 * so a store guarded by a branch (or by a zero-iteration loop) still fails
 * to reach a definefunc on another path.
 *
 * The solve passes catchInFromTryEntry: catch handlers start from the IN of
 * their try region's entry block instead of bottom, so a store (or the
 * inherited seed) before the try still seeds a closure defined in or after
 * the handler.
 */
void ScanFunction(const pandasm::Program *prog, const pandasm::Function &func, const SeedBits &entrySeed,
                  const VarUniverse &universe, std::unordered_map<std::string, SeedBits> *outSnapshots)
{
    StoreTransfer transfer {&func.storeVarTable, &universe.indexOf};

    pandasm::InsCfgBuilder builder(func);
    if (builder.Conservative()) {
        /*
         * Control flow could not be resolved: only the inherited seed may
         * propagate (it holds at function entry, hence at every later
         * program point); locally-derived stores cannot be proven executed.
         */
        for (const auto &insp : func.ins) {
            SeedDefinedFunction(prog, insp.get(), entrySeed, outSnapshots);
        }
        return;
    }
    auto blocks = pandasm::MakeInsDataflowBlocks<SeedBits>(builder.Blocks());
    InitTopStates(blocks, SeedBits::AllOnes(universe.Words()));
    SolveSeedDataflow(blocks, func, entrySeed, transfer, JoinSeedBits);
    for (const auto &bb : blocks) {
        if (bb.begin == bb.end) {
            continue;
        }
        SeedBits cur = bb.in;
        for (size_t i = bb.begin; i < bb.end; ++i) {
            const auto *ins = func.ins[i].get();
            if (SeedDefinedFunction(prog, ins, cur, outSnapshots)) {
                continue;
            }
            transfer(*ins, cur);
        }
    }
}

}  // namespace

bool HoleCheckElimination::RunImpl()
{
    auto *graph = GetGraph();

    HoleCheckCtx ctx;
    std::string funcName;
    if (iface_ != nullptr && iface_->IsMapsSet() && iface_->GetProgram() != nullptr) {
        ctx.pc_map = iface_->GetPcInsMap();
        auto offset = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(graph->GetMethod()));
        funcName = iface_->GetMethodIdByOffset(offset);
        auto *prog = iface_->GetProgram();
        auto fit = prog->function_table.find(funcName);
        if (fit != prog->function_table.end()) {
            ctx.table = &fit->second.holeCheckVarTable;
            ctx.storeTable = &fit->second.storeVarTable;
        }
    }

    std::unordered_set<uint32_t> entrySeed;
    if (ctx.table != nullptr && !funcName.empty() && iface_ != nullptr) {
        entrySeed = iface_->GetEntryNonHoleSeeds(funcName);
    }

    auto inSets = ComputeAvailability(graph, ctx, entrySeed);
    auto toRemove = CollectRedundantThrows(graph, ctx, inSets);

    for (auto *inst : toRemove) {
        LOG(DEBUG, BYTECODE_OPTIMIZER) << "HoleCheckElimination removes throw.undefinedifholewithname";
        auto *load = inst->GetInput(STORED_VALUE_INPUT_INDEX).GetInst();
        inst->GetBasicBlock()->RemoveInst(inst);
        /*
         * After removing the throw, its feeding load (a pure ldlexvar /
         * ldlocalmodulevar / ldexternalmodulevar that existed solely to supply
         * the throw's accumulator input) is dead; remove it too.
         */
        if (load != nullptr && !load->HasUsers() && !load->CanThrow()) {
            load->GetBasicBlock()->RemoveInst(load);
        }
    }

    return !toRemove.empty();
}

void HoleCheckElimination::InvalidateAnalyses()
{
    GetGraph()->InvalidateAnalysis<compiler::LoopAnalyzer>();
    InvalidateBlocksOrderAnalyzes(GetGraph());
}

// --- Opt 2 seed cache ---

/*
 * The functions whose scan can produce or update seeds: those containing a
 * definefunc / definemethod / defineclasswithbuffer instruction (see
 * HasSeedableIns).
 */
std::vector<std::pair<const std::string *, const pandasm::Function *>> CollectSeeders(const pandasm::Program &prog)
{
    std::vector<std::pair<const std::string *, const pandasm::Function *>> seeders;
    for (auto &[name, func] : prog.function_table) {
        if (HasSeedableIns(func)) {
            seeders.emplace_back(&name, &func);
        }
    }
    return seeders;
}

/* The program-wide varId universe (see VarUniverse). */
VarUniverse BuildVarUniverse(const pandasm::Program &prog)
{
    VarUniverse universe;
    for (const auto &[name, func] : prog.function_table) {
        for (const auto &store : func.storeVarTable) {
            if (store.second.IsValid()) {
                universe.ids.push_back(store.second.GetVarId());
            }
        }
    }
    std::sort(universe.ids.begin(), universe.ids.end());
    universe.ids.erase(std::unique(universe.ids.begin(), universe.ids.end()), universe.ids.end());
    universe.indexOf.reserve(universe.ids.size());
    for (size_t i = 0U; i < universe.ids.size(); ++i) {
        universe.indexOf.emplace(universe.ids[i], i);
    }
    return universe;
}

/*
 * One fixpoint round: rescan every pending function with its current
 * inherited seed and replace its snapshots in the contribution table.
 * Returns the names whose contributions were touched.
 */
std::unordered_set<std::string> ScanPendingFunctions(
    const pandasm::Program *prog, const std::vector<std::pair<const std::string *, const pandasm::Function *>> &pending,
    const std::unordered_map<std::string, SeedBits> &seeds, const VarUniverse &universe,
    std::unordered_map<std::string, std::unordered_map<std::string, SeedBits>> *contributions)
{
    std::unordered_set<std::string> touched;
    for (const auto &[name, func] : pending) {
        auto seedIt = seeds.find(*name);
        const SeedBits &entrySeed = seedIt != seeds.end() ? seedIt->second : EMPTY_SEED;
        std::unordered_map<std::string, SeedBits> snapshots;
        ScanFunction(prog, *func, entrySeed, universe, &snapshots);
        for (auto &[defined, snapshot] : snapshots) {
            (*contributions)[defined][*name] = std::move(snapshot);
            touched.insert(defined);
        }
    }
    return touched;
}

/*
 * Recompute the seed of every touched name as the intersection of its
 * contributions. Returns the next round's pending set: the functions whose
 * own name's seed changed (their snapshots depend on it).
 */
/* Stores the recomputed seed; returns whether it changed. */
bool UpdateSeed(const std::string &defined, SeedBits merged, std::unordered_map<std::string, SeedBits> *seeds)
{
    auto it = seeds->find(defined);
    if ((it == seeds->end()) || (it->second != merged)) {
        if (it == seeds->end()) {
            seeds->emplace(defined, std::move(merged));
        } else {
            it->second = std::move(merged);
        }
        return true;
    }
    return false;
}

/* Adds every seeding function named `defined` to the next round's pending set. */
void AppendPending(const std::string &defined,
                   const std::vector<std::pair<const std::string *, const pandasm::Function *>> &seeders,
                   std::vector<std::pair<const std::string *, const pandasm::Function *>> *pending)
{
    for (const auto &seeder : seeders) {
        if (*seeder.first == defined) {
            pending->push_back(seeder);
        }
    }
}

std::vector<std::pair<const std::string *, const pandasm::Function *>> RecomputeSeeds(
    const std::unordered_set<std::string> &touched,
    const std::unordered_map<std::string, std::unordered_map<std::string, SeedBits>> &contributions,
    const std::vector<std::pair<const std::string *, const pandasm::Function *>> &seeders,
    std::unordered_map<std::string, SeedBits> *seeds)
{
    std::vector<std::pair<const std::string *, const pandasm::Function *>> pending;
    for (const auto &defined : touched) {
        SeedBits merged;
        bool first = true;
        for (const auto &entry : contributions.at(defined)) {
            if (first) {
                merged = entry.second;
                first = false;
            } else {
                JoinSeedBits(&merged, entry.second);
            }
        }
        if (UpdateSeed(defined, std::move(merged), seeds)) {
            AppendPending(defined, seeders, &pending);
        }
    }
    return pending;
}

/* Materialize the accumulated bitset seeds back into the output map. */
void PublishSeeds(const std::unordered_map<std::string, SeedBits> &seeds, const VarUniverse &universe,
                  std::unordered_map<std::string, std::unordered_set<uint32_t>> *outSeeds)
{
    for (const auto &[name, bits] : seeds) {
        std::unordered_set<uint32_t> ids;
        for (size_t i = 0U; i < universe.ids.size(); ++i) {
            if (bits.Test(i)) {
                ids.insert(universe.ids[i]);
            }
        }
        outSeeds->emplace(name, std::move(ids));
    }
}

void ComputeEntryNonHoleSeeds(pandasm::Program *prog, BytecodeOptIrInterface *iface,
                              std::unordered_map<std::string, std::unordered_set<uint32_t>> *outSeeds)
{
    if (prog == nullptr || iface == nullptr || outSeeds == nullptr) {
        return;
    }
    /*
     * Fixpoint over the definition graph: a function's snapshots depend only
     * on its own instructions and its inherited seed (the seed accumulated
     * for its own name), and each snapshot grows monotonically with the
     * inherited seed, so a function needs rescanning only when its inherited
     * seed changed since its last scan — skipping it leaves its
     * contribution exactly what a full round would recompute. The first
     * round scans every function that can seed (contains a define* ins; the
     * rest are skipped entirely), later rounds only the functions whose
     * inherited seed changed, which on deep bundles keeps the per-round cost
     * proportional to the actual seed propagation instead of a full rescan.
     *
     * Contributions are kept per (defined name, defining function) and the
     * seed of a name is the intersection over its contributions — the same
     * per-name intersection a full-round recomputation computes, so the
     * fixpoint is identical; only the work to reach it differs. The result
     * is written into the caller-owned `outSeeds` (a per-program stack local
     * in OptimizePandaFile). No global/static cache: multiple files are
     * optimized concurrently on different threads, so any shared cache would
     * race.
     */
    const auto seeders = CollectSeeders(*prog);
    if (seeders.empty()) {
        outSeeds->clear();
        return;
    }
    const VarUniverse universe = BuildVarUniverse(*prog);

    std::unordered_map<std::string, std::unordered_map<std::string, SeedBits>> contributions;
    std::unordered_map<std::string, SeedBits> seeds;
    auto pending = seeders;
    int maxIterations = MAX_SEED_ITERATIONS;
    while (!pending.empty() && maxIterations-- > 0) {
        const auto touched = ScanPendingFunctions(prog, pending, seeds, universe, &contributions);
        pending = RecomputeSeeds(touched, contributions, seeders, &seeds);
    }
    PublishSeeds(seeds, universe, outSeeds);
}

}  // namespace panda::bytecodeopt
