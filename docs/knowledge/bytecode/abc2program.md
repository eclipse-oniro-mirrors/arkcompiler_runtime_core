# abc2program: dynamic and static conversion

## 1. Project overview

This topic describes abc2program within the bytecode toolchain. Read the target-specific component guide before editing.

## 2. Code map

| Target | Directory | Risk |
|---|---|---|
| Dynamic | [abc2program](../../../abc2program/) | 🟡 References and output behavior |
| Static | [static_core/abc2program](../../../static_core/abc2program/) | 🟡 References and output behavior |

## 3. Knowledge routing

| Task | Read first |
|---|---|
| Dynamic: constraints | [Component guide](../../../abc2program/AGENTS.md) |
| Dynamic: implementation | [abc2program_compiler.cpp](../../../abc2program/abc2program_compiler.cpp) |
| Dynamic: dependencies | [Build definition](../../../abc2program/BUILD.gn) |
| Static: constraints | [Component guide](../../../static_core/abc2program/AGENTS.md) |
| Static: implementation | [abc2program_compiler.cpp](../../../static_core/abc2program/abc2program_compiler.cpp) |
| Static: dependencies | [Build definition](../../../static_core/abc2program/BUILD.gn) |
| abc2program: detailed workflow | [Implementation guide](details/dynamic/abc2program.md) |
| static_core/abc2program: detailed workflow | [Implementation guide](details/static/abc2program.md) |

## 4. Constraints and boundaries

| Property | Dynamic | Static |
|---|---|---|
| Conversion API | `CompileAbcFile()` | `FillProgramData(program)` |
| Context | `Abc2ProgramEntityContainer` | `Abc2ProgramKeyData` |
| Program ownership | Compiler-owned | Caller-provided |
| Library target | `abc2program` | `arkts_abc2program` |
| CLI target | `abc2prog` | `arkts_abc2prog` |

Both reconstruct their own assembler Program representation. Text output is a separate dumper operation. Preserve records, functions, literals, annotations, exception regions, references, and debug information. Dynamic consumers include panda_guard and the AbcKit dynamic adapter; the static adapter consumes the static implementation.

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

Read [the environment and validation matrix](validation.md), then the component guide for the selected target. Compare reconstructed entities, references, exception tables, and debug information against side-specific expectations. Re-emit and execute representative inputs. Exercise affected panda_guard and AbcKit adapters. The static component has no local tests directory; add scenario coverage rather than citing a nonexistent suite.

### 5.1 Done definition

- The requested behavior and relevant failure paths are covered.
- Side-specific validation has passed, or its missing environment and evidence are reported.
- Output/API compatibility effects are recorded.
- The diff contains only the intended changes.
- Component guidance and this topic match the current source.

## 6. Maintenance

Update this topic and the component guide in the same change when structure, features, dependencies, targets, or validation change. Source files take precedence over summaries.
