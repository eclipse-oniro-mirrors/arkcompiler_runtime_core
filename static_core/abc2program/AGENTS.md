# Static ABC conversion

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

Open a static ABC and call `FillProgramData(program)` with a caller-owned `ark::pandasm::Program`. Keep the file and string table alive while the dumper uses them.

Read the [abc2program topic](../../docs/knowledge/bytecode/abc2program.md), [implementation guide](../../docs/knowledge/bytecode/details/static/abc2program.md)
and [shared constraints](../../docs/knowledge/README.md#4-constraints-and-boundaries).

## Routes and constraints

| Task or term | Start here | Preserve |
|---|---|---|
| Inspect the conversion API | [abc2program_compiler.h](abc2program_compiler.h), [abc2program_compiler.cpp](abc2program_compiler.cpp) | Check `OpenAbcFile` before constructing key data. |
| Resolve IDs and external fields | [abc2program_key_data.h](abc2program_key_data.h), [abc_file_processor.cpp](abc_file_processor.cpp) | Use `Abc2ProgramKeyData` for the same file and program. |
| Reconstruct methods | [abc_method_processor.cpp](abc_method_processor.cpp), [../assembler/assembly-program.h](../assembler/assembly-program.h) | `AddToFunctionTable` dispatches to the static or instance table. |
| Decode instructions and literals | [abc_code_processor.cpp](abc_code_processor.cpp), [abc_literal_array_processor.cpp](abc_literal_array_processor.cpp), [templates/](templates/) | Keep ISA conversion, references and exception ranges consistent. |
| Inspect textual output | [program_dump.cpp](program_dump.cpp) | Compare both function tables, strings and annotations. |

## Build and acceptance

From a full OpenHarmony root with a supported product, build the [GN target](BUILD.gn).

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/static_core/abc2program:arkts_abc2prog
```

- Run the [ETS conversion suite](../plugins/ets/tests/abc2program/CMakeLists.txt) with
  `cmake --build <build-dir> --target abc2program_tests_gtests` in a native static test build
  with the ETS plugin and `es2panda`. Check [fixtures](../plugins/ets/tests/abc2program/ets/) for the changed entity.
- Exercise the [static AbcKit adapter](../../libabckit/src/adapter_static/) when its conversion or writeback is affected.

Use the [validation matrix](../../docs/knowledge/bytecode/validation.md) to report what ran and what remains unverified.
