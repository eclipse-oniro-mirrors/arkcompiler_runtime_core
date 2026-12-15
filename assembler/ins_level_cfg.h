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

#ifndef ASSEMBLER_INS_LEVEL_CFG_H
#define ASSEMBLER_INS_LEVEL_CFG_H

#include "assembly-function.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace panda::pandasm {

/*
 * Lightweight CFG over a Function's linear ins sequence — no IR, no Graph:
 * the only structure available BEFORE any function is optimized, when
 * pandasm::Ins pointers (the keys of holeCheckVarTable / storeVarTable) are
 * still valid. Extracted from the cross-module hole-check elimination so the
 * bytecode optimizer's entry-seed pre-pass reuses the SAME control flow
 * instead of a linear scan (which cannot tell a store that always executes
 * from one guarded by a branch).
 */

// --- Basic blocks over func.ins (labels are the jump targets) ---

inline constexpr size_t NO_BLOCK = std::numeric_limits<size_t>::max();

struct InsCfgBlock {
    size_t begin {0U};  // first non-label ins index
    size_t end {0U};    // one past the last ins (exclusive)
    std::vector<size_t> preds;
    std::vector<size_t> succs;
    bool catchEntry {false};
    /* For a catch-entry block: the block where its try region begins. The
       handler can only be entered by an exception thrown inside the region,
       and every region point's must-state contains the region entry's, so a
       catchInFromTryEntry solve may start the handler from that block's IN. */
    size_t tryEntry {NO_BLOCK};
    bool isEntry {false};  // function entry block; the dataflow starts here from the entry state
    /* Executable: reachable from the function entry over normal edges, or
       from a catch entry (an exception transfers control there from anywhere
       in the try region). An unreachable block's outgoing edges never
       execute; a seed-channel solve excludes them from must-joins, so a dead
       predecessor (e.g. code after an unconditional break whose back edge
       still targets a live loop header) can neither anchor a loop header's
       intersection to its own bottom state nor inject a late-growing state
       into the live subgraph — both would leave the solve oscillating
       between fixpoints instead of converging. */
    bool reachable {false};
};

/*
 * Instructions that end a basic block. Jumps and the instructions carrying
 * InstFlags::RETURN are covered by their flags; RETURNUNDEFINED and the
 * unconditional `throw` must be recognized explicitly: asm_isapi.rb's
 * `return?` matches only the `return` mnemonic although the ISA declares
 * `properties: [return]` for RETURNUNDEFINED, and no flag marks an
 * unconditional throw at all. CONDITIONAL throws (isa.yaml tag
 * conditional_throw, e.g. throw.undefinedifholewithname) pass control through
 * when they do not fire and must NOT be treated as terminators. Without this,
 * a block ending in RETURNUNDEFINED/THROW gets a spurious fallthrough edge
 * that drags the must-state of the following join down to bottom.
 */
inline bool IsBlockTerminator(const Ins &ins)
{
    return ins.IsJump() || ins.HasFlag(InstFlags::RETURN) || ins.GetOpcode() == Opcode::RETURNUNDEFINED ||
           ins.GetOpcode() == Opcode::THROW;
}

/*
 * Splits func.ins into blocks (labels, jumps and returns as boundaries) and
 * wires the edges. Exception edges are NOT modeled: catch handlers are only
 * marked as catch entries, and a must-dataflow must treat their IN as
 * bottom (an exception can originate anywhere in the try region).
 */
class InsCfgBuilder {
public:
    explicit InsCfgBuilder(const Function &func) : func_(func)
    {
        BuildBlocks();
        if (!blocks_.empty()) {
            blocks_[0U].isEntry = true;  // block 0 is the function entry (first instruction's block)
        }
        if (!conservative_) {
            BuildEdges();
        }
        if (!conservative_) {
            MarkCatchEntries();
        }
        if (!conservative_) {
            MarkReachable();
        }
    }

    const std::vector<InsCfgBlock> &Blocks() const
    {
        return blocks_;
    }

