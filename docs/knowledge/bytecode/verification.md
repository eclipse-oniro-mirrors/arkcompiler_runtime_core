# Dynamic structural and static semantic verification

## 1. Project overview

This topic describes Dynamic structural and static semantic verification within the bytecode toolchain. Read the target-specific component guide before editing.

## 2. Code map

| Target | Directory | Risk |
|---|---|---|
| Dynamic structure | [verifier](../../../verifier/) | 🔴 Verification acceptance boundary |
| Static semantics | [static_core/verification](../../../static_core/verification/) | 🔴 Verification acceptance boundary |

## 3. Knowledge routing

| Task | Read first |
|---|---|
| Dynamic structure: constraints | [Component guide](../../../verifier/AGENTS.md) |
| Dynamic structure: implementation | [verifier.cpp](../../../verifier/verifier.cpp) |
| Dynamic structure: dependencies | [Build definition](../../../verifier/BUILD.gn) |
| Static semantics: constraints | [Component guide](../../../static_core/verification/AGENTS.md) |
| Static semantics: implementation | [public.cpp](../../../static_core/verification/public.cpp) |
| Static semantics: dependencies | [Source list](../../../static_core/verification/verification.gni) · [Runtime inclusion](../../../static_core/runtime/BUILD.gn) |
| verifier: detailed workflow | [Implementation guide](details/dynamic/verifier.md) |
| static_core/verification: detailed workflow | [Implementation guide](details/static/verification.md) |

## 4. Constraints and boundaries

| Verifier | Input and responsibility | Evidence |
|---|---|---|
| Dynamic main tool | ABC structure, references, instruction bounds | `verifier/verifier.cpp` |
| Static semantic framework | Loaded Method/Class; resolution, control flow, abstract interpretation | `static_core/verification/public.cpp` |
| Static standalone structure tool | Static ABC layout and instruction structure | [README](../../../verifier/static_abc_verifier/README.md) |

The standalone static tool is under top-level `verifier/static_abc_verifier`; directory depth does not determine target ownership. Its [implementation](../../../verifier/static_abc_verifier/src/verifier.cpp) does not replace loaded-method type verification. The static framework's [CMake file](../../../static_core/verification/CMakeLists.txt) defines framework tests; its `verifier/BUILD.gn` defines the CLI. Track cached, disabled, skipped, failed, and unknown outcomes explicitly.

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

Read [the environment and validation matrix](validation.md), then the component guide for the selected target. Accept valid inputs and reject corrupted indices, truncated instructions, and invalid branch targets. Static semantics also require type and resolution failures, exception edges, cache behavior, and disabled modes. A skipped check is not evidence that the input passed that check.

### 5.1 Done definition

- The requested behavior and relevant failure paths are covered.
- Side-specific validation has passed, or its missing environment and evidence are reported.
- Output/API compatibility effects are recorded.
- The diff contains only the intended changes.
- Component guidance and this topic match the current source.

## 6. Maintenance

Update this topic and the component guide in the same change when structure, features, dependencies, targets, or validation change. Source files take precedence over summaries.
