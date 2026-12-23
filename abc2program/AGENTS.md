# Dynamic ABC conversion

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

Reconstruct dynamic ABC into a panda::pandasm program for downstream consumers such as PandaGuard and AbcKit.

Read the [abc2program topic](../docs/knowledge/bytecode/abc2program.md), [implementation guide](../docs/knowledge/bytecode/details/dynamic/abc2program.md)
and [shared constraints](../docs/knowledge/README.md#4-constraints-and-boundaries).

## Routes and constraints

| Task or term | Start here | Preserve |
|---|---|---|
| Open and compile a file | [abc2program_compiler.h](abc2program_compiler.h), [abc2program_compiler.cpp](abc2program_compiler.cpp) | `CompileAbcFile` returns the compiler-owned program. Check the separate per-class API for parallel callers. |
| Resolve records, functions and IDs | [common/abc2program_entity_container.h](common/abc2program_entity_container.h), [abc_class_processor.cpp](abc_class_processor.cpp), [abc_method_processor.cpp](abc_method_processor.cpp) | Preserve name resolution and entity ownership. |
| Decode code and exceptions | [abc_code_processor.cpp](abc_code_processor.cpp), [common/abc_code_converter.cpp](common/abc_code_converter.cpp) | Preserve branch targets, catch ranges and debug positions. |
| Decode literals and module records | [abc_literal_array_processor.cpp](abc_literal_array_processor.cpp), [abc_module_array_processor.cpp](abc_module_array_processor.cpp) | Retain tags and nested references. |
| Change instruction conversion or dumps | [common/abc_inst_convert.cpp.erb](common/abc_inst_convert.cpp.erb), [program_dump.cpp](program_dump.cpp) | Regenerate the converter and compare serialized text separately. |

## Build and acceptance

From a full OpenHarmony root with a supported product, build the [GN target](BUILD.gn).

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/abc2program:abc2prog
```

- Run [host tests](tests/BUILD.gn) with `//arkcompiler/runtime_core/abc2program/tests:host_unittest`.
  Check script dumps and source language with the matching fixtures.
- For program changes, compare reconstructed entities and exercise the affected dynamic consumer.
  For malformed inputs, check failure reporting before dumping.

Use the [validation matrix](../docs/knowledge/bytecode/validation.md) to report what ran and what remains unverified.
