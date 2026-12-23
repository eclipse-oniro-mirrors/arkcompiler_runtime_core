# Disassemble ABC files and inspect debug information

Start at the serializer when the issue affects assembly text. For a program consumed by another
tool, check its dependencies to decide whether [abc2program](abc2program.md) is involved.

| Entry | Dynamic | Static |
|---|---|---|
| Guide and implementation map | [Guide](../../../disassembler/AGENTS.md) and [details](details/dynamic/disassembler.md) | [Guide](../../../static_core/disassembler/AGENTS.md) and [details](details/static/disassembler.md) |
| Decode and serialize | [panda::disasm](../../../disassembler/disassembler.cpp) | [ark::disasm](../../../static_core/disassembler/disassembler.cpp) |
| Method lookup | [method_name_to_id_](../../../disassembler/disassembler.h) | [methodStaticNameToId_ and methodInstanceNameToId_](../../../static_core/disassembler/disassembler.h) |
| GN library and CLI | [arkdisassembler and ark_disasm](../../../disassembler/BUILD.gn) | [arktsdisassembler and arkts_disasm](../../../static_core/disassembler/BUILD.gn) produce the library and `ark_disasm_static` executable. |

## Acceptance

Compare literals, strings, labels, exception regions and line tables against the matching
[dynamic](../../../disassembler/tests/BUILD.gn) or [static](../../../static_core/disassembler/CMakeLists.txt)
baseline. For static source locations also check the [disassembly-backed extractor](../../../static_core/disassembler/disasm_backed_debug_info_extractor.cpp).
When round trips are supported, reassemble and execute the result. Report text and behavior separately.
Follow [shared constraints](../README.md#4-constraints-and-boundaries) and [validation](validation.md).
Keep routes in sync with generated converters and plugin changes.
