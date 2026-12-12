# bytecode_optimizer: dynamic and static optimization

## 1. Project overview

This topic describes bytecode_optimizer within the bytecode toolchain. Read the target-specific component guide before editing.

## 2. Code map

| Target | Directory | Risk |
|---|---|---|
| Dynamic | [bytecode_optimizer](../../../bytecode_optimizer/) | 🟡 References and output behavior |
| Static | [static_core/bytecode_optimizer](../../../static_core/bytecode_optimizer/) | 🟡 References and output behavior |

## 3. Knowledge routing

| Task | Read first |
|---|---|
| Dynamic: constraints | [Component guide](../../../bytecode_optimizer/AGENTS.md) |
| Dynamic: implementation | [optimize_bytecode.cpp](../../../bytecode_optimizer/optimize_bytecode.cpp) |
| Dynamic: dependencies | [Build definition](../../../bytecode_optimizer/BUILD.gn) |
| Static: constraints | [Component guide](../../../static_core/bytecode_optimizer/AGENTS.md) |
| Static: implementation | [optimize_bytecode.cpp](../../../static_core/bytecode_optimizer/optimize_bytecode.cpp) |
| Static: dependencies | [Build definition](../../../static_core/bytecode_optimizer/BUILD.gn) |
| bytecode_optimizer: detailed workflow | [Implementation guide](details/dynamic/bytecode_optimizer.md) |
| static_core/bytecode_optimizer: detailed workflow | [Implementation guide](details/static/bytecode_optimizer.md) |

## 4. Constraints and boundaries

| Property | Dynamic | Static |
|---|---|---|
| Namespace | `panda::bytecodeopt` | `ark::bytecodeopt` |
| Library target | `libarkbytecodeopt` | `libarktsbytecodeopt` |
| Analysis API | `AnalysisBytecode`, `BytecodeAnalysisResults` | No matching analysis API |
| Pass orchestration | Own `RunOptimizations` | Own `RunOptimizations` and plugin extensions |

Do not transplant dynamic analysis interfaces into the static implementation. Static passes include CheckResolver and Canonicalization; read the live pass order before editing. An internal `isDynamic` mode parameter does not change which subtree owns a component. Preserve register allocation, encoding, exception behavior, and debug propagation.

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

Read [the environment and validation matrix](validation.md), then the component guide for the selected target. Compare optimized and unoptimized execution per side, optimization level, and relevant options. Cover register limits, encoding boundaries, exceptions, and debug positions. Regenerate from ISA/YAML/templates when changing generated behavior.

### 5.1 Done definition

- The requested behavior and relevant failure paths are covered.
- Side-specific validation has passed, or its missing environment and evidence are reported.
- Output/API compatibility effects are recorded.
- The diff contains only the intended changes.
- Component guidance and this topic match the current source.

## 6. Maintenance

Update this topic and the component guide in the same change when structure, features, dependencies, targets, or validation change. Source files take precedence over summaries.
