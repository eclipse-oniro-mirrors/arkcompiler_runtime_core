# Hole Check Elimination

Redundant `throw.undefinedifholewithname` (TDZ check) elimination, implemented
at two levels: intra-function (bytecode optimizer, IR dataflow) and
cross-module (assembler, pandasm ins-level dataflow in `EmitPrograms`).

## Background

`throw.undefinedifholewithname` checks whether the accumulator holds the hole
sentinel; if so it throws `ReferenceError`, otherwise it passes the value
through. The frontend emits it after any `ldlexvar` / `ldlocalmodulevar` /
`ldexternalmodulevar` whose initialization status it cannot prove
syntactically (the temporal dead zone).

Per ECMA, a lexical binding is hole only until its declaration executes;
afterwards it never becomes hole again. A catch handler cannot re-hole a
variable. This is the soundness basis for both levels.

## Level 1 — Intra-function (bytecode optimizer)

`HoleCheckElimination` is an `Optimization` pass in
`bytecode_optimizer/optimize_bytecode.cpp`, inside `RunOptimizations`:

```
Cleanup -> ConstantPropagation + BranchElimination -> HoleCheckElimination
  -> ValNum -> Lowering -> MoveConstants -> Cleanup -> RegAccAlloc -> RegAlloc -> RegEncoder
```

### Variable identity

The frontend assigns each binding a module-level `var_id` (shared across all
functions of the module via `CompilerContext::AssignVarId`). At emit time the
`ThrowUndefinedIfHole(node, var)` overload records the target
(`HoleCheckTarget::ForId(kind, var_id)`) into a per-`PandaGen` map; the emitter
propagates it into `pandasm::Function::holeCheckVarTable` (throw entries) and
`storeVarTable` (store entries), both non-serialized. At optimization time the
pass reads the table through `BytecodeOptIrInterface` (throw PC -> pc_map ->
`pandasm::Ins*` -> table).

### Entry seed (cross-function)

`ComputeEntryNonHoleSeeds` is a pre-pass that runs BEFORE any function is
optimized (at that point the pandasm `Ins*` keys of the var tables are still
valid, and no `compiler::Graph` exists yet). It scans the functions that can
seed — those containing a `definefunc` / `definemethod` /
`defineclasswithbuffer` instruction (the others are skipped entirely) — with
the shared ins-level CFG (`InsCfgBuilder` + `SolveInsMustDataflow` from
`assembler/ins_level_cfg.h`, the same control flow the cross-module level
uses): per function it solves a must-availability dataflow whose entry state
is the function's inherited seed and whose transfer gens `var_id`s from
`stlexvar` / `stmodulevar`, then snapshots the available set at each
`definefunc` / `defineclasswithbuffer`'s program point as the defined
function's entry seed. The solve starts from TOP (the universe: inherited
seed ∪ all `storeVarTable` varIds) and converges down to the greatest
fixpoint, restricted to the blocks reachable from the function entry — a
bottom start would converge to the least fixpoint and drop loop-carried
facts at the loop headers (a store dominating a loop, or the inherited seed
itself, would no longer seed a closure defined inside or after the loop).
Unreachable blocks stay bottom. Catch handlers start from the IN of their
try region's entry block instead of bottom: an exception can only be thrown
inside the region and every region point's must-state contains the region
entry's, so a store (or the inherited seed) before the try still seeds a
closure defined in or after the handler. `returnundefined` and the
unconditional `throw` are recognized as block terminators (their InstFlags
do not say so — see `IsBlockTerminator`), so a handler ending in `return`
does not contribute a spurious fallthrough edge to the join after the
try/catch. A name defined at several program points is seeded with the
INTERSECTION of the per-point snapshots (sound for the closure created at
every site). The fixpoint is incremental: a function's snapshots depend only
on its own instructions and its inherited seed, so a round rescans only the
functions whose inherited seed changed since their last scan — the first
round pays for every seeding function, later rounds only for actual seed
propagation. Soundness: the closure of a `definefunc` exists only after the
enclosing function executed up to it, and the must-analysis guarantees the
witnessing store executed on EVERY path there — a store that merely precedes
the `definefunc` in linear order (e.g. guarded by a branch that is not taken,
or by a loop that runs zero times) proves nothing. The seed is published via
`BytecodeOptIrInterface::SetEntryNonHoleSeeds` — a per-program stack local,
never global. When the CFG cannot be resolved (`Conservative()`), only the
inherited seed propagates.

### Forward must-availability dataflow

The pass computes IN/OUT sets of non-hole `var_id`s per basic block (IN =
intersection of predecessor OUTs; entry block IN = the seed). A throw is
redundant when its `var_id` is in the IN set at the load point (replayed block
from IN to the load).

### Rule T (prior throw)

A `throw.undefinedifholewithname` that executed without throwing proves its
slot non-hole. So a later throw for the same `var_id` on a dominated path is
redundant. For caught throws, `CatchReachableRethrow` guards soundness: it
BFSes the catch subgraph and only gens the slot when no throw for the same
variable is reachable from the catch handlers.

### Dead load removal

After removing a throw, its feeding pure load (`ldlexvar` /
`ldlocalmodulevar` with no other users and `!CanThrow`) is also removed.

## Level 2 — Cross-module (assembler, ins-level dataflow)

