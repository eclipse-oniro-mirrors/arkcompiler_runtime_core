# Runtime Core bytecode knowledge base

When component structure or features change, update the matching entry guide, topic, implementation
details and affected routes together. The [guide inventory](guides.md) lists the three repository
and runtime hubs and twelve component guides.

## 1. Identify the target

Record the producer, bytecode version and affected stage. The `.abc` suffix alone cannot distinguish
ArkTS-Dyn from ArkTS-Sta. Start with the task below, follow the component guide closest to the
changed path, then consult the detailed workflow for that implementation.
Paths in the tables are relative to `runtime_core/`.

## 2. Task and path routing

| Task and topic | Dynamic entry | Static entry | First distinction |
|---|---|---|---|
| [Inspect or edit through AbcKit](bytecode/abckit.md) | [libabckit](../../libabckit/AGENTS.md) | [Same API](../../libabckit/AGENTS.md) | File mode controls writing. Module target controls language operations. |
| [Reconstruct ABC entities](bytecode/abc2program.md) | [abc2program](../../abc2program/AGENTS.md) | [static_core/abc2program](../../static_core/abc2program/AGENTS.md) | Check who owns the program before following a reference. |
| [Diagnose assembly text or debug positions](bytecode/disassembler.md) | [disassembler](../../disassembler/AGENTS.md) | [static_core/disassembler](../../static_core/disassembler/AGENTS.md) | Select the matching ISA and serializer. |
| [Obfuscate source](bytecode/obfuscation.md) | External [ets_frontend/arkguard](https://gitcode.com/openharmony/arkcompiler_ets_frontend/tree/master/arkguard) | Outside this scope | Source transformations operate on the AST. |
| [Obfuscate bytecode](bytecode/obfuscation.md) | [panda_guard](../../panda_guard/AGENTS.md) | [ark_guard](../../ark_guard/AGENTS.md) | The top-level `ark_guard/` uses the static AbcKit adapter. |
| [Check ABC structure](bytecode/verification.md) | [verifier](../../verifier/AGENTS.md) | [verifier/static_abc_verifier](../../verifier/static_abc_verifier/README.md) | Record the static checker's build flags before interpreting a pass. |
| [Check loaded methods and types](bytecode/verification.md) | Outside this scope | [static_core/verification](../../static_core/verification/AGENTS.md) | Record mode, cache state and skipped checks. |
| [Link or strip static ABC files](bytecode/static-linker.md) | Outside this scope | [static_core/static_linker](../../static_core/static_linker/AGENTS.md) | `--transform-lib` selects a separate hybrid AOP path. |
| [Optimize bytecode](bytecode/bytecode-optimizer.md) | [bytecode_optimizer](../../bytecode_optimizer/AGENTS.md) | [static_core/bytecode_optimizer](../../static_core/bytecode_optimizer/AGENTS.md) | Compare the actual pass order and level for the target. |

## 3. Terms that can lead to the wrong implementation

| Term | How to choose |
|---|---|
| `Program` | For bytecode reconstruction use [abc2program](bytecode/abc2program.md). For textual assembly start with the [disassembler](bytecode/disassembler.md). |
| `frontend`, `target`, `Graph` | Follow [AbcKit dispatch](bytecode/abckit.md) and check handle ownership before editing instructions. |
| ArkGuard, keep rule, name cache | Identify the [source, dynamic bytecode or static bytecode pipeline](bytecode/obfuscation.md) before interpreting a configuration. |
| Verifier | Separate [file structure, deep method checks and runtime semantics](bytecode/verification.md). |
| `arklink`, `ark_link`, `TransformHybrid` | Check [CLI dispatch](bytecode/static-linker.md) before looking for merged output. |
| `isDynamic` | This [optimizer](bytecode/bytecode-optimizer.md) parameter selects behavior within an implementation. Use the owning directory to select tests. |

## 4. Constraints and boundaries

Inherit the [repository constraints](../../AGENTS.md#3-constraints-and-boundaries). Preserve ABC layouts,
opcodes, object layouts, thread models and atomic semantics unless explicitly requested and confirmed.

- Keep target-specific APIs, fixtures and build labels separate. Check both targets for shared contracts.
- Edit source specifications and regenerate outputs. Preserve diagnostics and failing test cases.
- Confirm changes to public APIs, error handling, lifetimes, permissions, verification acceptance,
  trust boundaries or persistent formats before editing. Confirm new dependencies, removal of
  compatibility logic and commands affecting connected devices.
- Limit changes to the request. Check the impact on callers, generated files and compatibility.

## 5. Build and verification

Use the [validation matrix](bytecode/validation.md) for working directories, commands and test registration.
For a behavior change, build the affected target, run the relevant positive and negative cases and
check downstream behavior. For ownership changes include invalid contexts. For build switches compare
the enabled and disabled dependency graphs. For test changes run the changed case and adjacent regressions.

### Done definition

- The changed routes reach their intended implementation and tests.
- The diff contains only intended changes and the knowledge documents match the source.
- The report identifies changed files, commands, outcomes, compatibility impact, risks and missing checks.
  Keep configuration, compilation, test execution and runtime evidence separate.

## 6. Shared workflow policy

Before editing bytecode tools, state the target, task category, documents read, constraints, validation
plan and applicable workflow. Use only available skills that match the task. Keep repository guidance
in English. Investigate failures and rerun the affected checks. Record unresolved failures and missing
prerequisites explicitly.
