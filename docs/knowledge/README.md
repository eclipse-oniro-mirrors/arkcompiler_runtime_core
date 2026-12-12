# Runtime Core bytecode knowledge base

When component structure or features change, you MUST update the matching topic, component guide, and affected routes together.

## 1. Project overview

This knowledge base covers seven bytecode-tool families. Identify the dynamic, static, shared, or external workflow before selecting a component guide. All repository paths are relative to runtime_core; no developer-specific checkout prefix is required.

## 2. Code map

| Capability | Dynamic | Static | Risk |
|---|---|---|---|
| AbcKit | `libabckit/src/adapter_dynamic` | `libabckit/src/adapter_static` | 🔴 Shared API contracts |
| abc2program | `abc2program` | `static_core/abc2program` | 🟡 Entity reconstruction |
| Disassembler | `disassembler` | `static_core/disassembler` | 🟡 Assembly/debug output |
| Source obfuscation | External `../ets_frontend/arkguard` | No counterpart in this scope | 🟡 AST/export behavior |
| Bytecode obfuscation | `panda_guard` | `ark_guard` | 🟡 Names and references |
| Verification | `verifier` main tool | `static_core/verification` | 🔴 Acceptance boundary |
| ABC linking | No counterpart in this scope | `static_core/static_linker` | 🟡 Relocation and stripping |
| Bytecode optimization | `bytecode_optimizer` | `static_core/bytecode_optimizer` | 🟡 Execution semantics |

The top-level `ark_guard` is static. The shared AbcKit is not exclusively dynamic. The additional `verifier/static_abc_verifier` performs static structural verification; it does not replace static semantic verification.

## 3. Knowledge routing

### 3.1 Task routing

| Task | Read first |
|---|---|
| Change shared AbcKit API or dispatch | [AbcKit](bytecode/abckit.md) |
| Reconstruct dynamic ABC entities | [abc2program](bytecode/abc2program.md) |
| Reconstruct static ABC entities | [abc2program](bytecode/abc2program.md) |
| Investigate dynamic assembly text | [Disassembler](bytecode/disassembler.md) |
| Investigate static debug output | [Disassembler](bytecode/disassembler.md) |
| Change dynamic source obfuscation | [Obfuscation](bytecode/obfuscation.md) |
| Change dynamic bytecode obfuscation | [Obfuscation](bytecode/obfuscation.md) |
| Change static bytecode obfuscation | [Obfuscation](bytecode/obfuscation.md) |
| Investigate malformed ABC acceptance | [Verification](bytecode/verification.md) |
| Investigate static type verification | [Verification](bytecode/verification.md) |
| Link or strip static ABC inputs | [Static linker](bytecode/static-linker.md) |
| Change dynamic optimization | [Optimizer](bytecode/bytecode-optimizer.md) |
| Change static optimization/plugin codegen | [Optimizer](bytecode/bytecode-optimizer.md) |
| Select build environment and tests | [Validation](bytecode/validation.md) |

### 3.2 Path routing

| Changed path | Read first |
|---|---|
| `libabckit/` | [AbcKit](bytecode/abckit.md) |
| `abc2program/`, `static_core/abc2program/` | [Conversion](bytecode/abc2program.md) |
| `disassembler/`, `static_core/disassembler/` | [Assembly output](bytecode/disassembler.md) |
| External `../ets_frontend/arkguard/` | [Source obfuscation](bytecode/obfuscation.md) |
| `panda_guard/`, `ark_guard/` | [Bytecode obfuscation](bytecode/obfuscation.md) |
| `verifier/`, `static_core/verification/` | [Verification](bytecode/verification.md) |
| `static_core/static_linker/` | [Linking](bytecode/static-linker.md) |
| `bytecode_optimizer/`, `static_core/bytecode_optimizer/` | [Optimization](bytecode/bytecode-optimizer.md) |

### 3.3 Vocabulary routing

| Term | Domain meaning and risk | Read first |
|---|---|---|
| ABC | Target-specific bytecode; suffix does not prove compatibility | [Conversion](bytecode/abc2program.md) |
| Program | Assembler representation; ownership differs by side | [Conversion](bytecode/abc2program.md) |
| Target / frontend | Language target and file mode use separate dispatch | [AbcKit](bytecode/abckit.md) |
| ArkGuard | Source and bytecode tools have separate implementations | [Obfuscation](bytecode/obfuscation.md) |
| Name cache | Tool-specific persistent name contract | [Obfuscation](bytecode/obfuscation.md) |
| Verification | Structural and loaded-method semantic checks differ | [Verification](bytecode/verification.md) |
| arklink / ark_link | Static ABC linking; preserve reference mappings | [Linker](bytecode/static-linker.md) |
| isDynamic | Internal mode parameter; subtree ownership remains explicit | [Optimizer](bytecode/bytecode-optimizer.md) |

## 4. Constraints and boundaries

### 4.1 Do not

- Do not infer ownership solely from directory depth, file suffix, or tool name.
- Do not merge source, dynamic bytecode, and static bytecode obfuscation into one pipeline.
- Do not substitute the other target's test results for affected-target validation.
- Do not hand-edit generated outputs or weaken checks to pass tests.
- Do not report unexecuted validation as passed.

### 4.2 Ask before

- Confirm shared public API or error-contract changes before editing.
- Confirm verification acceptance or trust-boundary changes before editing.
- Confirm ABC/opcode layouts or persistent-format changes before editing.
- Confirm new dependencies or removal of compatibility logic before editing.
- Confirm commands that affect connected devices before running them.

## 5. Build and verification

Read [validation](bytecode/validation.md) for working directories, commands, test entries, and acceptance criteria.

### 5.1 Done definition

- All changed routes resolve to the intended target.
- Source and build definitions support dependency statements.
- Commands identify their execution environment.
- Relevant checks ran and limitations are explicit.
- Structure and feature changes are reflected in component guides and topics.
- The diff contains only intended changes.

## 6. Shared workflow policy

Before editing bytecode tools, state target, task category, documents read, applicable constraints, validation plan, and applicable skill. If no available skill matches, state none. Keep instructions and knowledge prose in English.

| Scenario | Available workflow |
|---|---|
| Authorized OpenHarmony submission | `openharmony-git-workflow`, when available |
| Knowledge routing and rule audit | No dedicated skill required |

Use only skills actually available in the session and within their declared scope. Fix and rerun failed checks; do not relabel failure as skip. After three failed retries, report the unresolved failure and seek human diagnosis rather than claiming completion.

The three ancestor hubs (AGENTS.md, AGENTS_dyn.md, static_core/AGENTS.md) intentionally retain their existing layouts under the user's minimal-change requirement. Component guides and this knowledge base own the detailed bytecode rules.
