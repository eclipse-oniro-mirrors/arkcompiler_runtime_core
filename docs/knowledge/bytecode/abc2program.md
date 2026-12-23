# Reconstruct ABC files as assembler programs

Choose the implementation from the input format. Reconstruct entities before comparing the text
emitted by the optional dumper.

| Question | Dynamic | Static |
|---|---|---|
| Where to start | [Component guide](../../../abc2program/AGENTS.md) and [workflow](details/dynamic/abc2program.md) | [Component guide](../../../static_core/abc2program/AGENTS.md) and [workflow](details/static/abc2program.md) |
| Who owns the whole program? | [CompileAbcFile](../../../abc2program/abc2program_compiler.cpp) returns a compiler-owned pointer. `CompileAbcClass` accepts an explicit program. | The caller supplies a program to [FillProgramData](../../../static_core/abc2program/abc2program_compiler.cpp). |
| Which context resolves IDs? | [Abc2ProgramEntityContainer](../../../abc2program/common/abc2program_entity_container.h) | [Abc2ProgramKeyData](../../../static_core/abc2program/abc2program_key_data.h) |
| Where do methods go? | [function_table](../../../abc2program/abc_method_processor.cpp) | [AddToFunctionTable](../../../static_core/assembler/assembly-program.h) selects `functionStaticTable` or `functionInstanceTable`. |
| GN library and CLI | [abc2program and abc2prog](../../../abc2program/BUILD.gn) | [arkts_abc2program and arkts_abc2prog](../../../static_core/abc2program/BUILD.gn) |

## Acceptance

Compare records, signatures, literal tags, annotations, references, exception regions and debug
positions. Re-emit and execute representative inputs. In the dynamic path check the [host suite](../../../abc2program/tests/BUILD.gn)
and affected PandaGuard or AbcKit callers. In the static path use the
[ETS conversion suite](../../../static_core/plugins/ets/tests/abc2program/CMakeLists.txt) with
`abc2program_tests_gtests` in a native ETS test build with `es2panda`. Add AbcKit coverage for adapter changes.
Use the [validation matrix](validation.md) and [shared constraints](../README.md#4-constraints-and-boundaries).
Update the component guides when ownership or test entry points change.
