# Dynamic ABC disassembly

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

Use the dynamic reader and ISA to reconstruct and serialize assembly with `ark_disasm`. For static output see the [static guide](../static_core/disassembler/AGENTS.md).

Read the [disassembler topic](../docs/knowledge/bytecode/disassembler.md), [implementation guide](../docs/knowledge/bytecode/details/dynamic/disassembler.md)
and [shared constraints](../docs/knowledge/README.md#4-constraints-and-boundaries).

## Routes and constraints

| Task or term | Start here | Preserve |
|---|---|---|
| Parse CLI flags and open input | [disasm.cpp](disasm.cpp), [disassembler.h](disassembler.h) | Handle failed opens before requesting output. |
| Change labels or serialization | [disassembler.cpp](disassembler.cpp), [accumulators.h](accumulators.h) | Keep branch targets, exception blocks and verbose offsets aligned. |
| Trace module literals and strings | [disassembler.cpp](disassembler.cpp) | Inspect `modulearray_table_` and `string_offset_to_name_`. |
| Decode instructions | [templates/bc_ins_to_pandasm_ins.cpp.erb](templates/bc_ins_to_pandasm_ins.cpp.erb), [templates/opcode_translator.cpp.erb](templates/opcode_translator.cpp.erb) | Regenerate from the dynamic ISA. |
| Add plugin metadata | [templates/disasm_plugins.inc.erb](templates/disasm_plugins.inc.erb), [templates/get_language_specific_metadata.inc.erb](templates/get_language_specific_metadata.inc.erb) | Check enabled plugins and their metadata inputs. |

## Build and acceptance

From a full OpenHarmony root with a supported product, build the [GN target](BUILD.gn).

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/disassembler:ark_disasm
```

- Run [host tests](tests/BUILD.gn) with `//arkcompiler/runtime_core/disassembler/tests:host_unittest`.
  Compare affected module, debug and release baselines.
- For round-trippable input, reassemble and run the entry. Confirm invalid references still produce diagnostics.

Use the [validation matrix](../docs/knowledge/bytecode/validation.md) to report what ran and what remains unverified.