    // True when the CFG could not be fully resolved (unknown jump target /
    // catch label): the caller must not eliminate anything in this function.
    bool Conservative() const
    {
        return conservative_;
    }

private:
    void BuildBlocks()
    {
        size_t current = NewBlock();
        for (size_t i = 0; i < func_.ins.size(); ++i) {
            const auto &ins = func_.ins[i];
            if (ins->IsLabel()) {
                if (blocks_[current].end > blocks_[current].begin) {
                    current = NewBlock();
                }
                labelToBlock_[ins->Label()] = current;
                continue;
            }
            if (blocks_[current].end == blocks_[current].begin) {
                blocks_[current].begin = i;
            }
            blocks_[current].end = i + 1U;
            if (IsBlockTerminator(*ins)) {
                current = NewBlock();
            }
        }
    }

    void BuildEdges()
    {
        for (size_t b = 0; b < blocks_.size(); ++b) {
            if (blocks_[b].begin == blocks_[b].end) {
                continue;
            }
            const auto &last = func_.ins[blocks_[b].end - 1U];
            bool terminated = IsBlockTerminator(*last);
            if (last->IsJump() && !last->Ids().empty()) {
                auto it = labelToBlock_.find(last->Ids()[0U]);
                if (it == labelToBlock_.end()) {
                    conservative_ = true;
                    return;
                }
                AddEdge(b, Resolve(it->second));
            }
            if (!terminated || last->IsConditionalJump()) {
                AddEdge(b, Resolve(b + 1U));
            }
        }
    }

    void MarkCatchEntries()
    {
        for (const auto &cb : func_.catch_blocks) {
            auto it = labelToBlock_.find(cb.catch_begin_label);
            if (it == labelToBlock_.end()) {
                conservative_ = true;
                return;
            }
            auto target = Resolve(it->second);
            if (target >= blocks_.size()) {
                continue;
            }
            blocks_[target].catchEntry = true;
            MarkTryEntry(cb, target);
        }
    }

    /* Records where the handler's try region begins; a missing label leaves
       the catch entry at NO_BLOCK, joining as bottom. */
    void MarkTryEntry(const Function::CatchBlock &cb, size_t target)
    {
        auto tit = labelToBlock_.find(cb.try_begin_label);
        if (tit == labelToBlock_.end()) {
            return;
        }
        auto tryEntry = Resolve(tit->second);
        if (tryEntry < blocks_.size()) {
            blocks_[target].tryEntry = tryEntry;
        }
    }

    /* See InsCfgBlock::reachable — roots are the entry block and every catch
       entry. */
    void MarkReachable()
    {
        std::vector<size_t> queue;
        for (size_t b = 0U; b < blocks_.size(); ++b) {
            if (blocks_[b].isEntry || blocks_[b].catchEntry) {
                blocks_[b].reachable = true;
                queue.push_back(b);
            }
        }
        while (!queue.empty()) {
            const size_t b = queue.back();
            queue.pop_back();
            for (auto s : blocks_[b].succs) {
                if (s < blocks_.size() && !blocks_[s].reachable) {
                    blocks_[s].reachable = true;
                    queue.push_back(s);
                }
            }
        }
    }

    size_t Resolve(size_t b) const
    {
        while (b < blocks_.size() && blocks_[b].begin == blocks_[b].end) {
            ++b;
        }
        return b;
    }

    size_t NewBlock()
    {
        blocks_.emplace_back();
        return blocks_.size() - 1U;
    }

    void AddEdge(size_t from, size_t to)
    {
        if (to >= blocks_.size()) {
            return;  // fallthrough past the last block
        }
        blocks_[from].succs.push_back(to);
        blocks_[to].preds.push_back(from);
    }

    const Function &func_;
    std::vector<InsCfgBlock> blocks_;
    std::unordered_map<std::string, size_t> labelToBlock_;
    bool conservative_ {false};
};

/*
 * A CFG block extended with a dataflow state: the solver's IN/OUT sets.
 * `State` must be default-constructible (the `in`/`out` members are
 * value-initialized before the solve), copy-assignable, and provide
 * operator==.
 */
template <typename State>
struct InsDataflowBlock : InsCfgBlock {
    InsDataflowBlock() = default;

