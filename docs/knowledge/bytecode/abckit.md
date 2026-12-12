# AbcKit: shared dynamic and static tooling

## 1. Project overview

This topic describes AbcKit within the bytecode toolchain. Read the target-specific component guide before editing.

## 2. Code map

| Target | Directory | Risk |
|---|---|---|
| Shared | [libabckit](../../../libabckit/) | 🔴 API and error contracts |
| Dynamic adapter | [libabckit/src/adapter_dynamic](../../../libabckit/src/adapter_dynamic/) | 🟡 References and output behavior |
| Static adapter | [libabckit/src/adapter_static](../../../libabckit/src/adapter_static/) | 🟡 References and output behavior |

## 3. Knowledge routing

| Task | Read first |
|---|---|
| Shared: constraints | [Component guide](../../../libabckit/AGENTS.md) |
| Shared: implementation | [src/abckit_impl.cpp](../../../libabckit/src/abckit_impl.cpp) |
| Shared: dependencies | [Build definition](../../../libabckit/BUILD.gn) |
| Dynamic adapter: constraints | [Component guide](../../../libabckit/AGENTS.md) |
| Dynamic adapter: implementation | [abckit_dynamic.cpp](../../../libabckit/src/adapter_dynamic/abckit_dynamic.cpp) |
| Dynamic adapter: dependencies | [Build definition](../../../libabckit/src/adapter_dynamic/BUILD.gn) |
| Static adapter: constraints | [Component guide](../../../libabckit/AGENTS.md) |
| Static adapter: implementation | [abckit_static.cpp](../../../libabckit/src/adapter_static/abckit_static.cpp) |
| Static adapter: dependencies | [Build definition](../../../libabckit/src/adapter_static/BUILD.gn) |
| libabckit: detailed workflow | [Implementation guide](details/shared/libabckit.md) |

## 4. Constraints and boundaries

| Operation | Dispatch or representation | Source |
|---|---|---|
| Open | Try static first, then dynamic | `OpenAbc` in `src/abckit_impl.cpp` |
| Write and close | File `frontend` mode | `WriteAbc`, `CloseFile` |
| Metadata and Graph operations | Owning module target where required | `metadata_inspect_impl.cpp`, `ir_impl.cpp` |
| Dynamic conversion | Dynamic abc2program | `src/adapter_dynamic/BUILD.gn` |
| Static conversion | Static abc2program and optimizer | `src/adapter_static/BUILD.gn` |

Track file mode separately from language target. Keep API-table registration, version selection, opaque handles, ownership, and last-error behavior consistent. Adapter headers may be shared by dispatch code; runtime implementation headers must retain the adapter/wrapper separation required by the build.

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

Read [the environment and validation matrix](validation.md), then the component guide for the selected target. Open, inspect, modify, write, reopen, and execute dynamic and static inputs independently. Cover invalid targets, wrong contexts, null arguments, and error status. Shared API changes require coverage on both sides.

### 5.1 Done definition

- The requested behavior and relevant failure paths are covered.
- Side-specific validation has passed, or its missing environment and evidence are reported.
- Output/API compatibility effects are recorded.
- The diff contains only the intended changes.
- Component guidance and this topic match the current source.

## 6. Maintenance

Update this topic and the component guide in the same change when structure, features, dependencies, targets, or validation change. Source files take precedence over summaries.
