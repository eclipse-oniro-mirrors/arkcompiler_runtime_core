# Scoped agent guide inventory

This inventory covers the requested runtime_core bytecode-tool components and their ancestor hubs. Other runtime/compiler/plugin guides are outside this audit. The external ets_frontend/arkguard guide is reference-only and is not modified.

## 1. Entry guides

| Guide | Scope |
|---|---|
| [AGENTS.md](../../AGENTS.md) | `./` |
| [AGENTS_dyn.md](../../AGENTS_dyn.md) | `./` |
| [static_core/AGENTS.md](../../static_core/AGENTS.md) | `static_core/` |
| [libabckit/AGENTS.md](../../libabckit/AGENTS.md) | `libabckit/` |
| [abc2program/AGENTS.md](../../abc2program/AGENTS.md) | `abc2program/` |
| [static_core/abc2program/AGENTS.md](../../static_core/abc2program/AGENTS.md) | `static_core/abc2program/` |
| [disassembler/AGENTS.md](../../disassembler/AGENTS.md) | `disassembler/` |
| [static_core/disassembler/AGENTS.md](../../static_core/disassembler/AGENTS.md) | `static_core/disassembler/` |
| [panda_guard/AGENTS.md](../../panda_guard/AGENTS.md) | `panda_guard/` |
| [ark_guard/AGENTS.md](../../ark_guard/AGENTS.md) | `ark_guard/` |
| [verifier/AGENTS.md](../../verifier/AGENTS.md) | `verifier/` |
| [static_core/verification/AGENTS.md](../../static_core/verification/AGENTS.md) | `static_core/verification/` |
| [static_core/static_linker/AGENTS.md](../../static_core/static_linker/AGENTS.md) | `static_core/static_linker/` |
| [bytecode_optimizer/AGENTS.md](../../bytecode_optimizer/AGENTS.md) | `bytecode_optimizer/` |
| [static_core/bytecode_optimizer/AGENTS.md](../../static_core/bytecode_optimizer/AGENTS.md) | `static_core/bytecode_optimizer/` |

## 2. Maintenance

Update this inventory and matching routes in the same change when a scoped guide is added, moved, or removed. Verify that every inventory link resolves and every listed guide exists when changing this scope.