    explicit InsDataflowBlock(const InsCfgBlock &block) : InsCfgBlock(block) {}

    State in;
    State out;
    bool outValid {false};
};

template <typename State>
std::vector<InsDataflowBlock<State>> MakeInsDataflowBlocks(const std::vector<InsCfgBlock> &cfgBlocks)
{
    std::vector<InsDataflowBlock<State>> blocks;
    blocks.reserve(cfgBlocks.size());
    for (const auto &block : cfgBlocks) {
        blocks.emplace_back(block);
    }
    return blocks;
}

/*
 * IN policy of the ins-level must-dataflow, shared by both hole-check
 * consumers:
 *  * catch entry -> bottom by default: exception edges are unmodeled, a
 *    catch handler may run before any block of the body. With
 *    `seedChannel` the handler starts from the IN of the block where its
 *    try region begins instead: an exception can only be thrown inside the
 *    region, every region point's must-state contains the region entry's
 *    must-state (frontend try regions are entered only at try_begin), and
 *    per ECMA a binding initialized before the try stays non-hole at the
 *    handler. Sound only for structured try regions — the seed pre-pass
 *    runs exclusively on frontend-emitted programs, which satisfy that;
 *  * entry block -> `entryState` — the facts guaranteed at function entry —
 *    intersected with the back edges' OUTs. Starting from `entryState`
 *    (rather than joining predecessors alone) matters: a straight-line
 *    function's entry block has no predecessors and would otherwise drop
 *    the inherited entry state. The back-edge intersection is NOT a no-op
 *    in general: from a bottom start (default-constructed states) the
 *    back-edge OUTs start empty, and at the least fixpoint entry facts can
 *    stay lost at the loop header; a consumer that pre-initializes the
 *    reachable blocks to TOP keeps them at the greatest fixpoint (with a
 *    gen-only transfer nothing ever kills an entry fact);
 *  * no predecessors (and not the entry) -> bottom: unreachable block;
 *  * otherwise -> must-join of the predecessor OUTs. In the seed channel a
 *    predecessor that is itself unreachable is EXCLUDED from the join: its
 *    edge never executes, so it constrains nothing (excluding it is sound
 *    and strictly more precise than draining the join with its bottom or
 *    late-growing state). The bottom-policy consumer keeps joining every
 *    predecessor, preserving its established behavior.
 */
template <typename State, typename JoinFn>
State ComputeInsBlockIn(const std::vector<InsDataflowBlock<State>> &blocks, const InsDataflowBlock<State> &bb,
                        const State &entryState, JoinFn joinInPlace, bool seedChannel = false)
{
    if (bb.catchEntry) {
        if (seedChannel && bb.tryEntry != NO_BLOCK && bb.tryEntry < blocks.size()) {
            return blocks[bb.tryEntry].in;
        }
        return State {};
    }
    if (bb.isEntry) {
        State in = entryState;
        for (const auto pred : bb.preds) {
            if (seedChannel && !blocks[pred].reachable) {
                continue;
            }
            joinInPlace(&in, blocks[pred].out);
        }
        return in;
    }
    State in;
    bool joined = false;
    for (const auto pred : bb.preds) {
        if (seedChannel && !blocks[pred].reachable) {
            continue;
        }
        if (!joined) {
            in = blocks[pred].out;
            joined = true;
        } else {
            joinInPlace(&in, blocks[pred].out);
        }
    }
    return in;
}

/*
 * Catch-entry blocks keyed by their try entry, for re-enqueueing when the try
 * entry's state changes: a handler whose IN comes from its try entry is not a
 * successor of that block and must be woken explicitly, or it keeps a stale,
 * possibly larger IN.
 */
template <typename BlockT>
std::unordered_map<size_t, std::vector<size_t>> BuildCatchByTryEntry(const std::vector<BlockT> &blocks)
{
    std::unordered_map<size_t, std::vector<size_t>> catchByTryEntry;
    for (size_t b = 0U; b < blocks.size(); ++b) {
        if (blocks[b].catchEntry && blocks[b].tryEntry != NO_BLOCK) {
            catchByTryEntry[blocks[b].tryEntry].push_back(b);
        }
    }
    return catchByTryEntry;
}

