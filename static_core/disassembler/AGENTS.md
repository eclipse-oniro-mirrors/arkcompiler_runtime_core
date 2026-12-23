# Static ABC disassembly

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

The GN target `arkts_disasm` produces `ark_disasm_static`. Use the static ISA and `ark::disasm::Disassembler`.

Read the [disassembler topic](../../docs/knowledge/bytecode/disassembler.md), [implementation guide](../../docs/knowledge/bytecode/details/static/disassembler.md)
and [shared constraints](../../docs/knowledge/README.md#4-constraints-and-boundaries).

## Routes and constraints

| Task or term | Start here | Preserve |
|---|---|---|
| Trace CLI flags and file ownership | [disasm.cpp](disasm.cpp), [disassembler.h](disassembler.h) | Distinguish externally owned files from `fileHolder_`. |
| Inspect a missing method or record | [disassembler.cpp](disassembler.cpp), [../assembler/assembly-program.h](../assembler/assembly-program.h) | Match static and instance signatures against their respective tables. |
| Check labels, literals and verbose output | [disassembler.cpp](disassembler.cpp), [accumulators.h](accumulators.h) | Preserve exception boundaries and debug offsets. |
| Reconstruct source locations | [disasm_backed_debug_info_extractor.cpp](disasm_backed_debug_info_extractor.cpp), [disasm_backed_debug_info_extractor.h](disasm_backed_debug_info_extractor.h) | Check cached source, lines, columns and local variables. |
| Change opcode conversion or metadata | [templates/](templates/) | Regenerate from the static ISA and plugin inputs. |

## Build and acceptance

From a full OpenHarmony root with a supported product, build the [GN target](BUILD.gn).

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/static_core/disassembler:arkts_disasm
```

- Run `cmake --build <build-dir> --target disasm_tests_gtests` in a static test build.
  See [registration](CMakeLists.txt) and [fixtures](tests/).
- Compare static and instance methods, including overloads. For debug changes check extractor
  output against line tables, then reassemble and execute supported cases.

Use the [validation matrix](../../docs/knowledge/bytecode/validation.md) to report what ran and what remains unverified.
