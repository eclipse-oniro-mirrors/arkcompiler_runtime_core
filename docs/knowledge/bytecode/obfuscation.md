# Source and bytecode obfuscation

## 1. Project overview

This topic describes Source and bytecode obfuscation within the bytecode toolchain. Read the target-specific component guide before editing.

## 2. Code map

| Target | Directory | Risk |
|---|---|---|
| Dynamic bytecode | [panda_guard](../../../panda_guard/) | 🟡 References and output behavior |
| Static bytecode | [ark_guard](../../../ark_guard/) | 🟡 References and output behavior |

## 3. Knowledge routing

| Task | Read first |
|---|---|
| Dynamic bytecode: constraints | [Component guide](../../../panda_guard/AGENTS.md) |
| Dynamic bytecode: implementation | [guard_driver.cpp](../../../panda_guard/guard_driver.cpp) |
| Dynamic bytecode: dependencies | [Build definition](../../../panda_guard/BUILD.gn) |
| Static bytecode: constraints | [Component guide](../../../ark_guard/AGENTS.md) |
| Static bytecode: implementation | [library/obfuscator/obfuscator.cpp](../../../ark_guard/library/obfuscator/obfuscator.cpp) |
| Static bytecode: dependencies | [Build definition](../../../ark_guard/BUILD.gn) |
| panda_guard: detailed workflow | [Implementation guide](details/dynamic/panda_guard.md) |
| ark_guard: detailed workflow | [Implementation guide](details/static/ark_guard.md) |

## 4. Constraints and boundaries

| Pipeline | Implementation and dependency |
|---|---|
| Dynamic source | External `ets_frontend/arkguard`; TypeScript AST transformers |
| Dynamic bytecode | `panda_guard` → dynamic `abc2program` → Program → AsmEmitter |
| Static bytecode | `ark_guard` → `abckit_wrapper` → static AbcKit capabilities |

The external source tool has its own [guide](../../../../ets_frontend/arkguard/AGENTS.md), [entry](../../../../ets_frontend/arkguard/src/ArkObfuscator.ts), and [package scripts](../../../../ets_frontend/arkguard/package.json). It is outside this repository and covers the dynamic source workflow in this scope. Resolve the sibling checkout before using those links; if absent, report the external dependency.

Keep rules, exported names, property access, name caches, paths, and source maps belong to each tool's contract. Do not assume cache formats or rule semantics are interchangeable. Static bytecode integration is established by [abckit_wrapper/BUILD.gn](../../../ark_guard/abckit_wrapper/BUILD.gn).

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

Read [the environment and validation matrix](validation.md), then the component guide for the selected target. Compare execution before and after obfuscation; test keep rules, imports, inherited members, decorators, paths, and cache reuse. Log removal may differ only as configured. Build and test the three workflows independently.

### 5.1 Done definition

- The requested behavior and relevant failure paths are covered.
- Side-specific validation has passed, or its missing environment and evidence are reported.
- Output/API compatibility effects are recorded.
- The diff contains only the intended changes.
- Component guidance and this topic match the current source.

## 6. Maintenance

Update this topic and the component guide in the same change when structure, features, dependencies, targets, or validation change. Source files take precedence over summaries.