`EliminateCrossModuleHoleChecks` runs in `AsmEmitter::EmitPrograms` (merge-abc
path, release only — `!isDebug`). It operates on `pandasm::Program` ins
directly, no bytecode optimizer involved.

### Import graph

`ForEachModuleLiteral` enumerates each program's module records (two layouts:
merge-abc `moduleRecordIdx` field, or single-file `_ESModuleRecord` keyed by
source path). `ParseModuleLiteral` decodes the module-request and regular-import
sections from the literal array. `ModulePathToRecordName` maps paths to record
names. The result is an `ImportGraph`: record name -> (external slot -> {source
record, local name}).

### Must-definition dataflow on ins

A `CfgBuilder` splits `func.ins` into basic blocks (labels, jumps, returns as
boundaries; catch entries marked). `SolveDataflow` drives the fixpoint with a
worklist (a block is re-evaluated only when a predecessor's OUT changed): per
block, `FlowState` tracks the accumulator's origin (`ValueOrigin`: known
external slot, or unknown) and each register's origin, plus a `proven` set of
slots proven non-hole by a prior throw (Rule T at ins level). Join = field-wise
equality (must); catch entries start all-unknown, so gen inside try cannot
pollute handlers.

### Elimination

A throw is removable when its acc origin is a known external slot and either:
1. The import is acyclic (`AnalyzeImportCycles` precomputes, once per merged
   program in O(V+E), each import edge's verdict and caches it on the
   `ImportInfo`: "source reaches back to the importer" is same-SCC (Tarjan),
   lazy-reexport pollution and absent-non-SDK reachability are backward
   reachability passes; the per-throw check reads the cached flag in O(1).
   Unknown records are treated as cyclic — conservative).
2. The slot is in the `proven` set (Rule T: a prior throw of the same slot
   executed without firing).

### Parallel elimination stage

Collection and the cycle analysis are global and serial. The per-function
elimination reads only those frozen results and mutates exactly one `Function`
per task, so `EliminateCrossModuleHoleChecks` runs that stage on
`panda::WorkerQueue` worker threads when `threadCount > 1` (EmitPrograms
passes `emitterConfig.fileThreadCount`; the default argument is serial).
Bytecode output is identical to the serial path and scheduling-independent.

Only the throw is removed — it passes the acc value through, which stays live.
Dead-load cleanup: if the throw's feeding `ldexternalmodulevar` has no spill
(`sta` in between) and the next surviving instruction overwrites acc without
reading it (or the function ends), the load is also removed.

### Single-module fallback

For programs with a single module record, unmangled function names (no
`record.` prefix) are attributed to that record via the trie-based
`OwnerRecordResolver` fallback (longest record-name prefix followed by '.',
one O(name-length) query per function instead of a graph scan).

## Source layout

| File | Purpose |
|------|---------|
| `assembler/ins_level_cfg.h` | Shared ins-level lightweight CFG (`InsCfgBuilder`) + generic must-dataflow (`SolveInsMustDataflow`) |
| `assembler/cross_module_hole_check.{h,cpp}` | Level 2: ins-level dataflow, import graph, cycle detection, dead-load cleanup |
| `assembler/hole_check_target.h` | `HoleCheckTarget`: uniform identity (kind + var_id), `IsSameObject` by var_id |
| `assembler/assembly-function.h` | `holeCheckVarTable` / `storeVarTable` (non-serialized) |
| `assembler/assembly-emitter.cpp` | `EmitPrograms` calls `EliminateCrossModuleHoleChecks` (release only) |
| `bytecode_optimizer/hole_check_elimination.{h,cpp}` | Level 1: IR dataflow pass, `ComputeEntryNonHoleSeeds` |
| `bytecode_optimizer/optimize_bytecode.cpp` | `RunOptimizations` wiring; `OptimizePandaFile` seed pre-pass |
| `bytecode_optimizer/ir_interface.h` | `EntryNonHoleSeeds` type, `SetEntryNonHoleSeeds` / `GetEntryNonHoleSeeds` |
| `ets_frontend/.../pandagen.{h,cpp}` | `ThrowUndefinedIfHole(node, var)` records target; `AssignVarId` delegates to `CompilerContext` |
| `ets_frontend/.../compilerContext.h` | `AssignVarId`: per-module var_id assignment (thread-safe) |
| `ets_frontend/.../regAllocator.h` | `EmitAndGet`: returns emitted IRNode for metadata attachment |
| `ets_frontend/.../emitter.cpp` | Propagates `holeCheckVars_` into `holeCheckVarTable` / `storeVarTable` |
| `ets_frontend/.../lexenv.cpp` | Call sites pass `var` to `ThrowUndefinedIfHole` |

## Testing

| Suite | What |
|-------|------|
| `BytecodeOptimizerTest` | Level 1 scenarios via `hole_check_elimination_test.cpp` + `holeCheckElim.js` |
| `CrossModuleHoleCheckE2eTest` | Level 2 + entry-seed e2e on REAL es2abc artifacts (opt-level 2): conditional/loop stores must not seed (throws kept), dominating stores must seed (throws removed) |
| `DisasmHoleCheckTest` (1 test) | End-to-end: compile `hole-check.js` with opt-level 2, disassemble, compare golden `.pa` |
| `Abc2ProgScriptTest` (39 tests) | abc2program golden regression (release line-number expected files updated) |
| `test262 es2021` | 19749/19749 |
