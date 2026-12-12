# arklink: static ABC linking

## 1. Project overview

This topic describes arklink within the bytecode toolchain. Read the target-specific component guide before editing.

## 2. Code map

| Target | Directory | Risk |
|---|---|---|
| Static | [static_core/static_linker](../../../static_core/static_linker/) | 🟡 References and output behavior |

## 3. Knowledge routing

| Task | Read first |
|---|---|
| Static: constraints | [Component guide](../../../static_core/static_linker/AGENTS.md) |
| Static: implementation | [linker.cpp](../../../static_core/static_linker/linker.cpp) |
| Static: dependencies | [Build definition](../../../static_core/static_linker/BUILD.gn) |
| static_core/static_linker: detailed workflow | [Implementation guide](details/static/static_linker.md) |

## 4. Constraints and boundaries

| Property | Implementation |
|---|---|
| CLI target | `ark_link` |
| Library entry | `Link(conf, output, input)` |
| Pipeline | Read → Merge → Parse → TryDelete → ComputeLayout → Patch |
| Write preparation | FinalizeForWrite → ReleasePreWriteState → Write |

Track old-to-new entity mappings, foreign references, partial classes, entry-based stripping, debug data, and index patching. Patch only after layout is known. This scope has no dynamic counterpart. The tool links ABC data, independently of native ELF/Mach-O linking. When `transform-lib` is set, `ark_link` skips the link pipeline and invokes the `TransformHybrid` symbol of the given library instead.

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

Read [the environment and validation matrix](validation.md), then the component guide for the selected target. Test multiple input files, foreign references, duplicate and partial classes, entry stripping, debug data, diagnostics, and execution of the merged output. Respect permitted order independence of inputs.

### 5.1 Done definition

- The requested behavior and relevant failure paths are covered.
- Side-specific validation has passed, or its missing environment and evidence are reported.
- Output/API compatibility effects are recorded.
- The diff contains only the intended changes.
- Component guidance and this topic match the current source.

## 6. Maintenance

Update this topic and the component guide in the same change when structure, features, dependencies, targets, or validation change. Source files take precedence over summaries.
