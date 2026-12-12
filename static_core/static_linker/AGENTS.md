# static_core/static_linker — Agent guide

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

## 1. Project overview

This component belongs to the **static** bytecode workflow. Read the [topic](../../docs/knowledge/bytecode/static-linker.md) for its responsibility, representations, consumers, and target boundaries.

## 2. Code map

| Path | Responsibility | Risk |
|---|---|---|
| [linker.cpp](linker.cpp) | Implementation entry | 🟡 Bytecode behavior |
| [BUILD.gn](BUILD.gn) | Build targets and dependencies | 🟡 Target configuration |
| [Detailed guide](../../docs/knowledge/bytecode/details/static/static_linker.md) | Implementation and generated-source map | 🟢 Reference documentation |

## 3. Knowledge routing

### 3.1 Task routing

| Task | Read first |
|---|---|
| Trace the main pipeline | [Source or procedure](linker.cpp) |
| Change entity or instruction handling | [Source or procedure](linker.cpp) |
| Review API and ownership | [Source or procedure](linker.h) |
| Investigate failure handling | [Source or procedure](linker.cpp) |
| Inspect dependencies | [Source or procedure](BUILD.gn) |
| Change build configuration | [Source or procedure](BUILD.gn) |
| Select regression cases | [Source or procedure](tests/) |
| Check output compatibility | [Source or procedure](../../docs/knowledge/bytecode/static-linker.md) |
| Locate generated-source inputs | [Source or procedure](../../docs/knowledge/bytecode/details/static/static_linker.md) |
| Review target boundaries | [Source or procedure](../../docs/knowledge/bytecode/static-linker.md) |

### 3.2 Path routing

| Changed path | Read first |
|---|---|
| `linker.cpp` | [Path](linker.cpp) and [source map](../../docs/knowledge/bytecode/details/static/static_linker.md) |
| `link.cpp` | [Path](link.cpp) and [source map](../../docs/knowledge/bytecode/details/static/static_linker.md) |
| `aop_util.h` / `aop_util.cpp` | [Path](aop_util.cpp) and [source map](../../docs/knowledge/bytecode/details/static/static_linker.md) |
| `BUILD.gn` | [Path](BUILD.gn) and [source map](../../docs/knowledge/bytecode/details/static/static_linker.md) |
| `linker.h` | [Path](linker.h) and [source map](../../docs/knowledge/bytecode/details/static/static_linker.md) |
| `linker_context.h` | [Path](linker_context.h) and [source map](../../docs/knowledge/bytecode/details/static/static_linker.md) |
| `tests/` | [Path](tests/) and [source map](../../docs/knowledge/bytecode/details/static/static_linker.md) |

### 3.3 Vocabulary routing

| Term | Meaning and risk | Read first |
|---|---|---|
| Config | Link policy; preserve stripping behavior | [Topic](../../docs/knowledge/bytecode/static-linker.md) |
| Partial class | Merge contract; retain allowed unresolved refs | [Topic](../../docs/knowledge/bytecode/static-linker.md) |
| Layout | Final offsets; patch only after layout | [Topic](../../docs/knowledge/bytecode/static-linker.md) |
| CodePatcher | Reference rewriting; preserve indices | [Topic](../../docs/knowledge/bytecode/static-linker.md) |
| Entry names | Reachability roots; retain live code | [Topic](../../docs/knowledge/bytecode/static-linker.md) |

## 4. Constraints and boundaries

Before editing, state target, task category, documents read, applicable constraints, validation plan, and applicable skill/workflow. Inherit the knowledge index's shared workflow policy; state none if no skill matches.


### 4.1 Architecture invariants

1. Preserve ABC layout, opcodes, object layout, thread models, and atomic semantics unless explicitly requested and manually confirmed.
2. Keep dynamic and static dependencies separated according to the build definitions.
3. Preserve public API/error contracts and behavior of emitted or accepted bytecode.

### 4.2 Do not

- Do not mix the other target's APIs, fixtures, or build labels.
- Do not hand-edit generated files.
- Do not weaken validation, remove diagnostics, or discard failing cases to pass tests.
- Do not add unrelated refactoring or formatting.
- Do not claim unexecuted validation passed.

### 4.3 Ask before

- Confirm public API, error-code, permission, or lifecycle changes before editing.
- Confirm ABC/opcode layouts, persistent formats, and trust-boundary changes before editing.
- Confirm new production dependencies before adding them.
- Confirm removal of compatibility logic before editing.
- Confirm commands that can affect connected devices before running them.

### 4.4 Common pitfalls

- ❌ Borrowing the other target's API or fixture; inspect this component's topic first.
- ❌ Editing generated output; locate its specification and regeneration workflow.
- ❌ Changing expected output to hide a failure; trace the behavior and rerun the affected case.

## 5. Build and verification

Build commands run from the OpenHarmony source root, not this component directory. Select a product that supports the target. This command identifies the component GN target; it is not evidence of a successful build:

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/static_core/static_linker:ark_link
```

Read the [build environment matrix](../../docs/knowledge/bytecode/validation.md) and [component build/test workflow](../../docs/knowledge/bytecode/details/static/static_linker.md). GN, standalone Ark, and CMake targets are not interchangeable.

| Change | Minimum validation |
|---|---|
| Implementation | Compile selected target; run affected behavioral tests |
| API or configuration | Check callers, target dependencies, and compatibility |
| Generated behavior | Regenerate from source; inspect drift; run affected tests |
| Failure handling | Run malformed/invalid inputs; verify status and diagnostics |
| Ownership or lifecycle | Exercise valid and invalid object/context usage |
| Build switches | Compare enabled/disabled dependencies and target availability |
| Test-only change | Run the changed case and adjacent regression |
| Documentation | Check English, local links, routing, and whitespace |

Test entry: [tests/](tests/).

### 5.1 Done definition

- Requested behavior and error paths are implemented or documented as applicable.
- Relevant build, tests, and formatting checks ran, or exact limitations are stated.
- API, configuration, dependency, and output compatibility were assessed.
- The diff contains no unrelated changes.
- This guide and linked knowledge are synchronized.

If the build environment is unavailable, do not claim runtime work is complete. Report intended commands, expected outcomes, missing validation, reasons, and alternative review evidence. Never describe unexecuted checks as passed. Fix a failed check and rerun it; do not silently relabel failure as skipped.

Final reports must include changed files, validation commands/results, compatibility effects, unverified items, and remaining risks.