/*
 * Enqueues the target blocks that still need processing. Blocks already
 * queued and label-only blocks are skipped.
 */
template <typename BlockT>
void EnqueueWork(std::vector<size_t> *worklist, std::vector<uint8_t> *queued, const std::vector<BlockT> &blocks,
                 const std::vector<size_t> &targets)
{
    for (auto s : targets) {
        if ((*queued)[s] != 0U || blocks[s].begin == blocks[s].end) {
            continue;
        }
        (*queued)[s] = 1U;
        worklist->push_back(s);
    }
}

/*
 * Forward must-dataflow to fixpoint over InsDataflowBlock<State> using
 * `ComputeInsBlockIn` as the IN policy. `SeedChannel` selects the seed
 * pre-pass's IN policy (catch entries read their try region's entry IN and
 * never-executed predecessors are excluded from joins — see
 * ComputeInsBlockIn); the default keeps the bottom/join-everything policy,
 * which is the cross-module level's behavior.
 *
 * `transfer(const Ins &, State &)` is the per-instruction transfer function.
 * It only has to be MONOTONE: it may be gen-only (the state can only grow
 * along a path) or may kill facts — the cross-module level's TransferIns
 * resets acc/register origins to unknown. `joinInPlace(State *, const
 * State &)` intersects the first argument with the second in place (the
 * must-join of two OUTs).
 *
 * A worklist drives the fixpoint: a block is re-evaluated only when a
 * predecessor's OUT changed (or on the initial seeding). The queue is FIFO —
 * blocks drain in program order, so a straight-line chain of N blocks settles
 * in ~2N transfers instead of the quadratic re-solving a LIFO order causes
 * on such chains. The transfer and join functions are monotone, so the
 * reached fixpoint is the same one a round-robin iteration computes; WHICH
 * one depends on the states the blocks carry when the solve starts. The
 * default-constructed bottom start converges upward to the least fixpoint,
 * which under-approximates the true must-facts — the conservative direction
 * for a consumer that eliminates based on the facts (the cross-module level,
 * whose transfer kills). A consumer that must retain loop-carried facts
 * instead pre-raises the blocks reachable from the entry to TOP, and the
 * same iteration converges downward to the greatest fixpoint (the entry-seed
 * pre-pass does this; see bytecode_optimizer/hole_check_elimination.cpp).
 */
template <typename State, typename TransferFn, typename JoinFn, bool SeedChannel = false>
void SolveInsMustDataflow(std::vector<InsDataflowBlock<State>> &blocks, const Function &func, const State &entryState,
                          TransferFn transfer, JoinFn joinInPlace)
{
    std::vector<uint8_t> queued(blocks.size(), 0U);
    std::vector<size_t> worklist;
    worklist.reserve(blocks.size());
    for (size_t b = 0U; b < blocks.size(); ++b) {
        if (blocks[b].begin == blocks[b].end) {
            continue;
        }
        queued[b] = 1U;
        worklist.push_back(b);
    }
    const auto catchByTryEntry = BuildCatchByTryEntry(blocks);
    size_t head = 0U;
    while (head < worklist.size()) {
        const size_t b = worklist[head];
        ++head;
        queued[b] = 0U;
        auto &bb = blocks[b];
        State in = ComputeInsBlockIn(blocks, bb, entryState, joinInPlace, SeedChannel);
        State out = in;
        for (size_t i = bb.begin; i < bb.end; ++i) {
            transfer(*func.ins[i], out);
        }
        // Only a changed OUT affects the successors; unchanged blocks are skipped.
        if ((in == bb.in) && (out == bb.out) && bb.outValid) {
            continue;
        }
        bb.in = std::move(in);
        bb.out = std::move(out);
        bb.outValid = true;
        EnqueueWork(&worklist, &queued, blocks, bb.succs);
        auto cit = catchByTryEntry.find(b);
        if (cit != catchByTryEntry.end()) {
            EnqueueWork(&worklist, &queued, blocks, cit->second);
        }
    }
}

}  // namespace panda::pandasm

#endif  // ASSEMBLER_INS_LEVEL_CFG_H
