# disassembler: dynamic and static assembly output

## 1. Project overview

This topic describes disassembler within the bytecode toolchain. Read the target-specific component guide before editing.

## 2. Code map

| Target | Directory | Risk |
|---|---|---|
| Dynamic | [disassembler](../../../disassembler/) | 🟡 References and output behavior |
| Static | [static_core/disassembler](../../../static_core/disassembler/) | 🟡 References and output behavior |

## 3. Knowledge routing

| Task | Read first |
|---|---|
| Dynamic: constraints | [Component guide](../../../disassembler/AGENTS.md) |
| Dynamic: implementation | [disassembler.cpp](../../../disassembler/disassembler.cpp) |
| Dynamic: dependencies | [Build definition](../../../disassembler/BUILD.gn) |
| Static: constraints | [Component guide](../../../static_core/disassembler/AGENTS.md) |
| Static: implementation | [disassembler.cpp](../../../static_core/disassembler/disassembler.cpp) |
| Static: dependencies | [Build definition](../../../static_core/disassembler/BUILD.gn) |
| disassembler: detailed workflow | [Implementation guide](details/dynamic/disassembler.md) |
| static_core/disassembler: detailed workflow | [Implementation guide](details/static/disassembler.md) |

## 4. Constraints and boundaries

| Property | Dynamic | Static |
|---|---|---|
| Namespace | `panda::disasm` | `ark::disasm` |
| CLI target | `ark_disasm` | `arkts_disasm` |
| Library target | `arkdisassembler` | `arktsdisassembler` |

Each implementation reconstructs and serializes its own assembly representation using its ISA, metadata, and debug support. Disassembler and abc2program are distinct entry points; do not infer a call relationship from their similar outputs.

### 4.1 Do not

- Do not mix target APIs, namespaces, build labels, or baselines.
- Do not hand-edit generated code; update its source specification.
- Do not suppress diagnostics or bypass checks to make tests pass.
- Do not perform unrelated refactoring or formatting.
- Do not report unexecuted validation as passed.

### 4.2 Ask before

- Confirm public API, error-contract, or lifecycle changes before editing.
- Confirm ABC, opcode, persistent-cache, or trust-boundary changes before editing.
- Confirm new production dependencies or removal of compatibility logic before editing.

## 5. Build and verification

Read [the environment and validation matrix](validation.md), then the component guide for the selected target. Compare side-specific text baselines, literals, strings, branch labels, exception regions, and line information. For supported round trips, reassemble and compare execution. Report textual and behavioral differences separately.

### 5.1 Done definition

- The requested behavior and relevant failure paths are covered.
- Side-specific validation has passed, or its missing environment and evidence are reported.
- Output/API compatibility effects are recorded.
- The diff contains only the intended changes.
- Component guidance and this topic match the current source.

## 6. Maintenance

Update this topic and the component guide in the same change when structure, features, dependencies, targets, or validation change. Source files take precedence over summaries.
